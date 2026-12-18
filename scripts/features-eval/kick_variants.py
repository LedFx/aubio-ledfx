
"""Kick vs bassline: variants of the kick onset function on Raveform (4x4 genres) and E-GMD (2026-12-18)."""
import os, numpy as np, collections
from multiprocessing import Pool
import fp, drums_proto as d
from kick_proxy import FOUR

def norm(o, mean_s=0.4):
    N = max(1, int(mean_s * fp.SR / fp.HOP)); c = np.concatenate([[0], np.cumsum(o)]); i = np.arange(len(o)); lo = np.maximum(0, i - N)
    return o / ((c[i] - c[lo]) / np.maximum(1, i - lo) + 1e-4)

def variants(S):
    k = d.band_odf(S, 30, 120, 1)
    return {
        "K1 flux30-120": (k, 2.2, 0.05),
        "K2 lag2": (d.band_odf(S, 30, 120, 1, maxw=3, lag=2), 2.2, 0.05),
        "K3 x click1-5k": (np.sqrt(norm(k) * norm(d.band_odf(S, 1000, 5000, 1))), 2.0, 0.0),
        "K4 x punch120-300": (np.sqrt(norm(k) * norm(d.band_odf(S, 120, 300, 1))), 2.0, 0.0),
        "K5 lam1000": (d.band_odf(S, 30, 120, 1000), 2.2, 0.05),
        "K6 x click lag2": (np.sqrt(norm(d.band_odf(S, 30, 120, 1, lag=2)) * norm(d.band_odf(S, 1000, 5000, 1, lag=2))), 2.0, 0.0),
    }

def one(tr):
    S = fp.spectra(fp.load(tr["dir"] + "30k.flac"))
    b = tr["beats"]; out = {}
    for name, (o, a, dl) in variants(S).items():
        k = d.pick(o, a, dl, mode="rise")
        j = np.searchsorted(k, b - 0.03)
        hit = np.array([(j[i] < len(k)) and (k[j[i]] <= b[i] + 0.07) for i in range(len(b))])
        sec = np.array([fp.section_at(tr["sections"], t) for t in b])
        jb = np.searchsorted(b, k)
        off = sum(not any(abs(t - b[q]) < 0.1 for q in (jj - 1, jj) if 0 <= q < len(b)) for t, jj in zip(k, jb))
        out[name] = dict(drop=(hit[sec == "drop"].sum(), (sec == "drop").sum()), brk=(hit[sec == "breakdown"].sum(), (sec == "breakdown").sum()), off=(off, len(k)))
    return out

if __name__ == "__main__":
    trs = [t for t in fp.raveform_tracks() if t["genre"] in FOUR]
    with Pool(int(os.environ.get("FF_SLOTS", "4"))) as p:
        rs = p.map(one, trs)
    agg = collections.defaultdict(lambda: collections.defaultdict(lambda: [0, 0]))
    for r in rs:
        for v, m in r.items():
            for k, (a, n) in m.items(): agg[v][k][0] += a; agg[v][k][1] += n
    for v, m in agg.items():
        print(v, {k: round(a / max(1, n), 3) for k, (a, n) in m.items()})
    # E-GMD kick F, aligned per clip on the union as in drums_proto2
    from drums_proto2 import data as eg
    for name in agg:
        sc = []
        for x in eg:
            o, a, dl = variants(x["S"])[name]
            sc.append(d.score(x["r"]["kick"], d.pick(o, a, dl, mode="rise") - x["shift"])["F"])
        print("egmd", name, round(np.mean(sc), 3), np.round(sc, 2))
