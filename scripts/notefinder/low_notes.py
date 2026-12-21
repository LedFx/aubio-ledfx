"""Recall by register on test: pitch classes sounded only by notes below MIDI 48 (C3), and only by notes from 48 up."""
import json, sys, numpy as np
import os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from data import RAW as DATA_RAW, FEAT as DATA_FEAT, WORK as DATA_WORK  # noqa: E402,F401
from harness import SETTINGS
from data import load_split
from summarise import load, ema
B = os.path.join(DATA_WORK, 'scores')
s = '30k'; sr, hop, _ = SETTINGS[s]
for ds in ['maestro', 'musicnet', 'guitarset', 'babyslakh']:
    tracks, _ = load_split(ds, 'test')
    row = []
    for m in ['chroma_ema', 'nfdsp', 'nfnn']:
        r = json.load(open(f'{B}/final-{m}.json'))[f'{m}-{s}']
        sc, ys, ex = load('chroma' if m == 'chroma_ema' else m, ds, 'test', s)
        hit = {'low': [0, 0], 'high': [0, 0]}
        for tr, v, y, e in zip(tracks, sc, ys, ex):
            n = len(y); t = (np.arange(n) + 1) * hop / sr
            lo = np.zeros((n, 12), bool); hi = np.zeros((n, 12), bool)
            for a, b, mi in tr['notes']:
                if mi < 0: continue
                i0, i1 = np.searchsorted(t, a), np.searchsorted(t, b)
                (lo if mi < 48 else hi)[i0:i1, int(round(mi)) % 12] = True
            pred = ema(v, r['alpha']) >= r['thr']; L = r['lag']
            if L: pred, lo, hi, e = pred[L:], lo[:n - L], hi[:n - L], e[:n - L]
            k = ~e
            for name, mask in [('low', lo & ~hi), ('high', hi & ~lo)]:
                mk = mask[k]; hit[name][0] += int((pred[k] & mk).sum()); hit[name][1] += int(mk.sum())
        row.append(f"{m}: low {hit['low'][0] / max(hit['low'][1], 1):.3f} (n={hit['low'][1]}), high {hit['high'][0] / max(hit['high'][1], 1):.3f}")
    print(ds, ' | '.join(row), flush=True)
