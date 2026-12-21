"""Paired track bootstrap of F1 differences on test (same resampled tracks for both methods)."""
import json, sys, numpy as np
import os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from data import RAW as DATA_RAW, FEAT as DATA_FEAT, WORK as DATA_WORK  # noqa: E402,F401
from harness import F64, summarise, counts, SETTINGS
from summarise import load, ema
B = os.path.join(DATA_WORK, 'scores')
def C(m: str, ds: str, s: str) -> F64:
    with open(f'{B}/final-{m}.json') as fh:
        r = json.load(fh)[f'{m}-{s}']
    mm = 'chroma' if m == 'chroma_ema' else m
    sc, ys, ex = load(mm, ds, 'test', s); sr, hop, _ = SETTINGS[s]
    return np.array([counts(ema(v, r['alpha']), y, e, r['thr'], r['lag'], hop / sr) for v, y, e in zip(sc, ys, ex)])
rng = np.random.default_rng(0)
for s in ['30k', '44k', '30kpe']:
    for a, b in [('nfnn', 'nfdsp'), ('nfnn', 'chroma_ema'), ('nfdsp', 'chroma_ema'), ('nfnn', 'nnraw')]:
        out = []
        for ds in ['maestro', 'musicnet', 'guitarset', 'rwcpop', 'babyslakh']:
            ca, cb = C(a, ds, s), C(b, ds, s)
            d = summarise(ca)['F1'] - summarise(cb)['F1']
            bs: list[float] = []
            for _ in range(2000):
                i = rng.integers(0, len(ca), len(ca)); bs.append(summarise(ca[i])['F1'] - summarise(cb[i])['F1'])
            lo, hi = np.percentile(bs, [2.5, 97.5])
            out.append(f'{ds} {d:+.3f} [{lo:+.3f},{hi:+.3f}]')
        print(s, f'{a}-{b}:', '; '.join(out), flush=True)
