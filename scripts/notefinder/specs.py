"""Validation spectra (first NBIN bins, float32) of the real sets, in one file per setting that the tuning workers map, so they share it."""
import sys, os, json, numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from data import RAW as DATA_RAW, FEAT as DATA_FEAT, WORK as DATA_WORK  # noqa: E402,F401
from harness import *
setting = sys.argv[1]; NBIN = 640
PE = len(sys.argv) > 2 and sys.argv[2] == 'pe'  # LedFx's "generic" pre-emphasis biquad before the FFT
from scipy.signal import lfilter
D = os.path.join(DATA_WORK, 'tune')
idx = []; parts = []
for ds in REAL:
    tracks, _ = load_split(ds, 'validation')
    for tr in tracks:
        x, n = track_audio(tr, setting); y, ex = labels(tr, n, setting)
        if PE: x = lfilter([0.85870, -1.71740, 0.85870], [1, -1.71605, 0.71874], x).astype(x.dtype)
        S = spectra(x, n, setting)[:, :NBIN]
        parts.append(S); idx.append(dict(ds=ds, n=int(n), y=np.packbits(y, axis=1), ex=ex))
tot = sum(p.shape[0] for p in parts)
mm = np.lib.format.open_memmap(f'{D}/spec-{setting}{"-pe" if PE else ""}.npy', mode='w+', dtype=np.float32, shape=(tot, NBIN))
o = 0
for p in parts: mm[o:o+len(p)] = p; o += len(p)
mm.flush()
if not PE: np.savez(f'{D}/lab-{setting}.npz', ds=np.array([i['ds'] for i in idx]), n=np.array([i['n'] for i in idx]),
         **{f'y{k}': i['y'] for k, i in enumerate(idx)}, **{f'e{k}': i['ex'] for k, i in enumerate(idx)})
print(setting, tot, flush=True)
