"""Export the aubio.sections classifier to C, with its parity fixture (2026-12-19).

usage: export_model.py MODELDIR [--flag ON,OFF,HOLD] [--check]

Reads MODELDIR/lgb.txt, MODELDIR/gru.npz and MODELDIR/riser.json
(train.py) and writes

- src/tempo/sections_model.h: the trees, the class GRUs, the riser GRU and
  the constants of the post-processing, with a note on where the weights
  come from;
- tests/src/tempo/sections-fixture.h: a short synthetic signal's expected
  outputs, computed here from the trained model (LightGBM and a numpy GRU)
  on the features aubio.sections measures for that signal. The C test
  (tests/src/tempo/test-sections.c) runs the same signal through the C
  classifier and compares.

Run from the repository root with an aubio built from this tree importable.
"""
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import features as fe  # noqa: E402

W = (0.4, 0.6, 1.0, 0.0)        # intensity weights: other, buildup, drop, breakdown
SMOOTH = 0.5                    # probability EMA: the share of the last beat
DECMAX = 0.02                   # decay of the running maxima, per beat
DROP_GAP, DROP_NEED, DROP_LOOKBACK = 16, 4, 32

PROVENANCE = """\
  Provenance (2026-12-19)

  - Trained on 554 EDM tracks of the Raveform dataset (Kim et al.,
    TISMIR; annotations CC BY 4.0): audio from YouTube, used locally for
    training only and never distributed, with Raveform's section labels
    (buildup, drop, breakdown; anything else is "other"). The 105
    Raveform tracks held out for scoring were excluded from training and
    tuning.
  - Each track is trained on twice: from its start, and after 60 to 180 s
    of the end of another track with no reset, as a live stream runs one
    track into the next.
  - Direct training on those labels: no teacher model, no other weights.
  - Features: aubio.sections itself (src/tempo/sections.c), at 30 kHz with
    a 1024-point window, a hop of 500 and aubio.tempo("default", 4096,
    500, 30000), through scripts/sections/features.py.
  - Model: scripts/sections/train.py, LightGBM 200 rounds of 15 leaves per
    class and three GRUs of 64 units (seeds 0, 1, 2), averaged; the riser
    is a separate GRU of 32 units on a ramp over the 32 beats before each
    labelled drop start, its knee (0.44) chosen on cross-validation and
    validation together.
  - This file: scripts/sections/export_model.py. Do not edit it by hand.
  - LedFx is non-commercial; its owner approved non-commercial training
    data for it (2026-12-19).
"""


def load(modeldir):
    """the boosted trees, the class GRUs, the riser GRU (or None), the feature
    names and the riser's knee"""
    import json
    import lightgbm as lgb
    bst = lgb.Booster(model_file=os.path.join(modeldir, "lgb.txt"))
    z = np.load(os.path.join(modeldir, "gru.npz"))
    names = [str(s) for s in z["names"]]
    grus = []
    k = 0
    while f"mu{k}" in z:
        grus.append({nm[len(f"g{k}."):]: z[nm] for nm in z.files if nm.startswith(f"g{k}.")})
        grus[-1]["mu"], grus[-1]["sd"] = z[f"mu{k}"], z[f"sd{k}"]
        k += 1
    riser = None
    if "rmu" in z:
        riser = {nm[2:]: z[nm] for nm in z.files if nm.startswith("r.")}
        riser["mu"], riser["sd"] = z["rmu"], z["rsd"]
    meta = json.load(open(os.path.join(modeldir, "riser.json"))) if riser is not None else {"knee": 0.5}
    return bst, grus, riser, names, float(meta["knee"])


def trees(bst):
    """flatten the boosted trees: internal nodes, and leaves as ~index"""
    dm = bst.dump_model()
    assert dm["num_class"] == 4
    feat, thr, left, right, leaf, roots = [], [], [], [], [], []

    def walk(n):
        if "leaf_value" in n:
            leaf.append(n["leaf_value"])
            return ~(len(leaf) - 1)
        assert n["decision_type"] == "<=", n["decision_type"]
        assert n.get("missing_type", "None") == "None", n.get("missing_type")
        i = len(feat)
        feat.append(n["split_feature"])
        # the largest float32 not above the threshold: x <= t then holds for
        # a float32 x exactly when LightGBM's double comparison does
        t = np.float32(n["threshold"])
        if float(t) > n["threshold"]:
            t = np.nextafter(t, np.float32(-np.inf))
        thr.append(t)
        left.append(0)
        right.append(0)
        left[i] = walk(n["left_child"])
        right[i] = walk(n["right_child"])
        return i
    for t in dm["tree_info"]:
        roots.append(walk(t["tree_structure"]))
    return roots, feat, thr, left, right, leaf


def lgb_probs(bst, F):
    return bst.predict(np.asarray(F, np.float64))


def gru_logits(g, F):
    """one GRU's output layer at each beat, in numpy float32, as the C code
    runs it"""
    f32 = np.float32
    isd = (1.0 / g["sd"]).astype(f32)
    H = g["inp.weight"].shape[0]
    h = np.zeros(H, f32)
    out = []

    def sig(x):
        return f32(1) / (f32(1) + np.exp(-x))
    for x in np.asarray(F, f32):
        xn = (x - g["mu"].astype(f32)) * isd
        z0 = np.tanh(g["inp.weight"] @ xn + g["inp.bias"])
        gi = g["gru.weight_ih_l0"] @ z0 + g["gru.bias_ih_l0"]
        gh = g["gru.weight_hh_l0"] @ h + g["gru.bias_hh_l0"]
        r = sig(gi[:H] + gh[:H])
        u = sig(gi[H:2 * H] + gh[H:2 * H])
        n = np.tanh(gi[2 * H:] + r * gh[2 * H:])
        h = ((1 - u) * n + u * h).astype(f32)
        out.append((g["out.weight"] @ h + g["out.bias"]).astype(np.float64))
    return np.array(out)


def gru_probs(g, F):
    """one class GRU's softmax at each beat"""
    o = gru_logits(g, F)
    e = np.exp(o - o.max(1, keepdims=True))
    return e / e.sum(1, keepdims=True)


def riser_raw(r, F):
    """the riser GRU's sigmoid at each beat, before smoothing and scale"""
    if r is None:
        return np.zeros(len(F))
    return 1.0 / (1.0 + np.exp(-gru_logits(r, F)[:, 0]))


def raw_probs(bst, grus, F):
    return 0.5 * (lgb_probs(bst, F) + np.mean([gru_probs(g, F) for g in grus], 0))


def riser_map(v, knee):
    """the riser GRU's smoothed output v onto 0 to 1, with knee at 0.5"""
    return 0.5 * v / knee if v <= knee else 0.5 + 0.5 * (v - knee) / (1.0 - knee)


def post(P, flag, R=None, knee=0.5):
    """smoothing, section, intensity, breakdown flag, drop start and riser, beat
    by beat: the 8 outputs of aubio.sections at each beat"""
    on, off, hold = flag
    out = np.zeros((len(P), 8))
    s = None
    rs = 0.0
    state = cnt = run = 0
    hist = []
    prev = 0
    for k, p in enumerate(P):
        s = p.copy() if s is None else SMOOTH * s + (1 - SMOOTH) * p
        best = int(np.argmax(s))
        inten = float(np.dot(W, s))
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
            rs = R[k] if k == 0 else SMOOTH * rs + (1 - SMOOTH) * R[k]
            out[k, 7] = riser_map(rs, knee)
        out[k, :4] = s
        out[k, 4] = inten
        out[k, 5] = state
        out[k, 6] = drop
    return out


def carr(name, typ, vals, fmt, per_line=8):
    lines = []
    for i in range(0, len(vals), per_line):
        lines.append("  " + ", ".join(fmt(v) for v in vals[i:i + per_line]) + ",")
    return f"static const {typ} {name}[{len(vals)}] = {{\n" + "\n".join(lines) + "\n};\n"


def ffmt(v):
    """a float literal that reads back as exactly this float32"""
    s = "%.9g" % float(np.float32(v))
    if not any(c in s for c in ".e"):
        s += "."
    return s + "f"


def write_model(bst, grus, riser, names, flag, knee, path):
    roots, feat, thr, left, right, leaf = trees(bst)
    nf = len(names)
    assert names == fe.feature_names(), "feature order differs from aubio.sections"
    for g in grus[1:]:
        assert np.array_equal(g["mu"], grus[0]["mu"]) and np.array_equal(g["sd"], grus[0]["sd"])
    H = grus[0]["inp.weight"].shape[0]
    RH = 0 if riser is None else riser["inp.weight"].shape[0]
    if riser is not None:
        assert np.array_equal(riser["mu"], grus[0]["mu"]) and np.array_equal(riser["sd"], grus[0]["sd"])
        assert riser["out.weight"].shape == (1, RH)
    assert max(len(feat), len(leaf)) < 32768, "tree indices are shorts"
    s = ["/* generated by scripts/sections/export_model.py: do not edit */",
         "/* The aubio.sections classifier and its post-processing.", "", PROVENANCE.rstrip(), "*/", "",
         "#ifndef AUBIO_SECTIONS_MODEL_H", "#define AUBIO_SECTIONS_MODEL_H", ""]
    defs = dict(SECTIONS_NFEAT=nf, SECTIONS_LGB_NTREES=len(roots),
                SECTIONS_LGB_NNODES=len(feat), SECTIONS_LGB_NLEAVES=len(leaf), SECTIONS_GRU_N=len(grus),
                SECTIONS_GRU_H=H, SECTIONS_RISER_H=RH, SECTIONS_RISER_KNEE=float(knee), SECTIONS_SMOOTH=SMOOTH, SECTIONS_DECMAX=DECMAX,
                SECTIONS_W_OTHER=W[0], SECTIONS_W_BUILDUP=W[1], SECTIONS_W_DROP=W[2], SECTIONS_W_BREAKDOWN=W[3],
                SECTIONS_FLAG_ON=flag[0], SECTIONS_FLAG_OFF=flag[1], SECTIONS_FLAG_HOLD=int(flag[2]),
                SECTIONS_DROP_GAP=DROP_GAP, SECTIONS_DROP_NEED=DROP_NEED, SECTIONS_DROP_LOOKBACK=DROP_LOOKBACK)
    for k, v in defs.items():
        s.append(f"#define {k} {v!r}" if isinstance(v, float) else f"#define {k} {v}")
    s.append("")
    import textwrap
    s.append("\n".join(textwrap.wrap("/* the features, in order: " + ", ".join(names) + " */", 76,
                                     subsequent_indent="   ")))
    s.append("")
    s.append("/* boosted trees: tree t adds to class t % 4; a node index n >= 0 is a")
    s.append("   split (x[feat] <= thr goes left), n < 0 the leaf ~n */")
    s.append(carr("sections_lgb_root", "short", roots, str, 16))
    s.append(carr("sections_lgb_feat", "unsigned char", feat, str, 16))
    s.append(carr("sections_lgb_thr", "float", thr, ffmt))
    s.append(carr("sections_lgb_left", "short", left, str, 16))
    s.append(carr("sections_lgb_right", "short", right, str, 16))
    s.append(carr("sections_lgb_leaf", "float", leaf, ffmt))
    s.append("/* GRU input scaling, shared by all of them: (x - mu) * isd */")
    s.append(carr("sections_mu", "float", grus[0]["mu"], ffmt))
    s.append(carr("sections_isd", "float", (1.0 / grus[0]["sd"]).astype(np.float32), ffmt))
    parts = [("win", "inp.weight", H * nf), ("bin", "inp.bias", H), ("wih", "gru.weight_ih_l0", 3 * H * H),
             ("whh", "gru.weight_hh_l0", 3 * H * H), ("bih", "gru.bias_ih_l0", 3 * H), ("bhh", "gru.bias_hh_l0", 3 * H),
             ("wout", "out.weight", 4 * H), ("bout", "out.bias", 4)]
    s.append("/* GRUs (PyTorch's layout: gates r, z, n), row-major */")
    for cn, tn, size in parts:
        rows = []
        for g in grus:
            v = np.asarray(g[tn], np.float32).ravel()
            assert v.size == size
            rows.append("  {\n" + "\n".join("    " + ", ".join(ffmt(x) for x in v[i:i + 6]) + ","
                                              for i in range(0, size, 6)) + "\n  },")
        s.append(f"static const float sections_gru_{cn}[{len(grus)}][{size}] = {{\n" + "\n".join(rows) + "\n};\n")
    if riser is not None:
        s.append("/* the riser GRU: one output, through a sigmoid */")
        rparts = [("win", "inp.weight", RH * nf), ("bin", "inp.bias", RH), ("wih", "gru.weight_ih_l0", 3 * RH * RH),
                  ("whh", "gru.weight_hh_l0", 3 * RH * RH), ("bih", "gru.bias_ih_l0", 3 * RH), ("bhh", "gru.bias_hh_l0", 3 * RH),
                  ("wout", "out.weight", RH), ("bout", "out.bias", 1)]
        for cn, tn, size in rparts:
            v = np.asarray(riser[tn], np.float32).ravel()
            assert v.size == size
            s.append(carr(f"sections_rgru_{cn}", "float", v, ffmt, 6))
        parts = parts + [(cn, tn, size / len(grus)) for cn, tn, size in rparts]
    s.append("#endif /* AUBIO_SECTIONS_MODEL_H */")
    with open(path, "w") as f:
        f.write("\n".join(s) + "\n")
    nbytes = len(roots) * 2 + len(feat) * (1 + 4 + 2 + 2) + len(leaf) * 4 + 2 * nf * 4 + \
        len(grus) * 4 * sum(p[2] for p in parts)
    return nbytes


# ---- the parity fixture: a short synthetic signal, also made by the C test
FIX_SR, FIX_HOP, FIX_SECONDS, FIX_BPM = 30000, 500, 24, 126
FIX_NFEAT_BEATS = 16   # beats whose features the fixture keeps, for the classifier alone


def fixture_signal():
    """kick and off-beat hats for 8 s, a pad alone for 8 s, then kick, bass
    and hats louder: computed sample by sample, as the C test does"""
    sr, n = FIX_SR, FIX_SR * FIX_SECONDS
    beat = 60.0 / FIX_BPM
    x = np.zeros(n, np.float32)
    seed = 1
    two_pi = 6.283185307179586
    for i in range(n):
        t = i / sr
        tb = math.fmod(t, beat)
        th = math.fmod(t + beat / 2, beat)
        seed = (seed * 1103515245 + 12345) & 0xffffffff
        noise = ((seed >> 9) & 0xffff) / 32768.0 - 1.0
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


def write_fixture(bst, grus, riser, names, flag, knee, path):
    x = fixture_signal()
    tb, F, O = fe.beat_features(x, FIX_SR, FIX_HOP)
    P = post(raw_probs(bst, grus, F), flag, riser_raw(riser, F), knee)
    nfb = min(FIX_NFEAT_BEATS, len(tb))
    s = ["/* generated by scripts/sections/export_model.py: do not edit */",
         "/* the expected outputs of aubio_sections_do at each beat of the synthetic",
         "   signal of test-sections.c, from the trained model in Python, and the",
         "   features of its first beats, to check the classifier alone */", "",
         f"#define FIX_SR {FIX_SR}", f"#define FIX_HOP {FIX_HOP}", f"#define FIX_SECONDS {FIX_SECONDS}",
         f"#define FIX_BPM {FIX_BPM}", f"#define FIX_NBEATS {len(tb)}",
         f"#define FIX_NFEAT_BEATS {nfb}", f"#define FIX_NFEAT {F.shape[1]}", f"#define FIX_NOUT {P.shape[1]}", "",
         carr("fix_feat", "float", F[:nfb].ravel(), ffmt, 6),
         carr("fix_beat_hop", "unsigned short", [int(round(t * FIX_SR / FIX_HOP)) - 1 for t in tb], str, 16),
         f"/* {P.shape[1]} outputs a beat */",
         carr("fix_out", "float", P.ravel(), ffmt, P.shape[1])]
    with open(path, "w") as f:
        f.write("\n".join(s).rstrip("\n") + "\n")
    return tb, F, O, P


if __name__ == "__main__":
    modeldir = sys.argv[1]
    flag = (0.25, 0.35, 4)
    if "--flag" in sys.argv:
        a = sys.argv[sys.argv.index("--flag") + 1].split(",")
        flag = (float(a[0]), float(a[1]), int(a[2]))
    bst, grus, riser, names, knee = load(modeldir)
    nbytes = write_model(bst, grus, riser, names, flag, knee, os.path.join(ROOT, "src", "tempo", "sections_model.h"))
    print("model: %d trees, %d GRUs of %d, a riser GRU of %d, %d features, %d bytes of weights"
          % (bst.num_trees(), len(grus), grus[0]["inp.weight"].shape[0], 0 if riser is None else riser["inp.weight"].shape[0],
             len(names), nbytes))
    tb, F, O, P = write_fixture(bst, grus, riser, names, flag, knee,
                                os.path.join(ROOT, "tests", "src", "tempo", "sections-fixture.h"))
    print("fixture: %d beats" % len(tb))
    if "--check" in sys.argv:
        # this aubio must have been built with the model just written
        print("max |C - Python| on the fixture: %.2e" % np.abs(O - P).max())
