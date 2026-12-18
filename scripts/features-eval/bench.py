
"""CPU per hop of the new features (2026-12-18). One core; median of 5 runs over 60 s of music."""
import os, sys, time, json, numpy as np, aubio
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fp
x = fp.load(sys.argv[1])[: fp.SR * 60]
H = fp.HOP; n = len(x) // H
frames = [np.ascontiguousarray(x[i * H:(i + 1) * H]) for i in range(n)]
def per_hop(fn, reps=5):
    ts = []
    for _ in range(reps):
        t0 = time.perf_counter(); fn(); ts.append((time.perf_counter() - t0) / n)
    return round(float(np.median(ts)) * 1e6, 2)
out = {"aubio": aubio.__file__.split("/site-packages")[0][-40:]}
def tempo_run():
    t = aubio.tempo("default", 4096, H, fp.SR)
    for f in frames: t(f)
out["tempo(4096) per hop us"] = per_hop(tempo_run)
if hasattr(aubio, "drums"):
    pv1 = aubio.pvoc(1024, H); S1 = [pv1(f).norm.copy() for f in frames]
    pv4 = aubio.pvoc(4096, H); S4 = [pv4(f).norm.copy() for f in frames]
    c1 = aubio.cvec(1024); c4 = aubio.cvec(4096)
    def pv1_run():
        p = aubio.pvoc(1024, H)
        for f in frames: p(f)
    def pv4_run():
        p = aubio.pvoc(4096, H)
        for f in frames: p(f)
    def drums_run():
        d = aubio.drums(1024, H, fp.SR)
        for s in S1: c1.norm = s; d(c1)
    def chroma_run():
        c = aubio.chroma(4096, fp.SR)
        for s in S4: c4.norm = s; c(c4)
    def flat_run():
        sd = aubio.specdesc("flatness", 1024)
        for s in S1: c1.norm = s; sd(c1)
    def setnorm_run():
        for s in S1: c1.norm = s
    base = per_hop(setnorm_run)
    out["(python: setting cvec.norm, subtracted below) us"] = base
    out["pvoc(1024) per hop us"] = per_hop(pv1_run)
    out["pvoc(4096) per hop us"] = per_hop(pv4_run)
    out["drums per hop us (excl. pvoc)"] = round(per_hop(drums_run) - base, 2)
    out["chroma per hop us (excl. pvoc)"] = round(per_hop(chroma_run) - per_hop(lambda: [setattr(c4, 'norm', s) for s in S4]), 2)
    out["specdesc flatness(1024) per hop us"] = round(per_hop(flat_run) - base, 2)
print(json.dumps(out, indent=1))
