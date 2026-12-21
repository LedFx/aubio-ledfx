"""The offline teacher of aubio.sections' classifier, and its soft labels (2026-12-21).

usage: teacher.py OUTDIR DATA.npz [DATA.npz ...] [--pool POOL.npz [POOL.npz ...]]

DATA.npz: labelled entries (features.track_entry(), features.stream_entry(),
each with its track id). POOL.npz: unlabelled ones (features.pool_entry()).

The teacher sees whole tracks, so it may look ahead: a bidirectional GRU (2
layers of 96 units a direction) on each beat's aubio.sections features
(scaled by their mean and deviation over the tracks), the 24 band levels of
features.beat_bands() (scaled by their own mean and deviation over the
track), the beat's level (the mean of its bands) against the track's (by its
mean and deviation, and by its median and the 10-90 % range) and its
position in the track (t / duration and 1 - t / duration). It is trained on
the labels of the tracks from their start and in a stream, in 5 folds by
track; each labelled beat gets the probabilities of the fold that did not
train on its track, and the prefix of a stream entry those of its own track
at the nearest beat. Each pool track gets the mean of the 5 fold models on
it, and its prefix those of the track it came from.

Writes OUTDIR/<name of each DATA.npz> with the "soft" probabilities added to
each entry (and its prefix), and, with --pool, OUTDIR/pool/ (F.npy, soft.npy,
index.npy: train.py --pool).
"""
from __future__ import annotations

import os
import sys
from collections.abc import Callable, Mapping, Sequence
from typing import TYPE_CHECKING

import numpy as np
import numpy.typing as npt

F32 = npt.NDArray[np.float32]
F64 = npt.NDArray[np.float64]
I64 = npt.NDArray[np.int64]
if TYPE_CHECKING:
    import torch
    from features import Entry, Part

    # a trained teacher with its input scaling
    Teacher = tuple[torch.nn.Module, F32, F32]

H, LAYERS, EPOCHS, FOLDS = 96, 2, 40, 5


def fstats(entries: Sequence[Entry]) -> tuple[F32, F32]:
    X = np.concatenate([x["F"] for x in entries])
    return X.mean(0), X.std(0) + 1e-6


def inputs(x: Entry, fs: tuple[F32, F32]) -> F32:
    """the teacher's inputs for the beats of one track (its main part)"""
    mu, s = fs
    F = (np.asarray(x["F"], np.float32) - mu) / s
    b = np.asarray(x["bands"], np.float32)
    bz = (b - b.mean(0)) / (b.std(0) + 1e-3)
    lvl = b.mean(1, keepdims=True)
    lz = (lvl - lvl.mean()) / (lvl.std() + 1e-3)
    q = np.percentile(lvl, [10, 50, 90])
    lr = (lvl - q[1]) / (q[2] - q[0] + 1e-3)
    pos = (np.asarray(x["tb"]) / max(float(x.get("dur", x["tb"][-1])), 1.0))[:, None]
    return np.concatenate([F, bz, lz, lr, pos, 1 - pos], 1).astype(np.float32)


def net(d: int, h: int, layers: int, nout: int = 4):
    import torch
    import torch.nn as nn

    class BiGRU(nn.Module):
        def __init__(s) -> None:
            super().__init__()
            s.inp = nn.Linear(d, h)
            s.drop = nn.Dropout(0.2)
            s.rnn = nn.GRU(h, h, num_layers=layers, batch_first=True, bidirectional=True, dropout=0.2 if layers > 1 else 0.0)
            s.out = nn.Linear(2 * h, nout)

        def forward(s, x: torch.Tensor) -> torch.Tensor:
            y, _ = s.rnn(torch.tanh(s.inp(s.drop(x))))
            return s.out(s.drop(y))
    return BiGRU()


def class_weights(Y: Sequence[I64]) -> F64:
    c = np.bincount(np.concatenate(Y), minlength=4).astype(float)
    return c.sum() / (4 * np.maximum(c, 1))


def train_fold(seqs: Sequence[tuple[F32, I64]], seed: int) -> Teacher:
    """one teacher on (inputs, labels) sequences"""
    import torch
    import torch.nn as nn
    dev = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    torch.manual_seed(seed)
    rng = np.random.default_rng(seed)
    X = np.concatenate([s[0] for s in seqs])
    mu, sd = X.mean(0), X.std(0) + 1e-6
    w = torch.tensor(class_weights([s[1] for s in seqs]), dtype=torch.float32, device=dev)
    d = X.shape[1]
    m = net(d, H, LAYERS).to(dev)
    nb = (len(seqs) + 7) // 8
    opt = torch.optim.AdamW(m.parameters(), 3e-3, weight_decay=1e-3)
    sched = torch.optim.lr_scheduler.OneCycleLR(opt, max_lr=3e-3, total_steps=EPOCHS * nb, pct_start=0.15)
    ts = [((x - mu) / sd, y) for x, y in seqs]
    for ep in range(EPOCHS):
        m.train()
        order = rng.permutation(len(ts))
        for b in range(0, len(order), 8):
            bl = [ts[j] for j in order[b:b + 8]]
            L = max(len(y) for _, y in bl)
            xb = np.zeros((len(bl), L, d), np.float32)
            yb = np.zeros((len(bl), L), np.int64)
            mb = np.zeros((len(bl), L), np.float32)
            for k, (x, y) in enumerate(bl):
                xb[k, :len(y)], yb[k, :len(y)], mb[k, :len(y)] = x, y, 1
            xt = torch.from_numpy(xb).to(dev)
            xt = xt + 0.05 * torch.randn_like(xt)
            yt, mt = torch.from_numpy(yb).to(dev), torch.from_numpy(mb).to(dev)
            lp = torch.log_softmax(m(xt), -1)
            loss = (-w[yt] * lp.gather(2, yt[..., None])[..., 0] * mt).sum() / mt.sum().clamp_min(1.0)
            opt.zero_grad()
            loss.backward()
            nn.utils.clip_grad_norm_(m.parameters(), 1.0)
            opt.step()
            sched.step()
    m.eval()
    return m, mu, sd


def predict(model: Teacher, X: F32) -> F32:
    import torch
    m, mu, sd = model
    dev = next(m.parameters()).device
    with torch.no_grad():
        return torch.softmax(m(torch.tensor((X - mu) / sd, dtype=torch.float32, device=dev)[None])[0], -1).cpu().numpy()


def nearest(src_tb: F64, src_p: F32, tb: npt.ArrayLike) -> F32:
    """src_p at the beat of src_tb nearest each time of tb"""
    t = np.asarray(tb, np.float64)
    j = np.clip(np.searchsorted(src_tb, t), 1, len(src_tb) - 1)
    j = np.where(np.abs(src_tb[j - 1] - t) < np.abs(src_tb[j] - t), j - 1, j)
    return src_p[j]


def log_err(*a: object) -> None:
    print(*a, file=sys.stderr, flush=True)


def teach(fresh: Sequence[Entry], stream: Sequence[Entry], log: Callable[..., None] = log_err
          ) -> tuple[list[Teacher], tuple[F32, F32], dict[str, F32], dict[str, F32]]:
    """the 5 fold models, and the out-of-fold probabilities of each fresh and
    stream entry's main part, by track id"""
    fs = fstats(fresh)
    ids = sorted({str(x.get("id")) for x in fresh})
    perm = np.random.default_rng(0).permutation(len(ids))
    fold_of = {ids[i]: k % FOLDS for k, i in enumerate(perm)}
    both = list(fresh) + list(stream)
    oof: dict[str, F32] = {}
    oofs: dict[str, F32] = {}
    models: list[Teacher] = []
    for f in range(FOLDS):
        seqs = [(inputs(x, fs), np.asarray(x["y"], np.int64)) for x in both if fold_of[str(x.get("id"))] != f]
        m = train_fold(seqs, f)
        models.append(m)
        for x, out in [(x, oof) for x in fresh] + [(x, oofs) for x in stream]:
            tid = str(x.get("id"))
            if fold_of[tid] == f:
                out[tid] = predict(m, inputs(x, fs))
        log("teacher fold", f, "done")
    return models, fs, oof, oofs


def label_labelled(entries: Sequence[Entry], oof: Mapping[str, F32], oofs: Mapping[str, F32],
                   fresh_tb: Mapping[str, F64]) -> list[Entry]:
    """the soft labels of labelled entries: their own track's out-of-fold
    probabilities, and for a prefix the previous track's at the nearest beat"""
    out: list[Entry] = []
    for x in entries:
        e = x.copy()
        prefix = x.get("prefix")
        tid = x.get("id")
        assert tid is not None, "teacher.py needs each entry's track id"
        e["soft"] = np.asarray((oofs if prefix is not None else oof)[tid], np.float32)
        if prefix is not None:
            p = prefix.copy()
            pid = p.get("id")
            if pid is not None and pid in oof:
                p["soft"] = np.asarray(nearest(fresh_tb[pid], oof[pid], p["tb"]), np.float32)
            else:
                p["soft"] = np.eye(4, dtype=np.float32)[np.asarray(p["y"])]
            e["prefix"] = p
        out.append(e)
    return out


def write_pool(path: str, pool: Sequence[Entry], models: Sequence[Teacher], fs: tuple[F32, F32]) -> None:
    """the pool directory of train.py: each entry's prefix and track as one
    sequence, with the mean of the fold models' probabilities"""
    P: dict[str, F32] = {}
    tb_of: dict[str, F64] = {}
    for x in pool:
        tid = x.get("id")
        assert tid is not None, "teacher.py needs each entry's track id"
        P[tid] = np.asarray(np.mean([predict(m, inputs(x, fs)) for m in models], 0), np.float32)
        tb_of[tid] = np.asarray(x["tb"])
    F: list[npt.NDArray[np.float16]] = []
    S: list[npt.NDArray[np.float16]] = []
    index: list[tuple[int, int]] = []
    off = 0
    for x in pool:
        tid = str(x.get("id"))
        p = x.get("prefix")
        pid = None if p is None else p.get("id")
        if p is not None and pid is not None and pid in P:
            f = np.concatenate([p["F"], x["F"]])
            s = np.concatenate([nearest(tb_of[pid], P[pid], np.asarray(p["tb"])), P[tid]])
        else:
            f, s = np.asarray(x["F"]), P[tid]
        F.append(f.astype(np.float16))
        S.append(s.astype(np.float16))
        index.append((off, len(f)))
        off += len(f)
    os.makedirs(path, exist_ok=True)
    np.save(os.path.join(path, "F.npy"), np.concatenate(F))
    np.save(os.path.join(path, "soft.npy"), np.concatenate(S))
    np.save(os.path.join(path, "index.npy"), np.array(index, np.int64))


if __name__ == "__main__":
    args = sys.argv[1:]
    pools: list[str] = []
    if "--pool" in args:
        i = args.index("--pool")
        pools = args[i + 1:]
        del args[i:]
    outdir, srcs = args[0], args[1:]
    os.makedirs(outdir, exist_ok=True)
    files: dict[str, list[Entry]] = {src: list(np.load(src, allow_pickle=True)["data"]) for src in srcs}
    allx = [x for v in files.values() for x in v]
    fresh = [x for x in allx if x.get("prefix") is None]
    stream = [x for x in allx if x.get("prefix") is not None]
    models, fs, oof, oofs = teach(fresh, stream)
    fresh_tb = {str(x.get("id")): np.asarray(x["tb"]) for x in fresh}
    for src, entries in files.items():
        out = label_labelled(entries, oof, oofs, fresh_tb)
        np.savez(os.path.join(outdir, os.path.basename(src)), data=np.array(out, dtype=object))
    if pools:
        pool: list[Entry] = [x for src in pools for x in np.load(src, allow_pickle=True)["data"]]
        write_pool(os.path.join(outdir, "pool"), pool, models, fs)
