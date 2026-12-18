
"""Per-hop features for the section / downbeat prototypes (2026-12-18). Causal frames: frame i ends at (i+1)*HOP."""
import sys, os, json
import numpy as np, soundfile as sf
import fp, drums_proto as d

OUT = fp.FD + "/feat"
BANDS = [20, 60, 120, 250, 500, 1000, 2000, 4000, 8000, 15000]

def frames(x, win, hop):
    n = len(x) // hop
    pad = np.concatenate([np.zeros(win, np.float32), x])
    idx = (np.arange(n) + 1) * hop  # frame i ends at sample (i+1)*hop: pad offset win
    return pad, idx

def stft_mag(x, win, hop, chunk=2000):
    pad, ends = frames(x, win, hop)
    w = np.hanning(win).astype(np.float32)
    for s in range(0, len(ends), chunk):
        e = ends[s:s + chunk]
        F = np.stack([pad[k:k + win] for k in e]) * w
        yield np.abs(np.fft.rfft(F, axis=1)).astype(np.float32)

def chroma_matrix(win, sr=fp.SR, fmin=55.0, fmax=2000.0):
    f = np.arange(win // 2 + 1) * sr / win
    M = np.zeros((12, len(f)), np.float32)
    ok = (f >= fmin) & (f <= fmax)
    midi = 69 + 12 * np.log2(np.maximum(f, 1e-3) / 440.0)
    for k in range(12):
        dist = np.abs(((midi - (k + 9)) + 6) % 12 - 6)  # pitch class 0 = C (midi 60 % 12 == 0); k+9 shift keeps A at 9
        dist = np.abs(((midi - k) + 6) % 12 - 6)
        M[k] = np.where(ok, np.maximum(0, 1 - dist), 0)
    return M

def run(path, name):
    import aubio
    x = fp.load(path)
    n = len(x) // fp.HOP
    out = {}
    # short window: bands, drums, flatness, centroid
    f1 = np.arange(513) * fp.SR / 1024
    bidx = [(f1 >= lo) & (f1 < hi) for lo, hi in zip(BANDS[:-1], BANDS[1:])]
    bands, flat, cent, rms = [], [], [], []
    S1 = np.concatenate(list(stft_mag(x, 1024, fp.HOP)))
    P = S1 ** 2
    out["bands"] = np.stack([10 * np.log10(P[:, b].sum(1) + 1e-10) for b in bidx], 1).astype(np.float32)
    sel = (f1 > 100) & (f1 < 10000)
    lp = np.log(P[:, sel] + 1e-12)
    out["flat"] = (np.exp(lp.mean(1)) / (P[:, sel].mean(1) + 1e-12)).astype(np.float32)
    out["cent"] = ((P * f1).sum(1) / (P.sum(1) + 1e-12)).astype(np.float32)
    out["rms"] = (10 * np.log10(P.sum(1) + 1e-10)).astype(np.float32)
    # drums (aubio pvoc magnitudes differ from numpy by a scale; the band flux is log1p(lam*S) so keep aubio's)
    Sa = fp.spectra(x, 1024)
    out["odf_kick"] = d.band_odf(Sa, 30, 120, 1).astype(np.float32)
    out["odf_snare"] = np.sqrt(d.band_odf(Sa, 150, 400, 1) * d.band_odf(Sa, 2000, 6000, 1)).astype(np.float32)
    out["odf_hat"] = d.band_odf(Sa, 8000, 15000, 100).astype(np.float32)
    out["kick"] = d.pick(out["odf_kick"], 2.2, 0.05, mode="rise")
    out["hat"] = d.pick(out["odf_hat"], 1.2, 0.02, mode="rise")
    del Sa
    # chroma, long window
    M = chroma_matrix(4096)
    ch = [np.log1p(100 * S) @ M.T for S in stft_mag(x, 4096, fp.HOP)]
    out["chroma"] = np.concatenate(ch).astype(np.float32)
    # aubio tempo at LedFx's settings
    t = aubio.tempo("default", 4096, fp.HOP, fp.SR)
    beat = np.zeros(n, bool); bpm = np.zeros(n, np.float32); ph = np.zeros(n, np.float32)
    for i in range(n):
        beat[i] = bool(t(x[i * fp.HOP:(i + 1) * fp.HOP])[0])
        bpm[i] = t.get_bpm(); ph[i] = t.get_phase()
    out["beat"] = beat; out["bpm"] = bpm; out["phase"] = ph
    np.savez_compressed(f"{OUT}/{name}.npz", **out)
    return name, n

if __name__ == "__main__":
    from multiprocessing import Pool
    os.makedirs(OUT, exist_ok=True)
    jobs = [(t["dir"] + "30k.flac", "rf-" + t["id"]) for t in fp.raveform_tracks()]
    jobs += [(f"{fp.CORPUS}/clips/{c['id']}/30k.wav", c["id"]) for c in fp.egmd_clips()]
    jobs = [j for j in jobs if not os.path.exists(f"{OUT}/{j[1]}.npz")]
    if len(sys.argv) > 1: jobs = jobs[: int(sys.argv[1])]
    nproc = int(os.environ.get("FF_SLOTS", "4"))
    with Pool(nproc) as p:
        for r in p.starmap(run, jobs):
            print(r, flush=True)
