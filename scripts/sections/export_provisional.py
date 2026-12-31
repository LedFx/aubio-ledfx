"""Export the provisional drop start of aubio.sections to C, with its parity
fixture (2026-12-21).

usage: export_provisional.py MODELDIR SECTIONS_MODELDIR [--check]

Reads MODELDIR/provisional.txt and provisional.json (provisional.py), and
the section classifier of SECTIONS_MODELDIR (train.py), and writes

- src/tempo/sections_provisional_model.h: the trees and the operating point;
- tests/src/tempo/sections-provisional-fixture.h: for a short synthetic
  signal, what the C code must give: the probability at each hop where one is
  computed, and the hops where a provisional drop start is reported and
  settled, from the references in Python (export_model.py, provisional.py) on
  the features and levels the library measures.

Run from the repository root with an aubio built from this tree importable;
--check compares that aubio with the fixture (build it again first if the
model changed).
"""
from __future__ import annotations

import json
import math
import os
import sys

import numpy as np
import numpy.typing as npt

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.dirname(HERE))
import aubio  # noqa: E402
import export_model as em  # noqa: E402
import features as fe  # noqa: E402
import provisional as pv  # noqa: E402
from nn import cheader as ch  # noqa: E402
from nn import fixture as fx  # noqa: E402
from nn import trees as tr  # noqa: E402

F32 = npt.NDArray[np.float32]
F64 = npt.NDArray[np.float64]
I64 = npt.NDArray[np.int64]
GENERATOR = "scripts/sections/export_provisional.py"
FIX_BPM, FIX_SECONDS, FIX_QUIET, FIX_LOUD = 126, 48, 48, 80      # FIX_QUIET and FIX_LOUD in beats
PROVENANCE = """\
  Provenance (2026-12-21)

  - Trained on the 553 EDM tracks of the Raveform dataset that the section
    classifier was trained on (sections_model.h: annotations CC BY 4.0,
    audio used locally for training only and never distributed), on their
    labelled drop starts. The section probabilities it reads were out of
    fold. The 105 Raveform tracks held out for scoring were excluded from
    training and tuning.
  - Features: scripts/sections/provisional.py is the reference of what
    src/tempo/sections.c computes, at 30 kHz with a 1024-point window and a
    hop of 500.
  - Model: scripts/sections/provisional.py, LightGBM, 100 trees of 15
    leaves; the threshold is the lowest with a precision of 0.80 out of
    fold, and the withdrawal the number of beats by which 95 % of the right
    ones that the drop start confirms were confirmed.
  - This file: scripts/sections/export_provisional.py. Do not edit it by
    hand.
"""


def fixture_signal() -> F32:
    """kick, hats and bass, a pad alone from beat FIX_QUIET, and the first part
    again, louder, from beat FIX_LOUD; also in tests/src/tempo/test-sections-provisional.c"""
    x = np.zeros(fe.SR * FIX_SECONDS, np.float32)
    lcg = fx.Lcg()
    beat, two_pi = 60.0 / FIX_BPM, 2 * math.pi
    for i in range(len(x)):
        t = i / fe.SR
        tb, th = math.fmod(t, beat), math.fmod(t + beat / 2, beat)
        noise = lcg.noise()
        s = 0.0
        if t < FIX_QUIET * beat or t >= FIX_LOUD * beat:
            g = 1.0 if t < FIX_QUIET * beat else 3.0
            s += g * 0.5 * math.exp(-tb / 0.05) * math.sin(two_pi * 55.0 * tb)
            s += g * 0.08 * noise * math.exp(-th / 0.015)
            s += g * 0.2 * math.sin(two_pi * 55.0 * t) * (1.0 - math.exp(-tb / 0.1))
        else:
            s += 0.1 * (math.sin(two_pi * 220.0 * t) + math.sin(two_pi * 277.2 * t) + math.sin(two_pi * 329.6 * t))
        x[i] = s
    return x


def write_model(f: tr.Flat, point: dict[str, float], path: str) -> None:
    guard = "AUBIO_SECTIONS_PROVISIONAL_MODEL_H"
    s = ch.begin(GENERATOR, "The provisional drop start of aubio.sections.", PROVENANCE, guard)
    s += [ch.define("SECTIONS_PROV_NFEAT", len(pv.NAMES)), ch.define("SECTIONS_PROV_THRESHOLD", float(point["theta"])),
          "/* beats without a drop start after which it is withdrawn */",
          ch.define("SECTIONS_PROV_WITHDRAW", int(point["withdraw"])), "", ch.names_comment(pv.NAMES), ""]
    s += tr.arrays("sections_prov", f)
    s.append(ch.tables_comment())
    s.append(tr.trees_table("sections_prov", "sections_prov", f, 1))
    s += ["", ch.end(guard)]
    with open(path, "w") as fo:
        fo.write("\n".join(s) + "\n")


def expected(m: em.Model, f: tr.Flat, point: dict[str, float], x: F32) -> tuple[I64, I64, F64, list[tuple[int, int]]]:
    """the hops of the beats, the hops with a probability, the probabilities,
    and (hop, state) of each provisional drop start and what became of it"""
    tb, F, _ = fe.beat_features(x)
    P = em.raw_probs(m.bst, m.grus, F)
    hops, X = pv.features(P, tb, F[:, -1], *fe.hop_levels(x))
    p = 1.0 / (1.0 + np.exp(-tr.raw_scores(f, X)[:, 0]))
    hb = np.round(tb * pv.SR / pv.HOP).astype(np.int64) - 1
    b = pv.beats(P)
    events: list[tuple[int, int]] = []
    k = int(point["withdraw"])
    for h in pv.starts(hops, p, hb, float(point["theta"])):
        events.append((int(h), 1))
        n = pv.confirmed_after(int(h), hb, b, k)
        after = hb[hb > h]
        if n is not None:
            events.append((int(after[n - 1]), 2))
        elif len(after) >= k:
            events.append((int(after[k - 1]), 3))
    return hb, hops, p, events


if __name__ == "__main__":
    import lightgbm as lgb
    with open(os.path.join(sys.argv[1], "provisional.json")) as fo:
        point: dict[str, float] = json.load(fo)
    f = tr.flatten(lgb.Booster(model_file=os.path.join(sys.argv[1], "provisional.txt")))
    write_model(f, point, os.path.join(ROOT, "src", "tempo", "sections_provisional_model.h"))
    x = fixture_signal()
    hb, hops, p, events = expected(em.load(sys.argv[2]), f, point, x)
    fx.write(os.path.join(ROOT, "tests", "src", "tempo", "sections-provisional-fixture.h"), GENERATOR,
             ["/* the provisional drop start on the synthetic signal of",
              "   test-sections-provisional.c, from the references in Python: the",
              "   probability on each hop that has one, and what is reported when */"],
             dict(PFIX_SR=fe.SR, PFIX_HOP=fe.HOP, PFIX_SECONDS=FIX_SECONDS, PFIX_BPM=FIX_BPM, PFIX_QUIET=FIX_QUIET,
                  PFIX_LOUD=FIX_LOUD, PFIX_NBEATS=len(hb), PFIX_NPROB=len(hops), PFIX_NEVENTS=len(events)),
             ["/* the hops of the beats analysed */", ch.carr("pfix_beat_hop", "unsigned short", hb.tolist(), ch.ints, 16),
              "/* the hops with a probability, and it */", ch.carr("pfix_hop", "unsigned short", hops.tolist(), ch.ints, 16), ch.carr("pfix_prob", "float", p, per_line=6),
              "/* the hop and the state of each event */",
              ch.carr("pfix_events", "unsigned short", [v for e in events for v in e], ch.ints, 16)])
    print(len(f.roots), "trees; fixture:", len(hops), "hops with a probability, highest %.3f," % p.max(initial=0.0), "events", events)
    if "--check" in sys.argv:
        t, s = aubio.tempo("specflux", fe.TEMPO_WIN, fe.HOP, fe.SR), aubio.sections(fe.WIN, fe.HOP, fe.SR)
        s.set_provisional(True)
        got: list[tuple[int, int]] = []
        c = np.zeros(len(x) // fe.HOP)
        for i in range(len(c)):
            h = x[i * fe.HOP:(i + 1) * fe.HOP]
            t(h)
            s(h, t)
            c[i] = s.get_provisional_probability()
            if s.get_provisional_drop_start():
                got.append((i, s.get_provisional_drop_start()))
        want = np.zeros(len(c))
        want[hops] = p
        print("max |C - Python| %.2e;" % np.abs(c - want).max(), "same events:", got == events)
