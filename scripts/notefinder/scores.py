"""Per-hop pitch-class scores of the baselines and note finders for one set/split/setting, saved per method."""
import sys, os, json, numpy as np
import numpy.typing as npt
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from data import RAW as DATA_RAW, FEAT as DATA_FEAT, WORK as DATA_WORK  # noqa: E402,F401
from data import save_npz  # noqa: E402
from harness import *
OUT = os.path.join(DATA_WORK, 'scores')
ds, split, setting = sys.argv[1:4]; methods = sys.argv[4].split(',')
nf_cfg = json.loads(os.environ.get('NF_CFG', '{}'))
sr, hop, win = SETTINGS[setting]
tracks, _ = load_split(ds, split)
res: dict[str, list[npt.NDArray[np.float16]]] = {m: [] for m in methods}
Y: list[npt.NDArray[np.uint8]] = []; EX: list[Bools] = []; names: list[str] = []
import torch
from model import Net
net: Net | None = None
if any(m.startswith('nnraw') or m.startswith('nfnn') for m in methods):
    ck = torch.load(os.environ['NN_CK'], weights_only=False); c = ck['cfg']
    net = Net(c['kind'], c['ctx'], c['hidden'], c['gru'], ck['state']['mu'].numpy(), ck['state']['sd'].numpy()); net.load_state_dict(ck['state']); net.eval()
nn_cfg = json.loads(os.environ.get('NN_TRACK', '{}'))
for tr in tracks:
    x, n = track_audio(tr, setting); y, ex = labels(tr, n, setting); S = spectra(x, n, setting)
    Y.append(np.packbits(y, axis=1)); EX.append(ex); names.append(tr['name'])
    A = None
    for m in methods:
        if m == 'chroma': v = run_chroma(S, setting)
        elif m == 'yinfft': v = run_pitch(x, n, setting, 'yinfft')
        elif m == 'pyinfft': v = run_pitch(x, n, setting, 'pyinfft')
        elif m == 'notes': v = run_notes(x, n, setting)
        elif m == 'nfdsp0': v = run_notefinder(S, setting, {})
        elif m == 'nfdsp': v = run_notefinder(S, setting, nf_cfg)
        elif m in ('nnraw', 'nfnn'):
            if A is None and net is not None:
                X = nf_features(S, setting)
                with torch.no_grad(): A = torch.sigmoid(net(torch.from_numpy(X)[None]))[0].numpy()
            if A is None: raise SystemExit('set NN_CK')
            v = A if m == 'nnraw' else run_notefinder(S, setting, nn_cfg, acts=A)
        else: raise SystemExit('unknown method ' + m)
        res[m].append(np.asarray(v, np.float16))
tag = os.environ.get('TAG', '')
for m, L in res.items():
    os.makedirs(f'{OUT}/{m}{tag}', exist_ok=True)
    np.savez(f'{OUT}/{m}{tag}/{ds}-{split}-{setting}.npz', *L)
os.makedirs(f'{OUT}/labels', exist_ok=True)
arrays: dict[str, npt.ArrayLike] = {'names': np.array(names)}
arrays.update({f'y{i}': a for i, a in enumerate(Y)}); arrays.update({f'e{i}': a for i, a in enumerate(EX)})
save_npz(f'{OUT}/labels/{ds}-{split}-{setting}.npz', arrays)
print(ds, split, setting, methods, 'done', flush=True)
