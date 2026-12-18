"""Export the kick-vs-bass classifier of aubio.drums to C, with its parity fixture (2026-12-19).

usage: export_kick_model.py MODELDIR [--check]

Reads MODELDIR/stage1.txt and MODELDIR/stage2.txt (LightGBM, from
train_kick.py) and writes

- src/onset/drums_kick_model.h: the trees of both stages and the template's
  constants, with a note on where they come from;
- tests/src/onset/drums-kick-fixture.h: a short synthetic signal's kick hits,
  their features as aubio.drums measures them and the probabilities the
  trained model gives them here in Python. The C test
  (tests/src/onset/test-drums.c) runs the same signal through the C
  classifier and compares.

Run from the repository root with an aubio built from this tree importable.
With --check, that aubio must have been built with the model just written:
the probabilities it reports on the fixture are compared with Python's.
"""
import math
import os
import sys
import textwrap

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import kick_features as kf  # noqa: E402

PROVENANCE = """\
  Provenance (2026-12-19)

  - Trained on the kick hits of aubio_drums_do() in four sets of music:
    - 441 synthetic 30 s mixtures: drum stems of Slakh2100 (CC BY 4.0) and
      clips of E-GMD (CC BY 4.0) mixed with Slakh2100 bass and other stems,
      labelled exactly from their drum MIDI;
    - 198 dance tracks of the Free Music Archive (CC BY and CC BY-SA), 120 s
      each, labelled from beats found by Beat This! (MIT): a hit on a beat
      inside a groove is a kick, one away from every beat is not;
    - 77 four-to-the-floor tracks of the Raveform dataset, labelled the
      same way from their annotated beats and drops. The audio comes from
      YouTube: it was used locally for training only and never
      distributed. The 105 Raveform tracks held out for scoring were
      excluded from training and tuning;
    - the 99 Raveform tracks of the training split again, labelled from
      kick onsets in a separated kick stem: Demucs htdemucs (MIT) for the
      drums, then drumsep (MIT) for the kick, in a 4-minute window.
  - No teacher model's weights are included: Beat This! only placed the
    FMA beats, and Demucs and drumsep only separated the kick stems, that
    the labels came from.
  - Features: aubio_drums_do_kick() itself (src/onset/drums.c), at 30 kHz
    with a 1024-point window and a hop of 500, through
    scripts/drums/kick_features.py.
  - Model: scripts/drums/train_kick.py, two stages of LightGBM, 60 rounds
    of 7 leaves each; stage 2 adds a per-stream kick template.
  - This file: scripts/drums/export_kick_model.py. Do not edit it by hand.
  - LedFx is non-commercial; its owner approved non-commercial training
    data for it (2026-12-19).
"""


def load(modeldir):
    import lightgbm as lgb
    return [lgb.Booster(model_file=os.path.join(modeldir, f"stage{k}.txt")) for k in (1, 2)]


def python_probs(stages, X1, t):
    """the probabilities of a stream's kick hits, from their stage 1 features"""
    X1 = np.asarray(X1, np.float32)[:, :kf.NFEAT1]
    p0 = stages[0].predict(X1.astype(np.float64))
    X = np.hstack([X1, kf.template_features(X1, t, p0)])
    return stages[1].predict(X.astype(np.float64)), X


def trees(bst):
    """flatten the boosted trees: internal nodes, and leaves as ~index"""
    dm = bst.dump_model()
    assert dm["num_class"] == 1 and dm["objective"].startswith("binary"), dm["objective"]
    assert "sigmoid:1" in dm["objective"], dm["objective"]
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


def c_probs(model, F):
    """trees as drums.c runs them: float32 comparisons, a double sum"""
    roots, feat, thr, left, right, leaf = model
    F = np.asarray(F, np.float32)
    out = np.empty(len(F))
    for k, x in enumerate(F):
        s = 0.0
        for n in roots:
            while n >= 0:
                n = left[n] if x[feat[n]] <= thr[n] else right[n]
            s += float(np.float32(leaf[~n]))
        out[k] = 1.0 / (1.0 + math.exp(-s))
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


def write_model(stages, path):
    names = kf.feature_names()
    assert stages[0].num_feature() == kf.NFEAT1 and stages[1].num_feature() == kf.NFEAT == len(names)
    assert kf.NFEAT < 256
    s = ["/* generated by scripts/drums/export_kick_model.py: do not edit */",
         "/* The kick-vs-bass classifier of aubio_drums_do_kick().", "", PROVENANCE.rstrip(), "*/", "",
         "#ifndef AUBIO_DRUMS_KICK_MODEL_H", "#define AUBIO_DRUMS_KICK_MODEL_H", "",
         f"#define DRUMS_KICK_NFEAT1 {kf.NFEAT1}", f"#define DRUMS_KICK_NTMPL {kf.NTMPL}",
         f"#define DRUMS_KICK_NFEAT2 {kf.NFEAT}",
         f"#define DRUMS_KICK_TMPL_ALPHA {kf.TMPL_ALPHA!r}", f"#define DRUMS_KICK_TMPL_P0 {kf.TMPL_P0!r}",
         f"#define DRUMS_KICK_TMPL_MAX_S {kf.TMPL_MAX_S!r}", f"#define DRUMS_KICK_TMPL_MAX_N {kf.TMPL_MAX_N}", ""]
    s.append("\n".join(textwrap.wrap("/* the features, in order: " + ", ".join(names) + " */", 76,
                                     subsequent_indent="   ")))
    s.append("")
    s.append("/* the stage 1 features the template follows */")
    s.append(carr("drums_kick_tmpl_cols", "unsigned char", kf.template_columns(), str, 16))
    s.append("/* boosted trees, summed: the probability is 1 / (1 + exp(-sum)); a node")
    s.append("   index n >= 0 is a split (x[feat] <= thr goes left), n < 0 the leaf ~n */")
    models, nbytes = [], kf.NTMPL
    for k, bst in enumerate(stages, 1):
        model = trees(bst)
        roots, feat, thr, left, right, leaf = model
        assert max(len(feat), len(leaf)) < 32768
        s.append(f"#define DRUMS_KICK_S{k}_NTREES {len(roots)}")
        s.append(carr(f"drums_kick_s{k}_root", "short", roots, str, 16))
        s.append(carr(f"drums_kick_s{k}_feat", "unsigned char", feat, str, 16))
        s.append(carr(f"drums_kick_s{k}_thr", "float", thr, ffmt))
        s.append(carr(f"drums_kick_s{k}_left", "short", left, str, 16))
        s.append(carr(f"drums_kick_s{k}_right", "short", right, str, 16))
        s.append(carr(f"drums_kick_s{k}_leaf", "float", leaf, ffmt))
        models.append(model)
        nbytes += len(roots) * 2 + len(feat) * (1 + 4 + 2 + 2) + len(leaf) * 4
    s.append("#endif /* AUBIO_DRUMS_KICK_MODEL_H */")
    with open(path, "w") as f:
        f.write("\n".join(s) + "\n")
    return models, nbytes


# ---- the parity fixture: a short synthetic signal, also made by the C test
FIX_SR, FIX_HOP, FIX_WIN, FIX_SECONDS = 30000, 500, 1024, 8


def fixture_signal():
    """a kick with a falling pitch and a click on every beat at 120 bpm, and
    from 4 s a bassline of sustained notes starting every 0.375 s: computed
    sample by sample, as the C test does"""
    sr, n = FIX_SR, FIX_SR * FIX_SECONDS
    two_pi = 6.283185307179586
    notes = (55.0, 65.4, 73.4, 49.0)
    x = np.zeros(n, np.float32)
    seed = 1
    for i in range(n):
        t = i / sr
        tb = math.fmod(t, 0.5)
        seed = (seed * 1103515245 + 12345) & 0xffffffff
        noise = ((seed >> 9) & 0xffff) / 32768.0 - 1.0
        s = 0.0
        if t >= 0.5:
            ph = 50.0 * tb + 70.0 * 0.02 * (1.0 - math.exp(-tb / 0.02))
            s += 0.6 * math.exp(-tb / 0.12) * math.sin(two_pi * ph)
            s += 0.1 * noise * math.exp(-tb / 0.002)
        if t >= 4.0:
            k = int((t - 4.0) / 0.375)
            tn = t - 4.0 - 0.375 * k
            s += 0.35 * min(1.0, tn / 0.005) * math.sin(two_pi * notes[k % 4] * tn)
        x[i] = s
    return x


def write_fixture(stages, path):
    x = fixture_signal()
    t, F_c, P_c = kf.kick_hits(x, FIX_SR, FIX_HOP, FIX_WIN)
    P, F = python_probs(stages, F_c, t)
    hops = [int(round(v * FIX_SR / FIX_HOP)) - 1 for v in t]
    s = ["/* generated by scripts/drums/export_kick_model.py: do not edit */",
         "/* the kick hits of the synthetic signal of test-drums-kick.c, their",
         "   features and the probability the trained model gives each in Python,",
         "   to check the classifier alone and aubio_drums_do_kick() end to end */", "",
         f"#define FIX_SR {FIX_SR}", f"#define FIX_HOP {FIX_HOP}", f"#define FIX_WIN {FIX_WIN}",
         f"#define FIX_SECONDS {FIX_SECONDS}", f"#define FIX_NHITS {len(t)}", f"#define FIX_NFEAT {kf.NFEAT}", "",
         carr("fix_hit_hop", "unsigned short", hops, str, 16),
         carr("fix_feat", "float", F.ravel(), ffmt, 6),
         carr("fix_prob", "float", P, ffmt, 6)]
    with open(path, "w") as f:
        f.write("\n".join(s).rstrip("\n") + "\n")
    return t, F, P, F_c, P_c


if __name__ == "__main__":
    stages = load(sys.argv[1])
    models, nbytes = write_model(stages, os.path.join(ROOT, "src", "onset", "drums_kick_model.h"))
    print("model: 2 stages of %d and %d trees, %d nodes, %d leaves, %d features, %d bytes of weights"
          % (len(models[0][0]), len(models[1][0]), len(models[0][1]) + len(models[1][1]),
             len(models[0][5]) + len(models[1][5]), kf.NFEAT, nbytes))
    t, F, P, F_c, P_c = write_fixture(stages, os.path.join(ROOT, "tests", "src", "onset", "drums-kick-fixture.h"))
    print("fixture: %d kick hits, %d with p >= 0.3" % (len(t), (P >= 0.3).sum()))
    # the flattened trees, run as drums.c runs them, give LightGBM's
    # probabilities: the export lost nothing
    print("max |exported trees - LightGBM| on the fixture: %.2e" % np.abs(c_probs(models[1], F) - P).max())
    if "--check" in sys.argv:
        # this aubio must have been built with the model just written
        print("max |C - Python| on the fixture: features %.2e, probabilities %.2e"
              % (np.abs(F_c - F).max(), np.abs(P_c - P).max()))
