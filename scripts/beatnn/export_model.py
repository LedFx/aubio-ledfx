"""Export the beat activation network of aubio.tempo("beatnn") to C, with its parity fixture (2026-12-21).

usage: export_model.py CHECKPOINT [--check]

Reads CHECKPOINT (PyTorch: the network's state dict under "state", its
layout under "args") and writes

- src/tempo/beatnn_weights.h: the weights, the front end's constants and the
  tables src/nn/nn.c runs, with a note on where the weights come from;
- tests/src/tempo/beatnn-fixture.h: the beat and downbeat probabilities of a
  short synthetic signal, computed here in numpy (scripts/nn/reference.py)
  on the mel bands aubio measures for it. The C test
  (tests/src/tempo/test-tempo-beatnn.c) runs the same signal through
  aubio.tempo("beatnn") and compares.

Run from the repository root with an aubio built from this tree importable,
in an environment with PyTorch. With --check, that aubio must have been built
with the weights just written: its probabilities on the fixture are compared
with Python's.
"""
import math
import os
import sys
from typing import NamedTuple

import numpy as np
import numpy.typing as npt

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.dirname(HERE))
from nn import cheader as ch  # noqa: E402
from nn import fixture as fx  # noqa: E402
from nn import reference as ref  # noqa: E402

F32 = npt.NDArray[np.float32]
GENERATOR = "scripts/beatnn/export_model.py"

# the front end the network was trained on
SR, HOP, WIN, NB, FMIN, FMAX = 30000, 500, 1024, 48, 30.0, 15000.0

PROVENANCE = """\
  Provenance (2026-12-21)

  - Our own weights, trained by distillation; no third-party audio and no
    teacher's weights are included here.
  - Teachers: Beat This! (Foscarin, Schlueter, Widmer, ISMIR 2024,
    github.com/CPJKU/beat_this; code and weights MIT), the mean beat and
    downbeat logits of its checkpoints final0, final1 and final2, and its
    causal version Beat This! Live (github.com/CPJKU/beat_this_live, commit
    353065f; code and weights MIT). The targets are 0.7 of the first and
    0.3 of the second where both were run (every track and drumless crop,
    and 560 of the augmented crops), else the first alone. Beat This! was
    itself trained on copyrighted and NC-licensed recordings (see its
    README).
  - Audio, used only to compute features and labels, never distributed:
    - Free Music Archive (Defferrard et al., ISMIR 2017, fma_full), 4272
      tracks, 292 hours: 1285 house, techno and trance, 590 drum and bass,
      400 other electronic, 1200 band music, 250 funk, soul and swing, 547
      Latin, Brazilian, African, Balkan, reggae and other world music. Each
      is under its artist's licence: CC BY, BY-SA, BY-ND, BY-NC, BY-NC-SA,
      BY-NC-ND, Sampling Plus, CC0, Free Art or public domain; most are NC.
      Labels: the teachers'.
    - From the same tracks, 4272 crops of 60 s played 0.8 to 1.2 times as
      fast, most of them through a synthetic room, microphone and noise
      chain, labelled by the teacher on that same audio; and 2237 crops with
      the drums removed (a third) or 6 to 20 dB down, separated by Demucs
      htdemucs (MIT), with the labels of the full mix.
    - Raveform (Kim et al., TISMIR 2026), 75 tracks with human beats and
      downbeats (annotations CC BY 4.0); audio from YouTube, used locally
      only. The tracks held out for testing were left out.
    - BRID, the Brazilian Rhythmic Instruments Dataset (Maia et al., AES LAC
      2018, Zenodo 14051323, CC BY 4.0): 42 mixtures, human beats.
    - Uruguayan Candombe drumming (Nunes et al., ISMIR 2015, Zenodo 6533068,
      CC BY 4.0): 29 recordings, human beats.
  - Chosen on other clips: 12 Raveform tracks, further FMA tracks, 40
    Slakh2100 songs (CC BY 4.0), 45 BRID mixtures, 32 RWC Jazz tracks (CC
    BY-NC 4.0) and the validation halves of GTZAN, Ballroom, Hainsworth and
    held-out Raveform. No test clip was trained on.
  - Trained at 30000 Hz with a hop of 500, 15000 steps, the outputs 2 hops
    after the beat.
  - This file: scripts/beatnn/export_model.py. Do not edit it by hand.
  - LedFx is non-commercial; its owner approved non-commercial training
    data for it (2026-12-19).
"""


class Model(NamedTuple):
    mu: F32
    sd: F32
    convs: list[ref.Conv]
    gru: ref.Gru
    out: ref.Dense
    eps: float      # added to the mel bands before the log
    tau: float      # time constant of the running mean, s
    look: float     # hops between a beat and the output it peaks at


def load(path: str) -> Model:
    import torch
    ck = torch.load(path, map_location="cpu", weights_only=True)
    a = ck["args"]
    st: dict[str, F32] = {k: np.asarray(v.numpy(), np.float32) for k, v in ck["state"].items()}
    dil = [int(d) for d in str(a["dil"]).split(",")]
    return Model(st["mu"], st["sd"], [ref.conv(st, f"c{i + 1}", d) for i, d in enumerate(dil)],
                 ref.gru(st, "gru"), ref.dense(st, "fc"), float(a["eps"]), float(a["tau"]), float(a["look"]))


def write_model(m: Model, path: str) -> int:
    """the header; returns the number of weights"""
    H, C = m.out.w.shape[1], m.convs[0].w.shape[0]
    assert m.convs[0].w.shape[2] == 2 * NB == m.mu.size and m.out.w.shape[0] == 2
    guard = "AUBIO_BEATNN_WEIGHTS_H"
    s = ch.begin(GENERATOR, 'The beat activation network of the "beatnn" tempo method.', PROVENANCE, guard)
    hist = sum(((c.w.shape[1] - 1) * c.dilation + 1) * c.w.shape[2] for c in m.convs)
    defs: dict[str, object] = dict(
        BEATNN_NB=NB, BEATNN_C=C, BEATNN_H=H, BEATNN_NCONV=len(m.convs), BEATNN_WIN_S=f"({WIN}. / {SR}.)",
        BEATNN_FMIN=FMIN, BEATNN_FMAX=FMAX, BEATNN_EPS=m.eps, BEATNN_TAU=m.tau, BEATNN_LOOK=m.look)
    s += [ch.define(k, v) for k, v in defs.items()]
    s += ["/* floats of input history the convolutions keep, together */", ch.define("BEATNN_HIST", hist), ""]
    n = 0

    def arr(name: str, v: F32) -> None:
        nonlocal n
        s.append(ch.carr(f"beatnn_{name}", "float", v.ravel(), per_line=6))
        n += v.size

    s.append("/* input scaling: (x - mu) * isd */")
    s.append(ch.carr("beatnn_mu", "float", m.mu, per_line=6))
    s.append(ch.carr("beatnn_isd", "float", (1.0 / m.sd).astype(np.float32), per_line=6))
    s.append("/* causal convolutions: nout rows of ksize x nin, the oldest hop first */")
    for i, c in enumerate(m.convs):
        arr(f"conv{i}_w", c.w)
        arr(f"conv{i}_b", c.b)
    s.append("/* the GRU (PyTorch's layout: gates r, z, n) and the output layer (beat,")
    s.append("   downbeat), row-major */")
    for nm, v in (("gru_wih", m.gru.wih), ("gru_whh", m.gru.whh), ("gru_bih", m.gru.bih), ("gru_bhh", m.gru.bhh),
                  ("out_w", m.out.w), ("out_b", m.out.b)):
        arr(nm, v)
    s.append(ch.tables_comment())
    s.append(ch.table("aubio_nn_scale_t", "beatnn_scale", 2 * NB, "beatnn_mu", "beatnn_isd"))
    s.append(ch.tables("aubio_nn_conv_t", "beatnn_conv", [
        [c.w.shape[2], c.w.shape[0], c.w.shape[1], c.dilation, f"beatnn_conv{i}_w", f"beatnn_conv{i}_b"]
        for i, c in enumerate(m.convs)]))
    s.append(ch.table("aubio_nn_gru_t", "beatnn_gru", C, H, "beatnn_gru_wih", "beatnn_gru_whh", "beatnn_gru_bih",
                      "beatnn_gru_bhh"))
    s.append(ch.table("aubio_nn_dense_t", "beatnn_out", H, 2, "beatnn_out_w", "beatnn_out_b"))
    s += ["", ch.end(guard)]
    with open(path, "w") as fo:
        fo.write("\n".join(s) + "\n")
    return n


def mel_bands(x: F32) -> F32:
    """the mel bands of each hop, as src/tempo/beatnn.c measures them"""
    import aubio
    pv = aubio.pvoc(WIN, HOP)
    fb = aubio.filterbank(NB, WIN)
    fb.set_mel_coeffs(SR, FMIN, FMAX)
    # the filterbank returns the same buffer at each call: copy each hop
    return np.array([np.array(fb(pv(x[i:i + HOP].astype(aubio.float_type))), np.float32)
                     for i in range(0, len(x) - HOP + 1, HOP)])


def activations(m: Model, mel: F32) -> F32:
    """the network in numpy float32: beat and downbeat probabilities a hop"""
    f32 = np.float32
    x = np.log(np.maximum(mel, 0) + f32(m.eps))
    a = f32(math.exp(-HOP / (m.tau * SR)))
    ema = np.empty_like(x)
    e = x[0]
    for i, v in enumerate(x):
        e = a * e + (1 - a) * v
        ema[i] = e
    d = np.zeros_like(x)
    d[1:] = np.maximum(x[1:] - x[:-1], 0)
    h: F32 = (np.concatenate([x - ema, d], 1) - m.mu) * (1.0 / m.sd).astype(f32)
    for c in m.convs:
        h = np.maximum(ref.conv_run(c, h), 0)
    st = np.zeros(m.gru.whh.shape[1], f32)
    out = np.empty((len(h), 2), f32)
    for i, v in enumerate(h):
        st = ref.gru_step(m.gru, v, st)
        out[i] = ref.sigmoid(m.out.w @ st + m.out.b)
    return out


# ---- the parity fixture: a short synthetic signal, also made by the C test
FIX_SECONDS, FIX_BPM = 10, 124


def fixture_signal() -> F32:
    """a kick on every beat, a noise hat on every off-beat and, from 5 s, a
    chord that changes every two beats: computed sample by sample, as the C
    test does"""
    beat, two_pi = 60.0 / FIX_BPM, 6.283185307179586
    notes = (220.0, 261.6, 196.0, 246.9)
    x = np.zeros(SR * FIX_SECONDS, np.float32)
    lcg = fx.Lcg()
    for i in range(len(x)):
        t = i / SR
        tb = math.fmod(t, beat)
        th = math.fmod(t + beat / 2, beat)
        s = 0.5 * math.exp(-tb / 0.08) * math.sin(two_pi * 55.0 * tb)
        s += 0.05 * lcg.noise() * math.exp(-th / 0.015)
        if t >= 5:
            f = notes[int(t / (2 * beat)) % 4]
            s += 0.06 * (math.sin(two_pi * f * t) + math.sin(two_pi * 1.5 * f * t))
        x[i] = s
    return x


def write_fixture(m: Model, path: str) -> tuple[F32, F32]:
    x = fixture_signal()
    P = activations(m, mel_bands(x))
    fx.write(path, GENERATOR,
             ["/* the beat and downbeat probabilities at each hop of the synthetic signal",
              "   of test-tempo-beatnn.c, from the trained network in Python */"],
             dict(FIX_SR=SR, FIX_HOP=HOP, FIX_SECONDS=FIX_SECONDS, FIX_BPM=FIX_BPM, FIX_NHOPS=len(P)),
             ["/* beat, downbeat */", ch.carr("fix_act", "float", P.ravel(), per_line=6)])
    return x, P


def aubio_activations(x: F32) -> F32:
    import aubio
    t = aubio.tempo("beatnn", 4096, HOP, SR)
    out: list[tuple[float, float]] = []
    for i in range(0, len(x) - HOP + 1, HOP):
        t(x[i:i + HOP].astype(aubio.float_type))
        out.append((t.get_activation(), t.get_downbeat_activation()))
    return np.array(out, np.float32)


if __name__ == "__main__":
    model = load(sys.argv[1])
    nw = write_model(model, os.path.join(ROOT, "src", "tempo", "beatnn_weights.h"))
    print("model: %d weights, %d convolutions of %d channels, a GRU of %d"
          % (nw, len(model.convs), model.convs[0].w.shape[0], model.out.w.shape[1]))
    sig, act = write_fixture(model, os.path.join(ROOT, "tests", "src", "tempo", "beatnn-fixture.h"))
    print("fixture: %d hops, beat probability %.3f to %.3f" % (len(act), act[:, 0].min(), act[:, 0].max()))
    if "--check" in sys.argv:
        # this aubio must have been built with the weights just written
        print("max |C - Python| on the fixture: %.2e" % np.abs(aubio_activations(sig) - act).max())
