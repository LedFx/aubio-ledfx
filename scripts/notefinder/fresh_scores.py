"""Two networks on the fresh test set (prep_fresh.py): F1 of the tracked and of the raw output, with a paired
bootstrap over recordings (2000 resamples). Meant to be read once, after every choice is made on validation.

usage: fresh_scores.py CHOICE.json   (CHOICE: {"old": {"ckpt": path, "tracked": {"30k": [threshold, lag], ...},
"raw": {...}}, "new": {...}}, the operating points chosen on validation)
"""
import json
import os
import sys
from typing import TypedDict

import numpy as np
import torch

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from harness import (F64, SETTINGS, counts, labels, load_split, net_inputs, run_notefinder,  # noqa: E402
                     spectra, summarise, track_audio)
from model import load  # noqa: E402

SETS = ('maestro30', 'urmp', 'trios', 'bach10')


class Choice(TypedDict):
    ckpt: str
    tracked: dict[str, tuple[float, int]]
    raw: dict[str, tuple[float, int]]


def f1(c: F64) -> float:
    return float(summarise(c)['F1'])


torch.set_num_threads(1)
with open(sys.argv[1]) as fh:
    choice: dict[str, Choice] = json.load(fh)
nets = {who: load(choice[who]['ckpt']) for who in ('old', 'new')}
rng = np.random.default_rng(0)
for setting, (sr, hop, _) in SETTINGS.items():
    got: dict[tuple[str, str, str], list[F64]] = {}
    for ds in SETS:
        for tr in load_split(ds, 'test')[0]:
            x, n = track_audio(tr, setting)
            S = spectra(x, n, setting)
            y, ex = labels(tr, n, setting)
            for who, (net, cfg) in nets.items():
                with torch.no_grad():
                    X = torch.from_numpy(net_inputs(S, setting, cfg['input']))
                    act = torch.sigmoid(net(X[None]))[0].numpy()
                c = choice[who]
                for kind, v, (thr, lag) in (('raw', act, c['raw'][setting]),
                                            ('tracked', run_notefinder(S, setting, {}, acts=act),
                                             c['tracked'][setting])):
                    got.setdefault((kind, who, ds), []).append(np.asarray(counts(v, y, ex, thr, lag, hop / sr)))
    for kind in ('tracked', 'raw'):
        old = {ds: np.array(got[kind, 'old', ds]) for ds in SETS}
        new = {ds: np.array(got[kind, 'new', ds]) for ds in SETS}
        boot = np.empty((2000, len(SETS)))
        for row in boot:
            for j, ds in enumerate(SETS):
                i = rng.integers(0, len(new[ds]), len(new[ds]))
                row[j] = f1(new[ds][i]) - f1(old[ds][i])
        rows = [(ds, f1(old[ds]), f1(new[ds]), boot[:, j]) for j, ds in enumerate(SETS)]
        rows.append(('mean', float(np.mean([r[1] for r in rows])), float(np.mean([r[2] for r in rows])), boot.mean(1)))
        for ds, a, b, d in rows:
            lo, hi = np.percentile(d, [2.5, 97.5])
            print(f'{kind} {setting} {ds}: {a:.4f} -> {b:.4f}, {b - a:+.4f} [{lo:+.4f}, {hi:+.4f}]', flush=True)
