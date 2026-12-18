
"""Kick / snare / hat onsets by band, causal: prototype and E-GMD grid (2026-12-18)."""
import sys, itertools, json
import numpy as np, mir_eval
from scipy.ndimage import maximum_filter1d
import fp

WIN = 1024

def band_odf(S, lo, hi, lam=10.0, maxw=3, lag=1, win=WIN):
    f = np.arange(S.shape[1]) * fp.SR / win
    idx = (f >= lo) & (f < hi)
    L = np.log1p(lam * S[:, idx])
    P = maximum_filter1d(L, maxw, axis=1) if maxw > 1 else L
    d = np.zeros(len(S))
    d[lag:] = np.maximum(L[lag:] - P[:-lag], 0).sum(1) / idx.sum()
    return d

def pick(odf, alpha=1.5, delta=0.02, mean_s=0.4, min_ioi=0.06, mode="peak"):
    """causal: threshold = delta + alpha * mean of the last mean_s seconds (before this frame)"""
    n = len(odf); N = max(1, int(mean_s * fp.SR / fp.HOP))
    c = np.concatenate([[0], np.cumsum(odf)])
    hits = []; last = -1e9
    t = fp.frame_times(n)
    for i in range(2, n):
        lo = max(0, i - 1 - N)
        m = (c[i - 1] - c[lo]) / max(1, i - 1 - lo)
        thr = delta + alpha * m
        if mode == "peak":
            # the peak at i-1 is known at frame i
            if odf[i - 1] > thr and odf[i - 1] >= odf[i] and odf[i - 1] > odf[i - 2] and t[i] - last > min_ioi:
                hits.append(t[i]); last = t[i]
        else:  # rising edge: fire on the frame that crosses the threshold
            if odf[i] > thr and odf[i - 1] <= thr and t[i] - last > min_ioi:
                hits.append(t[i]); last = t[i]
    return np.array(hits)

def score(ref, est, win=0.05):
    if len(ref) == 0:
        return dict(F=np.nan, P=np.nan, R=np.nan, lag=np.nan)
    F, P, R = mir_eval.onset.f_measure(ref, est, window=win)
    m = mir_eval.util.match_events(ref, est, win)
    lag = float(np.median([est[j] - ref[i] for i, j in m])) * 1000 if m else np.nan
    return dict(F=F, P=P, R=R, lag=lag)

BANDS = {
    "kick": [(30, 120), (40, 150), (20, 200)],
    "snare": [(200, 400), (1000, 5000), (200, 6000), (2000, 8000)],
    "hat": [(6000, 15000), (8000, 15000), (5000, 15000)],
}

if __name__ == "__main__":
    clips = fp.egmd_clips()
    data = []
    for c in clips:
        x = fp.load(f"{fp.CORPUS}/clips/{c['id']}/30k.wav")
        data.append((c["id"], fp.spectra(x, WIN), fp.egmd_refs(c)))
    res = []
    for cls, bands in BANDS.items():
        refkey = {"kick": "kick", "snare": "snare", "hat": "cym"}[cls]
        for (lo, hi), lam, alpha, delta, mode in itertools.product(bands, [1, 10, 100], [1.2, 1.6, 2.2], [0.0, 0.02, 0.05], ["peak", "rise"]):
            sc = []
            for cid, S, ref in data:
                odf = band_odf(S, lo, hi, lam)
                est = pick(odf, alpha, delta, mode=mode, min_ioi=0.05 if cls == "hat" else 0.08)
                sc.append(score(ref[refkey], est))
            F = np.nanmean([s["F"] for s in sc]); lag = np.nanmedian([s["lag"] for s in sc])
            res.append((cls, lo, hi, lam, alpha, delta, mode, round(F, 3), round(lag, 1), [round(s["F"], 2) for s in sc]))
    for cls in BANDS:
        best = sorted([r for r in res if r[0] == cls], key=lambda r: -r[7])[:6]
        for b in best: print(b)
