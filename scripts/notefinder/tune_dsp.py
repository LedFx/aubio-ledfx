"""Random search of the dsp note finder on the real validation sets; each worker takes configs i % W == w."""
import sys, json, itertools, random, time, numpy as np
import os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from data import RAW as DATA_RAW, FEAT as DATA_FEAT, WORK as DATA_WORK  # noqa: E402,F401
from harness import *
setting, w, W, ncfg, out = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4]), sys.argv[5]
extra_cfgs = json.loads(sys.argv[6]) if len(sys.argv) > 6 else None
sr, hop, win = SETTINGS[setting]
space = dict(range=[(55,1760),(80,1000),(65,2093),(40,2500),(100,3000),(55,3520)], exponent=[0.5,1,2], smoothing=[0,0.3,0.5,0.7,0.85],
             blur=[0,0.15,0.3,0.5], contrast=[2,3,5,8], threshold=[0.05,0.1,0.2,0.3,0.5], attack=[0.3,0.5,0.7,1.0],
             release=[0.05,0.1,0.2,0.4], jump=[0.5,0.75,1.0], silence=[-60,-70,-80])
rng = random.Random(1)
cfgs = [{}] + [{k: rng.choice(v) for k, v in space.items()} for _ in range(ncfg - 1)] if extra_cfgs is None else extra_cfgs
mine = [c for i, c in enumerate(cfgs) if i % W == w]
THR = [0.02,0.05,0.1,0.15,0.2,0.3,0.4,0.5,0.6,0.7,0.8]; LAGS = list(range(0, 7))
D = os.path.join(DATA_WORK, 'tune')
mm = np.load(f'{D}/spec-{setting}.npy', mmap_mode='r'); L = np.load(f'{D}/lab-{setting}.npz')
data = []; o = 0
for k, (ds, n) in enumerate(zip(L['ds'], L['n'])):
    y = np.unpackbits(L[f'y{k}'], axis=1)[:, :12].astype(bool)
    data.append((str(ds), (o, int(n)), y, L[f'e{k}'])); o += int(n)
NBINS = win // 2 + 1
def full_spec(span: tuple[int, int]) -> F32:
    a, n = span
    S = np.zeros((n, NBINS), np.float32); S[:, :mm.shape[1]] = mm[a:a+n]
    return S
res = []
for c in mine:
    t0 = time.time()
    C = {}
    for ds, span, y, ex in data:
        sc = run_notefinder(full_spec(span), setting, c)
        for thr in THR:
            for lag in LAGS:
                C.setdefault((thr, lag), {}).setdefault(ds, []).append(counts(sc, y, ex, thr, lag, hop/sr))
    for (thr, lag), d in C.items():
        r = {ds: summarise(np.array(v)) for ds, v in d.items()}
        res.append(dict(cfg=c, thr=thr, lag=lag, per=r, F1=float(np.mean([r[ds]['F1'] for ds in REAL]))))
    print(w, 'cfg done', time.time() - t0, flush=True)
json.dump(res, open(out, 'w'))
