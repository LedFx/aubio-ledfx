"""Network inputs and labels per hop for one set, split and setting.

usage: extract.py SET SPLIT SETTING

Writes $NOTEFINDER_DATA/feat/SET-SPLIT-SETTING.npz (Y, packed pitch classes; ex, excluded hops; offsets of the
tracks) and SET-SPLIT-SETTING-{bands,lin}.npy (float16): the note finder's 168 bands and level (from aubio),
and the linear bins of inputs.py.
"""
import os
import sys

import numpy as np
import numpy.typing as npt

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from data import FEAT  # noqa: E402
from harness import SETTINGS, labels, load_split, nf_features, spectra, track_audio  # noqa: E402
from inputs import lin_inputs  # noqa: E402

ds, split, setting = sys.argv[1:4]
sr, hop, win = SETTINGS[setting]
tracks, _ = load_split(ds, split)
parts: dict[str, list[npt.NDArray[np.float16]]] = {'bands': [], 'lin': []}
Ys: list[npt.NDArray[np.uint8]] = []
Es: list[npt.NDArray[np.bool_]] = []
offs = [0]
for tr in tracks:
    x, n = track_audio(tr, setting)
    y, ex = labels(tr, n, setting)
    S = spectra(x, n, setting)
    parts['bands'].append(nf_features(S, setting).astype(np.float16))
    parts['lin'].append(lin_inputs(S, sr, win).astype(np.float16))
    Ys.append(np.packbits(y, axis=1))
    Es.append(ex)
    offs.append(offs[-1] + n)
os.makedirs(FEAT, exist_ok=True)
base = f'{FEAT}/{ds}-{split}-{setting}'
for name, p in parts.items():
    with open(f'{base}-{name}.npy.tmp', 'wb') as f:
        np.save(f, np.concatenate(p))
    os.replace(f'{base}-{name}.npy.tmp', f'{base}-{name}.npy')
with open(f'{base}.npz.tmp', 'wb') as f:
    np.savez(f, Y=np.concatenate(Ys), ex=np.concatenate(Es), offsets=np.array(offs),
             names=np.array([str(t['name']) for t in tracks]))
os.replace(f'{base}.npz.tmp', f'{base}.npz')
print(ds, split, setting, offs[-1], 'hops', flush=True)
