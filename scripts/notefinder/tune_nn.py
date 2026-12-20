"""Tracker parameters for the nn front end on validation, from one checkpoint; workers take configs i % W == w."""
import sys, os, json, itertools, time, numpy as np, torch
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from data import RAW as DATA_RAW, FEAT as DATA_FEAT, WORK as DATA_WORK  # noqa: E402,F401
from harness import *
from model import Net
torch.set_num_threads(1)
ck_path, setting, w, W, out = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), sys.argv[5]
variant = sys.argv[6] if len(sys.argv) > 6 else ''  # '-pe': LedFx's pre-emphasis before the FFT
wide = os.environ.get('WIDE') == '1'
sr, hop, win = SETTINGS[setting]
ck = torch.load(ck_path, weights_only=False); c = ck['cfg']
net = Net(c['kind'], c['ctx'], c['hidden'], c['gru'], ck['state']['mu'].numpy(), ck['state']['sd'].numpy()); net.load_state_dict(ck['state']); net.eval()
D = os.path.join(DATA_WORK, 'tune')
mm = np.load(f'{D}/spec-{setting}{variant}.npy', mmap_mode='r'); L = np.load(f'{D}/lab-{setting}.npz')
NBINS = win // 2 + 1
data = []; o = 0
for k, (ds, n) in enumerate(zip(L['ds'], L['n'])):
    n = int(n); y = np.unpackbits(L[f'y{k}'], axis=1)[:, :12].astype(bool)
    data.append((str(ds), (o, n), y, L[f'e{k}'])); o += n
grid = dict(threshold=[0.2, 0.3, 0.4, 0.5], attack=[0.5, 0.75, 1.0], release=[0.3, 0.6, 1.0], jump=[0.75], silence=[-90])
if wide:
    grid = dict(threshold=[0.1, 0.15, 0.2, 0.3], attack=[0.3, 0.4, 0.5, 0.75], release=[0.1, 0.2, 0.3, 0.6], jump=[0.5, 0.75, 1.0], silence=[-90])
keys = list(grid); cfgs = [dict(zip(keys, v)) for v in itertools.product(*grid.values())]
mine = [cf for i, cf in enumerate(cfgs) if i % W == w]
THR = [0.02, 0.05, 0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7]; LAGS = list(range(0, 11))
C = {}
for ds, (a, n), y, ex in data:
    S = np.zeros((n, NBINS), np.float32); S[:, :mm.shape[1]] = mm[a:a+n]
    X = nf_features(S, setting)
    with torch.no_grad(): A = torch.sigmoid(net(torch.from_numpy(X)[None]))[0].numpy()
    for ci, cf in [(-1, None)] * (w == 0) + list(enumerate(mine)):
        sc = A if cf is None else run_notefinder(S, setting, cf, acts=A)
        for thr in THR:
            for lag in LAGS:
                C.setdefault((ci, thr, lag), {}).setdefault(ds, []).append(counts(sc, y, ex, thr, lag, hop / sr))
res = []
for (ci, thr, lag), d in C.items():
    r = {ds: summarise(np.array(v)) for ds, v in d.items()}
    res.append(dict(cfg='raw' if ci < 0 else mine[ci], thr=thr, lag=lag, per=r, F1=float(np.mean([r[ds]['F1'] for ds in REAL]))))
json.dump(res, open(out, 'w'))
print('done', w, flush=True)
