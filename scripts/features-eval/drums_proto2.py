
"""Snare variants and per-clip alignment on E-GMD (2026-12-18)."""
import itertools
import numpy as np
import fp, drums_proto as d

def norm_odf(odf, mean_s=0.4):
    N = max(1, int(mean_s * fp.SR / fp.HOP))
    c = np.concatenate([[0], np.cumsum(odf)])
    i = np.arange(len(odf))
    lo = np.maximum(0, i - N)
    m = (c[i] - c[lo]) / np.maximum(1, i - lo)
    return odf / (m + 1e-3)

def align(ref_all, est_union):
    best = max(np.arange(-0.1, 0.1001, 0.005), key=lambda o: d.score(ref_all, est_union - o)["F"])
    return best

clips = fp.egmd_clips()
data = []
for c in clips:
    S = fp.spectra(fp.load(f"{fp.CORPUS}/clips/{c['id']}/30k.wav"))
    r = fp.egmd_refs(c)
    k = d.pick(d.band_odf(S, 30, 120, 1), 2.2, 0.05, mode="rise")
    h = d.pick(d.band_odf(S, 8000, 15000, 100), 1.2, 0.02, mode="rise")
    s0 = d.pick(d.band_odf(S, 200, 400, 1), 1.2, 0.0, mode="rise")
    u = np.sort(np.concatenate([k, h, s0]))
    off = align(r["all"], u)
    # shift so the aligned clips keep the detector's own latency: offset relative to the median of all clips later
    data.append(dict(id=c["id"], S=S, r=r, off=off))
offs = np.array([x["off"] for x in data]); med = np.median(offs)
print("alignment offsets ms", [round(o * 1000) for o in offs], "median", round(med * 1000))
for x in data:
    x["shift"] = x["off"] - med  # remove only the clip's deviation from the typical detector latency

def ev(cls_ref, fn):
    sc = [d.score(x["r"][cls_ref], fn(x["S"]) - x["shift"]) for x in data]
    return round(np.nanmean([s["F"] for s in sc]), 3), round(np.nanmedian([s["lag"] for s in sc]), 1), [round(s["F"], 2) for s in sc]

print("kick", ev("kick", lambda S: d.pick(d.band_odf(S, 30, 120, 1), 2.2, 0.05, mode="rise")))
print("hat(cym)", ev("cym", lambda S: d.pick(d.band_odf(S, 8000, 15000, 100), 1.2, 0.02, mode="rise")))
print("hat(hat only)", ev("hat", lambda S: d.pick(d.band_odf(S, 8000, 15000, 100), 1.2, 0.02, mode="rise")))
print("snare A", ev("snare", lambda S: d.pick(d.band_odf(S, 200, 400, 1), 1.2, 0.0, mode="rise")))
res = []
for (blo, bhi), (nlo, nhi), lam, sup, alpha in itertools.product([(150, 400), (200, 500)], [(1000, 5000), (2000, 6000)], [1, 10], [0, 1.0, 2.0], [1.5, 2.5, 3.5]):
    def fn(S):
        b = norm_odf(d.band_odf(S, blo, bhi, lam)); n = norm_odf(d.band_odf(S, nlo, nhi, lam)); k = norm_odf(d.band_odf(S, 30, 120, 1))
        o = np.sqrt(b * n)
        if sup: o = np.where(k > sup * o, 0, o)
        return d.pick(o, alpha, 0.0, mean_s=0.4, mode="rise", min_ioi=0.08)
    res.append(((blo, bhi, nlo, nhi, lam, sup, alpha), ev("snare", fn)))
for r in sorted(res, key=lambda r: -r[1][0])[:8]: print("snare", r)
