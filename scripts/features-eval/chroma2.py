
"""Power chroma, bass (40-250 Hz) and treble (250-2000 Hz), 4096 window (2026-12-18)."""
import os, numpy as np
from multiprocessing import Pool
import fp
from extract import stft_mag
OUT = fp.FD + "/feat"
def cmat(win, fmin, fmax, sr=fp.SR):
    f = np.arange(win // 2 + 1) * sr / win
    midi = 69 + 12 * np.log2(np.maximum(f, 1e-3) / 440.0)
    ok = (f >= fmin) & (f <= fmax)
    M = np.zeros((12, len(f)), np.float32)
    for k in range(12):
        dist = np.abs(((midi - k) + 6) % 12 - 6)
        M[k] = np.where(ok, np.maximum(0, 1 - dist), 0)
    return M
MB, MT = cmat(4096, 40, 250), cmat(4096, 250, 2000)
def run(path, name):
    x = fp.load(path); cb, ct = [], []
    for S in stft_mag(x, 4096, fp.HOP):
        P = S.astype(np.float64) ** 2
        cb.append(P @ MB.T); ct.append(P @ MT.T)
    np.savez_compressed(f"{OUT}/{name}.chroma.npz", bass=np.concatenate(cb).astype(np.float32), treble=np.concatenate(ct).astype(np.float32))
    return name
if __name__ == "__main__":
    jobs = [(t["dir"] + "30k.flac", "rf-" + t["id"]) for t in fp.raveform_tracks()]
    jobs = [j for j in jobs if not os.path.exists(f"{OUT}/{j[1]}.chroma.npz")]
    with Pool(int(os.environ.get("FF_SLOTS", "4"))) as p:
        p.starmap(run, jobs)
    print("done", len(jobs))
