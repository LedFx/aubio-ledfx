"""Network inputs and labels per hop, from the note finder's own bands (C), for one set/split/setting."""
import sys, os, numpy as np
import numpy.typing as npt
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from data import RAW as DATA_RAW, FEAT as DATA_FEAT, WORK as DATA_WORK  # noqa: E402,F401
from harness import *
FEAT = DATA_FEAT
ds, split, setting = sys.argv[1:4]
tracks, extra = load_split(ds, split)
Xs: list[npt.NDArray[np.float16]] = []
Ys: list[npt.NDArray[np.uint8]] = []
Es: list[Bools] = []
names: list[str] = []
offs = [0]
for tr in tracks:
    x, n = track_audio(tr, setting); y, ex = labels(tr, n, setting); S = spectra(x, n, setting)
    X = nf_features(S, setting)
    Xs.append(X.astype(np.float16)); Ys.append(np.packbits(y, axis=1)); Es.append(ex); offs.append(offs[-1] + n); names.append(tr['name'])
os.makedirs(FEAT, exist_ok=True)
tmp = f'{FEAT}/{ds}-{split}-{setting}.npz.tmp'
with open(tmp, 'wb') as f:
    np.savez(f, X=np.concatenate(Xs), Y=np.concatenate(Ys), ex=np.concatenate(Es), offsets=np.array(offs), names=np.array(names))
os.replace(tmp, f'{FEAT}/{ds}-{split}-{setting}.npz')
print(ds, split, setting, offs[-1], 'hops', flush=True)
