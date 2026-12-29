"""Write src/notes/notefinder_nn_weights.h from a trained checkpoint.

usage: export_nn.py CHECKPOINT OUT.h

The header holds the network's arrays and the src/nn tables that
src/notes/notefinder.c runs (scripts/nn/cheader.py writes both). The input
standardisation is stored as mu and isd = float32(1 / sd).
"""
import json
import os
import sys
import textwrap

import numpy as np
import numpy.typing as npt
import torch

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
from model import NIN, as_cfg  # noqa: E402
from nn import cheader as ch  # noqa: E402

F32 = npt.NDArray[np.float32]
GENERATOR = "scripts/notefinder/export_nn.py"
GUARD = "AUBIO_NOTEFINDER_NN_WEIGHTS_H"

PROVENANCE = """\
  Provenance (2026-12-21)

  - Trained on the train splits of four sets with note labels:
    - MAESTRO v3.0.0: 80 recordings of its train split, a 300 s excerpt
      of each, labelled from the aligned MIDI with the sustain pedal
      holding notes. Its licence, verbatim: "The dataset is made available
      by Google LLC under a Creative Commons Attribution Non-Commercial
      Share-Alike 4.0 (CC BY-NC-SA 4.0) license."
      (https://magenta.tensorflow.org/datasets/maestro)
    - MusicNet (CC BY 4.0): 300 recordings, 120 s each, with its aligned
      note labels;
    - GuitarSet (CC BY 4.0): players 00 to 03, with its note annotations;
    - Slakh2100-redux (CC BY 4.0): one 60 s excerpt of each of its 1289
      train tracks, synthetic renders of pop and rock MIDI, with the notes
      of their pitched stems. Training only: no synthetic recording chose
      or scored anything.
  - Augmentation: pitch shifts of up to 6 semitones (labels rolled with
    them), level jitter of 6 dB, and, on half the examples, one of LedFx's
    three pre-emphasis biquads.
  - Inputs: 389 linear-frequency bins 10.77 Hz apart, in relative dB, and
    their level (scripts/notefinder/inputs.py, computed the same by
    src/notes/notefinder.c), at 30 kHz with a 4096-point window and a hop
    of 500 and at 44.1 kHz with 4096/512.
  - Model: scripts/notefinder/train_nn.py, a ReLU layer of 96 and two GRU
    layers of 64, label smoothing 0.05, windows of 192 hops, 80000 steps.
    Chosen on validation only (MAESTRO, MusicNet, GuitarSet player 04, RWC
    Popular P001-P012), as were its thresholds; seed 1 of 3, the best on
    validation. The tracker defaults are those tuned for the first network;
    retuning them gained 0.0008 F1 and was not taken.
  - Tested once, after that choice, on recordings used nowhere else:
    MAESTRO's test split (30 recordings of 120 s), URMP (44 pieces, CC0),
    TRIOS (5, CC BY-NC-SA 2.0 UK) and Bach10 (10, no licence stated, used
    under the owner's non-commercial approval). Tracked F1 at 30 kHz/500,
    this network against the one before it (the 168 bands, one GRU): 0.832
    and 0.781, 0.918 and 0.922, 0.891 and 0.880, 0.935 and 0.935.
  - LedFx is non-commercial; its owner approved non-commercial training
    data for it (2026-12-20), as for the sections model's MTG-Jamendo
    data.
  - This file: scripts/notefinder/export_nn.py. Do not edit it by hand.
"""


def f32(t: object) -> F32:
    return np.asarray(t, dtype=np.float32).ravel()


def header(ck: dict[str, object]) -> str:
    c = ck["cfg"]
    st = ck["state"]
    assert isinstance(c, dict) and isinstance(st, dict)
    cfg = as_cfg(c)
    assert cfg["input"] == "lin" and cfg["ctx"] == 1 and cfg["gru"], "src/notes/notefinder.c runs no other shape"
    nin, hid, gru, layers = NIN[cfg["input"]], cfg["hidden"], cfg["gru"], cfg["layers"]
    config = textwrap.wrap(f"Config {json.dumps(cfg)}; best validation step {ck['step']}.", 72)
    s = ch.begin(GENERATOR, "The note finder's pitch class network (front end \"nn\").",
                 PROVENANCE.rstrip("\n") + "\n\n" + "\n".join("  " + line for line in config), GUARD)
    s += [ch.define("NFNN_NIN", nin), ch.define("NFNN_H", hid), ch.define("NFNN_G", gru),
          ch.define("NFNN_LAYERS", layers), ch.define("NFNN_DLIN", "(44100. / 4096.)"), ""]
    s.append(ch.carr("nfnn_mu", "float", f32(st["mu"]), per_line=6))
    s.append(ch.carr("nfnn_isd", "float", (1.0 / f32(st["sd"]).astype(np.float64)).astype(np.float32), per_line=6))
    s.append(ch.carr("nfnn_w1", "float", f32(st["fc1.weight"]), per_line=6))
    s.append(ch.carr("nfnn_b1", "float", f32(st["fc1.bias"]), per_line=6))
    rows: list[list[object]] = []
    for li in range(layers):
        p = f"nfnn_gru{li}"
        for k, short in [("weight_ih", "wih"), ("weight_hh", "whh"), ("bias_ih", "bih"), ("bias_hh", "bhh")]:
            s.append(ch.carr(f"{p}_{short}", "float", f32(st[f"gru.{k}_l{li}"]), per_line=6))
        rows.append([hid if li == 0 else gru, gru, f"{p}_wih", f"{p}_whh", f"{p}_bih", f"{p}_bhh"])
    s.append(ch.carr("nfnn_wo", "float", f32(st["out.weight"]), per_line=6))
    s.append(ch.carr("nfnn_bo", "float", f32(st["out.bias"]), per_line=6))
    s.append(ch.tables_comment())
    s.append(ch.table("aubio_nn_scale_t", "nfnn_scale", nin, "nfnn_mu", "nfnn_isd"))
    s.append(ch.table("aubio_nn_dense_t", "nfnn_fc1", nin, hid, "nfnn_w1", "nfnn_b1"))
    s.append(ch.tables("aubio_nn_gru_t", "nfnn_gru", rows))
    s.append(ch.table("aubio_nn_dense_t", "nfnn_out", gru, 12, "nfnn_wo", "nfnn_bo"))
    s += ["", ch.end(GUARD)]
    return "\n".join(s) + "\n"


if __name__ == "__main__":
    checkpoint: dict[str, object] = torch.load(sys.argv[1], weights_only=False)
    with open(sys.argv[2], "w") as fh:
        fh.write(header(checkpoint))
