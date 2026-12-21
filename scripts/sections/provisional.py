"""Train the provisional drop start of aubio.sections (2026-12-21).

usage: provisional.py OUTDIR DATA.npz [DATA.npz ...] [--pool POOLDIR] [--oof OOF.npz]

aubio.sections reports a drop on a beat, a second or so after it started.
The provisional drop start is a small boosted tree ensemble that listens to
every hop for the low end coming back, while the beats say that a drop could
follow. It is trained on the hops where one could be reported (the section
is not a drop, and the last beats meet the rule of the drop start), to tell
the hops up to POSITIVE_S after a labelled drop start from the others; the
hops after that, up to IGNORE_S, are left out.

DATA.npz: train.py's labelled entries, with features.add_levels(). The
section probabilities the trees read are out of fold, as the section GRUs
fit the tracks they were trained on too well: 3 folds by track of train.py's
GRUs (--pool as for train.py), or OOF.npz ("P": one array per entry, in
order), which is written to OUTDIR if it is not given.

The operating point is chosen on the same folds: THETA the lowest threshold
with a precision of PRECISION, WITHDRAW the number of beats by which 95 % of
the right ones that the drop start confirms have been confirmed. Writes
OUTDIR/provisional.txt (LightGBM) and OUTDIR/provisional.json for
export_provisional.py.

features() is the reference of what sections.c computes.
"""
from __future__ import annotations

import json
import os
import sys
from collections.abc import Sequence
from typing import TYPE_CHECKING, NamedTuple

import numpy as np
import numpy.typing as npt

if TYPE_CHECKING:
    import lightgbm
    import train
    from features import Entry

F32 = npt.NDArray[np.float32]
F64 = npt.NDArray[np.float64]
I64 = npt.NDArray[np.int64]
Bool = npt.NDArray[np.bool_]

SR, HOP = 30000, 500
SMOOTH, GAP, NEED, LOOKBACK = 0.5, 16, 4, 32          # the drop start's rule (export_model.py)
N1, N2, N4, N8, S1, S4, BLOCKS = 1, 2, 4, 8, 60, 240, 30   # hops: 1 to 8, 1 s, 4 s; seconds of the maximum
NHIST = N8 + S4                                       # hops before the first decision
NONE_DB = 60.0                                        # the level against the last drop, before one
FOLDS, POSITIVE_S, IGNORE_S, PRECISION = 3, 0.35, 8.0, 0.80
NAMES = ["low2_1s", "low4_1s", "low4_4s", "low8_4s", "low1_max", "low4_max", "full4_4s", "full4_max", "low_d1", "low_d2",
         "p_other", "p_buildup", "p_drop", "p_breakdown", "s_other", "s_buildup", "s_drop", "s_breakdown", "p_drop_d1",
         "run", "hist", "phase", "period", "low4_drop", "full4_drop", "open", "p_buildup_4", "p_breakdown_4"]


class Beats(NamedTuple):
    """the state sections.c holds after each beat"""
    s: F64              # smoothed probabilities
    section: I64
    run: I64            # beats since the last drop beat
    hist: I64           # buildup or breakdown beats among the last LOOKBACK
    open: I64           # beats in a row after which a drop start could come


def beats(P: npt.ArrayLike) -> Beats:
    """the state after each beat, from the section probabilities before
    smoothing (n, 4)"""
    p = np.asarray(P, np.float64)
    s = p.copy()
    for k in range(1, len(s)):
        s[k] = SMOOTH * s[k - 1] + (1 - SMOOTH) * p[k]
    section = s.argmax(1).astype(np.int64)
    n = len(section)
    run = np.zeros(n, np.int64)
    hist = np.zeros(n, np.int64)
    opened = np.zeros(n, np.int64)
    bb = np.isin(section, [1, 3])
    for k in range(n):
        run[k] = 0 if k == 0 or section[k] == 2 else run[k - 1] + 1
        hist[k] = bb[max(0, k + 1 - LOOKBACK):k + 1].sum()
        ok = section[k] != 2 and run[k] >= GAP and hist[k] >= NEED
        opened[k] = (opened[k - 1] + 1 if k else 1) if ok else 0
    return Beats(s, section, run, hist, opened)


def running_max(v: F32) -> F32:
    """at each hop, the maximum of the hops up to N4 before it: of the last
    BLOCKS whole blocks of S1 hops and of the block under way"""
    n = len(v)
    out = np.full(n, -200.0, np.float32)
    blocks: list[float] = []
    cur = -200.0
    for h in range(N4, n):
        cur = max(cur, float(v[h - N4]))
        if (h - N4 + 1) % S1 == 0:
            blocks.append(cur)
            cur = -200.0
        out[h] = max([cur, *blocks[-BLOCKS:]])
    return out


def features(P: npt.ArrayLike, tb: npt.ArrayLike, bpm: npt.ArrayLike, hop: I64, low: F32, full: F32) -> tuple[I64, F32]:
    """(hop numbers, features (n, 28)) of the hops where a provisional drop
    start could be reported: the section probabilities before smoothing, the
    times (the end of their hop) and the tempo of the beats, and hop_levels()"""
    p = np.asarray(P, np.float64)
    b = beats(p)
    hb = np.round(np.asarray(tb, np.float64) * SR / HOP).astype(np.int64) - 1
    h = np.arange(NHIST - 1, len(low))
    if len(p) == 0 or len(h) == 0:
        return np.zeros(0, np.int64), np.zeros((0, len(NAMES)), np.float32)
    k = np.searchsorted(hb, hop[h], side="right") - 1
    keep = (k >= 1) & (b.open[np.maximum(k, 0)] > 0)
    h, k = h[keep], k[keep]
    c = [np.concatenate([[0.0], np.cumsum(v, dtype=np.float64)]) for v in (low, full)]

    def mean(v: int, a: int, n: int) -> F64:
        """the mean level of the n hops that end a hops before h"""
        return (c[v][h + 1 - a] - c[v][h + 1 - a - n]) / n
    # the level over the last beats called drop, up to each beat
    nb = len(p)
    last = np.full((2, nb), np.nan)
    end = np.searchsorted(hop, hb, side="right")
    acc, cnt = np.zeros(2), 0
    for q in range(1, nb):
        if b.section[q] == 2:
            if b.section[q - 1] != 2:
                acc, cnt = np.zeros(2), 0
            acc = acc + [c[v][end[q]] - c[v][end[q - 1]] for v in (0, 1)]
            cnt += int(end[q] - end[q - 1])
        if cnt:
            last[:, q] = acc / cnt
    t = np.asarray(bpm, np.float64)
    period = np.where(t > 0, 60.0 * SR / HOP / np.where(t > 0, t, 1.0), 28.0)
    l1, l4, f4 = low[h].astype(np.float64), mean(0, 0, N4), mean(1, 0, N4)
    drop = [np.where(np.isnan(last[v, k]), NONE_DB, lv - last[v, k]) for v, lv in ((0, l4), (1, f4))]
    ml, mf = running_max(low)[h], running_max(full)[h]
    k4 = np.maximum(k - 4, 0)
    X = np.stack([mean(0, 0, N2) - mean(0, N2, S1), l4 - mean(0, N4, S1), l4 - mean(0, N4, S4), mean(0, 0, N8) - mean(0, N8, S4),
                  l1 - ml, l4 - ml, f4 - mean(1, N4, S4), f4 - mf, l1 - low[h - N1], l1 - low[h - N2],
                  *p[k].T, *b.s[k].T, p[k, 2] - p[k - 1, 2], np.minimum(b.run[k], 64), b.hist[k],
                  (hop[h] - hb[k]) / period[k], period[k], drop[0], drop[1], np.minimum(b.open[k], 64),
                  p[k4, 1], p[k4, 3]], 1)
    return hop[h], X.astype(np.float32)


def starts(hops: I64, p: F64, hb: I64, theta: float) -> I64:
    """the hops of the provisional drop starts: at theta or over, and at least
    GAP beats after the last one"""
    out: list[int] = []
    last = -GAP
    for h in hops[p >= theta]:
        k = int(np.searchsorted(hb, h, side="right")) - 1
        if k - last >= GAP:
            out.append(int(h))
            last = k
    return np.array(out, np.int64)


def confirmed_after(h: int, hb: I64, b: Beats, within: int) -> int | None:
    """how many beats after hop h the drop start comes, if within so many"""
    k = int(np.searchsorted(hb, h, side="right"))
    for j in range(k, min(k + within, len(hb))):
        if b.section[j] == 2 and b.section[j - 1] != 2 and b.run[j - 1] >= GAP and b.hist[j - 1] >= NEED:
            return j - k + 1
    return None


class Track(NamedTuple):
    """an entry's decisions: where they are taken, their features, label, whether
    they are trained on, and the beats"""
    hops: I64
    X: F32
    y: Bool
    use: Bool
    hb: I64
    b: Beats
    drops: F64


def track(x: Entry, P: npt.ArrayLike) -> Track:
    hops, X = features(P, x["tb"], x["F"][:, -1], x["hop"], x["low"], x["full"])
    d = ((hops + 1) * HOP / SR)[:, None] - x["drop_times"][None, :]
    y = np.any((d >= 0) & (d <= POSITIVE_S), 1)
    hb = np.round(x["tb"] * SR / HOP).astype(np.int64) - 1
    return Track(hops, X, y, y | ~np.any((d > POSITIVE_S) & (d <= IGNORE_S), 1), hb, beats(P), x["drop_times"])


def fit(tracks: Sequence[Track]) -> lightgbm.Booster:
    """100 trees of 15 leaves, on every positive hop and 20 times as many
    others"""
    import lightgbm as lgb
    X = np.concatenate([t.X[t.use] for t in tracks])
    y = np.concatenate([t.y[t.use] for t in tracks])
    pos, neg = np.flatnonzero(y), np.flatnonzero(~y)
    pick = np.random.default_rng(0).choice(neg, min(len(neg), 20 * len(pos)), replace=False)
    sel = np.concatenate([pos, pick])
    par: dict[str, object] = dict(objective="binary", num_leaves=15, learning_rate=0.05, min_data_in_leaf=50, bagging_fraction=0.8,
                                  bagging_freq=1, feature_fraction=0.8, seed=0, deterministic=True, force_row_wise=True,
                                  verbose=-1, num_threads=int(os.environ.get("LGB_THREADS", "2")))
    return lgb.train(par, lgb.Dataset(X[sel], y[sel].astype(np.float32)), 100)


def right(hops: I64, drops: F64) -> Bool:
    """which provisional drop starts are of a labelled drop: from 1 s before
    its start to 8 s after, one each"""
    used: set[int] = set()
    out = np.zeros(len(hops), np.bool_)
    for i, h in enumerate(hops):
        t = (h + 1) * HOP / SR
        for j, r in enumerate(drops):
            if j not in used and r - 1 <= t <= r + 8:
                used.add(j)
                out[i] = True
                break
    return out


def folds(data: Sequence[Entry]) -> list[int]:
    """the fold of each entry, by its track"""
    ids = sorted({str(x.get("id")) for x in data})
    perm = np.random.default_rng(0).permutation(len(ids))
    of = {ids[i]: k % FOLDS for k, i in enumerate(perm)}
    return [of[str(x.get("id"))] for x in data]


def out_of_fold(data: Sequence[Entry], pool: train.Pool | None) -> list[F32]:
    """the section probabilities of each entry's track from GRUs trained on
    the other folds (not on a stream entry whose prefix is of this one)"""
    import train as tr
    of = folds(data)
    fold = {str(x.get("id")): f for x, f in zip(data, of)}
    out: list[F32] = [np.zeros((0, 4), np.float32)] * len(data)
    for f in range(FOLDS):
        rest: list[Entry] = []
        for x, g in zip(data, of):
            q = x.get("prefix")
            if g != f and (q is None or fold.get(str(q.get("id"))) != f):
                rest.append(x)
        seqs = tr.sequences(rest)
        grus = [tr.train_classes(seqs, pool, tr.GRU_H, s) for s in tr.GRU_SEEDS]
        for i, x in enumerate(data):
            if of[i] == f:
                q = x.get("prefix")
                F = x["F"] if q is None else np.concatenate([q["F"], x["F"]])
                p = np.mean([tr.gru_out(g, F) for g in grus], 0)
                out[i] = np.asarray(p[len(p) - len(x["F"]):], np.float32)
    return out


def choose(tracks: Sequence[Track], probs: Sequence[F64]) -> dict[str, float]:
    """the operating point and what it gives out of fold"""
    total = sum(len(t.drops) for t in tracks)
    for theta in np.arange(0.5, 1.0, 0.005):
        hs = [starts(t.hops, p, t.hb, float(theta)) for t, p in zip(tracks, probs)]
        ok = [right(h, t.drops) for h, t in zip(hs, tracks)]
        n, good = sum(len(h) for h in hs), sum(int(o.sum()) for o in ok)
        if n and good / n >= PRECISION:
            after = [confirmed_after(int(h), t.hb, t.b, 16) for hh, oo, t in zip(hs, ok, tracks) for h, o in zip(hh, oo) if o]
            a = np.array([v for v in after if v is not None])
            k = next(k for k in (2, 3, 4, 6, 8, 12, 16) if np.mean(a <= k) >= 0.95)
            return dict(theta=round(float(theta), 3), withdraw=k, precision=good / n, recall=good / total, n=n)
    raise ValueError("no threshold reaches the precision")


if __name__ == "__main__":
    args = sys.argv[1:]
    opt: dict[str, str] = {}
    for o in ("--pool", "--oof"):
        if o in args:
            j = args.index(o)
            opt[o] = args[j + 1]
            del args[j:j + 2]
    outdir, srcs = args[0], args[1:]
    os.makedirs(outdir, exist_ok=True)
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    entries: list[Entry] = [x for src in srcs for x in np.load(src, allow_pickle=True)["data"]]
    if "--oof" in opt:
        probs_in: list[F32] = list(np.load(opt["--oof"], allow_pickle=True)["P"])
    else:
        import train as tr_
        probs_in = out_of_fold(entries, tr_.Pool(opt["--pool"]) if "--pool" in opt else None)
        arr = np.empty(len(probs_in), dtype=object)
        arr[:] = probs_in
        np.savez(os.path.join(outdir, "oof.npz"), P=arr)
    tracks = [track(x, P) for x, P in zip(entries, probs_in)]
    of = folds(entries)
    probs: list[F64] = [np.zeros(0)] * len(tracks)
    for f in range(FOLDS):
        m = fit([t for t, g in zip(tracks, of) if g != f])
        for i, t in enumerate(tracks):
            if of[i] == f and len(t.hops):
                probs[i] = np.asarray(m.predict(t.X), np.float64)
    point = choose(tracks, probs)
    print(json.dumps(point))
    fit(tracks).save_model(os.path.join(outdir, "provisional.txt"))
    with open(os.path.join(outdir, "provisional.json"), "w") as fo:
        json.dump(point, fo)
