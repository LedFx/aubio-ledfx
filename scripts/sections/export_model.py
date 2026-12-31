"""Export the aubio.sections classifier to C, with its parity fixture (2026-12-21).

usage: export_model.py MODELDIR [--flag ON,OFF,HOLD] [--check]

Reads MODELDIR/gru.npz and MODELDIR/riser.json (train.py), and
MODELDIR/lgb.txt if the model has boosted trees, and writes

- src/tempo/sections_model.h: the trees (if any), the class GRUs, the riser GRU and
  the constants of the post-processing, with a note on where the weights
  come from;
- tests/src/tempo/sections-fixture.h: a short synthetic signal's expected
  outputs, computed here from the trained model (numpy GRUs, and LightGBM)
  on the features aubio.sections measures for that signal. The C test
  (tests/src/tempo/test-sections.c) runs the same signal through the C
  classifier and compares.

Run from the repository root with an aubio built from this tree importable.
"""
import json
import math
import os
import sys
from collections.abc import Sequence
from typing import NamedTuple, Protocol

import numpy as np
import numpy.typing as npt

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.dirname(HERE))
import features as fe  # noqa: E402
from nn import cheader as ch  # noqa: E402
from nn import fixture as fx  # noqa: E402
from nn import reference as ref  # noqa: E402
from nn import trees as tr  # noqa: E402

F32 = npt.NDArray[np.float32]
F64 = npt.NDArray[np.float64]
Net = dict[str, F32]            # a GRU's PyTorch state, with its "mu" and "sd"

W = (0.4, 0.6, 1.0, 0.0)        # intensity weights: other, buildup, drop, breakdown
SMOOTH = 0.5                    # probability EMA: the share of the last beat
DECMAX = 0.02                   # decay of the running maxima, per beat
DROP_GAP, DROP_NEED, DROP_LOOKBACK = 16, 4, 32
GENERATOR = "scripts/sections/export_model.py"

PROVENANCE = """\
  Provenance (2026-12-21)

  - Trained on 553 EDM tracks of the Raveform dataset (Kim et al.,
    TISMIR; annotations CC BY 4.0): audio from YouTube, used locally for
    training only and never distributed, with Raveform's section labels
    (buildup, drop, breakdown; anything else is "other"). The 105
    Raveform tracks held out for scoring were excluded from training and
    tuning.
  - Each track is trained on twice: from its start, and after 60 to 180 s
    of the end of another track with no reset, as a live stream runs one
    track into the next.
  - Distilled from an offline teacher (scripts/sections/teacher.py): a
    bidirectional GRU over whole tracks, on these features and on the
    log power of 24 bands per beat, trained on the same 553 tracks. Its
    out-of-fold probabilities are half the loss on those tracks, beside
    the labels; its probabilities are the only labels on 13,231 unlabelled
    electronic tracks, each heard after the end of another: 11,198 from
    the Free Music Archive and 2,033 from MTG-Jamendo, each under its own
    licence (Creative Commons for all but 15: CC0, public domain, Sampling
    Plus, Art Libre; most non-commercial), used locally for training only
    and never distributed. The teacher's own weights are not shipped.
  - Features: aubio.sections itself (src/tempo/sections.c), at 30 kHz with
    a 1024-point window, a hop of 500 and what is now
    aubio.tempo("specflux", 4096, 500, 30000), "default" then, through
    scripts/sections/features.py.
  - Model: scripts/sections/train.py, eight GRUs of 64 units (seeds 0 to
    7), averaged, no trees; the riser is a separate GRU of 32 units on a
    ramp over the 32 beats before each labelled drop start, its knee
    chosen on cross-validation and validation together.
  - This file: scripts/sections/export_model.py. Do not edit it by hand.
  - LedFx is non-commercial; its owner approved non-commercial training
    data for it (2026-12-19).
"""


class Booster(tr.Booster, Protocol):
    """what this script uses of a lightgbm.Booster"""
    def predict(self, X: F64) -> F64: ...
    def num_trees(self) -> int: ...


class Model(NamedTuple):
    bst: Booster | None
    grus: list[Net]
    riser: Net | None
    names: list[str]
    knee: float


def load(modeldir: str) -> Model:
    """the boosted trees (or None), the class GRUs, the riser GRU (or None),
    the feature names and the riser's knee"""
    bst: Booster | None = None
    if os.path.exists(os.path.join(modeldir, "lgb.txt")):
        import lightgbm as lgb
        bst = lgb.Booster(model_file=os.path.join(modeldir, "lgb.txt"))
    z = np.load(os.path.join(modeldir, "gru.npz"))
    names = [str(s) for s in z["names"]]
    grus: list[Net] = []
    k = 0
    while f"mu{k}" in z:
        grus.append({nm[len(f"g{k}."):]: z[nm] for nm in z.files if nm.startswith(f"g{k}.")})
        grus[-1]["mu"], grus[-1]["sd"] = z[f"mu{k}"], z[f"sd{k}"]
        k += 1
    riser: Net | None = None
    if "rmu" in z:
        riser = {nm[2:]: z[nm] for nm in z.files if nm.startswith("r.")}
        riser["mu"], riser["sd"] = z["rmu"], z["rsd"]
    knee = 0.5
    if riser is not None:
        with open(os.path.join(modeldir, "riser.json")) as f:
            knee = float(json.load(f)["knee"])
    return Model(bst, grus, riser, names, knee)


def lgb_probs(bst: Booster, F: npt.ArrayLike) -> F64:
    return bst.predict(np.asarray(F, np.float64))


def gru_logits(g: Net, F: npt.ArrayLike) -> F64:
    """one GRU's output layer at each beat, in numpy float32"""
    return ref.gru_net(F, g["mu"], g["sd"], ref.dense(g, "inp"), np.tanh, ref.gru(g, "gru"), ref.dense(g, "out"))


def gru_probs(g: Net, F: npt.ArrayLike) -> F64:
    """one class GRU's softmax at each beat"""
    o = gru_logits(g, F)
    e = np.exp(o - o.max(1, keepdims=True))
    return e / e.sum(1, keepdims=True)


def riser_raw(r: Net | None, F: npt.ArrayLike) -> F64:
    """the riser GRU's sigmoid at each beat, before smoothing and scale"""
    if r is None:
        return np.zeros(len(np.asarray(F)))
    return 1.0 / (1.0 + np.exp(-gru_logits(r, F)[:, 0]))


def raw_probs(bst: Booster | None, grus: Sequence[Net], F: npt.ArrayLike) -> F64:
    g = np.mean([gru_probs(g, F) for g in grus], 0)
    return g if bst is None else 0.5 * (lgb_probs(bst, F) + g)


def riser_map(v: float, knee: float) -> float:
    """the riser GRU's smoothed output v onto 0 to 1, with knee at 0.5"""
    return 0.5 * v / knee if v <= knee else 0.5 + 0.5 * (v - knee) / (1.0 - knee)


def post(P: F64, flag: tuple[float, float, int], R: F64 | None = None, knee: float = 0.5) -> F64:
    """smoothing, section, intensity, breakdown flag, drop start and riser, beat
    by beat: the 8 outputs of aubio.sections at each beat"""
    on, off, hold = flag
    out = np.zeros((len(P), 8))
    s: F64 | None = None
    rs = 0.0
    state = cnt = run = 0
    hist: list[int] = []
    prev = 0
    for k, p in enumerate(P):
        cur: F64 = p.copy() if s is None else SMOOTH * s + (1 - SMOOTH) * p
        s = cur
        best = int(np.argmax(cur))
        inten = float(np.dot(np.asarray(W), cur))
        if not state:
            cnt = cnt + 1 if inten < on else 0
            if cnt >= hold:
                state = 1
        elif inten > off:
            state = cnt = 0
        drop = 0
        if k > 0:
            if best == 2 and prev != 2 and run >= DROP_GAP and sum(hist[-DROP_LOOKBACK:]) >= DROP_NEED:
                drop = 1
            run = 0 if best == 2 else run + 1
        hist.append(int(best in (1, 3)))
        prev = best
        if R is not None:
            rs = float(R[k]) if k == 0 else SMOOTH * rs + (1 - SMOOTH) * float(R[k])
            out[k, 7] = riser_map(rs, knee)
        out[k, :4] = cur
        out[k, 4] = inten
        out[k, 5] = state
        out[k, 6] = drop
    return out


# the arrays of a GRU in the header: C name, PyTorch name, size for H units
# on nf features and nout outputs
def gru_parts(H: int, nf: int, nout: int) -> list[tuple[str, str, int]]:
    return [("win", "inp.weight", H * nf), ("bin", "inp.bias", H), ("wih", "gru.weight_ih_l0", 3 * H * H),
            ("whh", "gru.weight_hh_l0", 3 * H * H), ("bih", "gru.bias_ih_l0", 3 * H), ("bhh", "gru.bias_hh_l0", 3 * H),
            ("wout", "out.weight", nout * H), ("bout", "out.bias", nout)]


def gru_tables(prefix: str, nf: int, H: int, nout: int, idx: str = "") -> list[str]:
    """the fields of the input layer, the GRU and the output layer of the
    GRU whose arrays are prefix_win ... (index idx, if they have rows)"""
    def a(nm: str) -> str:
        return f"{prefix}_{nm}{idx}"
    return [f"{nf}, {H}, {a('win')}, {a('bin')}", f"{H}, {H}, {a('wih')}, {a('whh')}, {a('bih')}, {a('bhh')}",
            f"{H}, {nout}, {a('wout')}, {a('bout')}"]


def write_model(m: Model, flag: tuple[float, float, int], path: str) -> int:
    f = None
    if m.bst is not None:
        nclass = m.bst.dump_model()["num_class"]
        assert nclass == 4, f"a sections model has 4 classes, not {nclass}"
        f = tr.flatten(m.bst)
    nf = len(m.names)
    assert m.names == fe.feature_names(), "feature order differs from aubio.sections"
    for g in m.grus[1:]:
        assert np.array_equal(g["mu"], m.grus[0]["mu"]) and np.array_equal(g["sd"], m.grus[0]["sd"])
    H = m.grus[0]["inp.weight"].shape[0]
    RH = 0 if m.riser is None else m.riser["inp.weight"].shape[0]
    if m.riser is not None:
        assert np.array_equal(m.riser["mu"], m.grus[0]["mu"]) and np.array_equal(m.riser["sd"], m.grus[0]["sd"])
        assert m.riser["out.weight"].shape == (1, RH)
    guard = "AUBIO_SECTIONS_MODEL_H"
    s = ch.begin(GENERATOR, "The aubio.sections classifier and its post-processing.", PROVENANCE, guard)
    defs: dict[str, object] = dict(
        SECTIONS_NFEAT=nf, SECTIONS_LGB_NTREES=0 if f is None else len(f.roots),
        SECTIONS_LGB_NNODES=0 if f is None else len(f.feat), SECTIONS_LGB_NLEAVES=0 if f is None else len(f.leaf),
        SECTIONS_GRU_N=len(m.grus), SECTIONS_GRU_H=H, SECTIONS_RISER_H=RH,
        SECTIONS_RISER_KNEE=float(m.knee), SECTIONS_SMOOTH=SMOOTH, SECTIONS_DECMAX=DECMAX,
        SECTIONS_W_OTHER=W[0], SECTIONS_W_BUILDUP=W[1], SECTIONS_W_DROP=W[2], SECTIONS_W_BREAKDOWN=W[3],
        SECTIONS_FLAG_ON=flag[0], SECTIONS_FLAG_OFF=flag[1], SECTIONS_FLAG_HOLD=int(flag[2]),
        SECTIONS_DROP_GAP=DROP_GAP, SECTIONS_DROP_NEED=DROP_NEED, SECTIONS_DROP_LOOKBACK=DROP_LOOKBACK)
    s += [ch.define(k, v) for k, v in defs.items()]
    s += ["", ch.names_comment(m.names), ""]
    if f is not None:
        s.append("/* boosted trees: tree t adds to class t % 4; a node index n >= 0 is a")
        s.append("   split (x[feat] <= thr goes left), n < 0 the leaf ~n */")
        s += tr.arrays("sections_lgb", f)
    s.append("/* GRU input scaling, shared by all of them: (x - mu) * isd */")
    s.append(ch.carr("sections_mu", "float", m.grus[0]["mu"]))
    s.append(ch.carr("sections_isd", "float", (1.0 / m.grus[0]["sd"]).astype(np.float32)))
    parts = gru_parts(H, nf, 4)
    s.append("/* GRUs (PyTorch's layout: gates r, z, n), row-major */")
    for cn, tn, size in parts:
        rows = [np.asarray(g[tn], np.float32).ravel() for g in m.grus]
        assert rows[0].size == size
        s.append(ch.carr2(f"sections_gru_{cn}", rows))
    nbytes = 2 * nf * 4 + len(m.grus) * 4 * sum(p[2] for p in parts)
    if f is not None:
        nbytes += len(f.roots) * 2 + len(f.feat) * (1 + 4 + 2 + 2) + len(f.leaf) * 4
    if m.riser is not None:
        s.append("/* the riser GRU: one output, through a sigmoid */")
        rparts = gru_parts(RH, nf, 1)
        for cn, tn, size in rparts:
            v = np.asarray(m.riser[tn], np.float32).ravel()
            assert v.size == size
            s.append(ch.carr(f"sections_rgru_{cn}", "float", v, per_line=6))
        nbytes += 4 * sum(p[2] for p in rparts)
    s.append(ch.tables_comment())
    if f is not None:
        s.append(tr.trees_table("sections_lgb", "sections_lgb", f, 4))
    s.append(ch.table("aubio_nn_scale_t", "sections_scale", nf, "sections_mu", "sections_isd"))
    rows = [gru_tables("sections_gru", nf, H, 4, f"[{k}]") for k in range(len(m.grus))]
    s.append(ch.tables("aubio_nn_dense_t", "sections_gru_in", [[r[0]] for r in rows]))
    s.append(ch.tables("aubio_nn_gru_t", "sections_gru_rnn", [[r[1]] for r in rows]))
    s.append(ch.tables("aubio_nn_dense_t", "sections_gru_out", [[r[2]] for r in rows]))
    if m.riser is not None:
        r = gru_tables("sections_rgru", nf, RH, 1)
        s.append(ch.table("aubio_nn_dense_t", "sections_rgru_in", r[0]))
        s.append(ch.table("aubio_nn_gru_t", "sections_rgru_rnn", r[1]))
        s.append(ch.table("aubio_nn_dense_t", "sections_rgru_out", r[2]))
    s += ["", ch.end(guard)]
    with open(path, "w") as fo:
        fo.write("\n".join(s) + "\n")
    return nbytes


# ---- the parity fixture: a short synthetic signal, also made by the C test
FIX_SR, FIX_HOP, FIX_SECONDS, FIX_BPM = 30000, 500, 24, 126
FIX_NFEAT_BEATS = 16   # beats whose features the fixture keeps, for the classifier alone


def fixture_signal() -> F32:
    """kick and off-beat hats for 8 s, a pad alone for 8 s, then kick, bass
    and hats louder: computed sample by sample, as the C test does"""
    sr, n = FIX_SR, FIX_SR * FIX_SECONDS
    beat = 60.0 / FIX_BPM
    x = np.zeros(n, np.float32)
    lcg = fx.Lcg()
    two_pi = 6.283185307179586
    for i in range(n):
        t = i / sr
        tb = math.fmod(t, beat)
        th = math.fmod(t + beat / 2, beat)
        noise = lcg.noise()
        s = 0.0
        if t < 8 or t >= 16:
            g = 1.0 if t < 8 else 1.6
            s += g * 0.5 * math.exp(-tb / 0.05) * math.sin(two_pi * 55.0 * tb)
            s += g * 0.08 * noise * math.exp(-th / 0.015)
        if t >= 8:
            g = 0.15 if t < 16 else 0.1
            s += g * (math.sin(two_pi * 220.0 * t) + math.sin(two_pi * 277.2 * t) + math.sin(two_pi * 329.6 * t))
        if t >= 16:
            s += 0.2 * math.sin(two_pi * 55.0 * t) * (1.0 - math.exp(-tb / 0.1))
        x[i] = s
    return x


def write_fixture(m: Model, flag: tuple[float, float, int], path: str) -> tuple[F64, F32, F32, F64]:
    x = fixture_signal()
    tb, F, O = fe.beat_features(x, FIX_SR, FIX_HOP)
    P = post(raw_probs(m.bst, m.grus, F), flag, riser_raw(m.riser, F), m.knee)
    nfb = min(FIX_NFEAT_BEATS, len(tb))
    fx.write(path, GENERATOR,
             ["/* the expected outputs of aubio_sections_do at each beat of the synthetic",
              "   signal of test-sections.c, from the trained model in Python, and the",
              "   features of its first beats, to check the classifier alone */"],
             dict(FIX_SR=FIX_SR, FIX_HOP=FIX_HOP, FIX_SECONDS=FIX_SECONDS, FIX_BPM=FIX_BPM, FIX_NBEATS=len(tb),
                  FIX_NFEAT_BEATS=nfb, FIX_NFEAT=F.shape[1], FIX_NOUT=P.shape[1]),
             [ch.carr("fix_feat", "float", F[:nfb].ravel(), per_line=6),
              ch.carr("fix_beat_hop", "unsigned short", [int(round(t * FIX_SR / FIX_HOP)) - 1 for t in tb], ch.ints, 16),
              f"/* {P.shape[1]} outputs a beat */",
              ch.carr("fix_out", "float", P.ravel(), per_line=P.shape[1])])
    return tb, F, O, P


if __name__ == "__main__":
    modeldir = sys.argv[1]
    flag = (0.25, 0.35, 4)
    if "--flag" in sys.argv:
        a = sys.argv[sys.argv.index("--flag") + 1].split(",")
        flag = (float(a[0]), float(a[1]), int(a[2]))
    m = load(modeldir)
    nbytes = write_model(m, flag, os.path.join(ROOT, "src", "tempo", "sections_model.h"))
    print("model: %d trees, %d GRUs of %d, a riser GRU of %d, %d features, %d bytes of weights"
          % (0 if m.bst is None else m.bst.num_trees(), len(m.grus), m.grus[0]["inp.weight"].shape[0],
             0 if m.riser is None else m.riser["inp.weight"].shape[0], len(m.names), nbytes))
    tb, F, O, P = write_fixture(m, flag, os.path.join(ROOT, "tests", "src", "tempo", "sections-fixture.h"))
    print("fixture: %d beats" % len(tb))
    if "--check" in sys.argv:
        # this aubio must have been built with the model just written
        print("max |C - Python| on the fixture: %.2e" % np.abs(O - P).max())
