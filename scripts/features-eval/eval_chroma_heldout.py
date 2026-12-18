
"""Chroma on held-out RWC Popular excerpts (P013 on), not used to pick the range (2026-12-18)."""
import glob, json, re, sys, numpy as np, warnings
warnings.filterwarnings("ignore")
import aubio, librosa
import fp
from eval_chroma import label, score, D

FIRST = int(sys.argv[1]) if len(sys.argv) > 1 else 13
res = {"aubio 80-1000": [], "aubio 80-1000 log": [], "aubio 55-2000": [], "librosa_stft": [], "librosa_cqt": []}
keys = []
for wav in sorted(glob.glob(f"{D}/RWC_P*.wav")):
    if wav.endswith(".full.wav") or int(re.search(r"P(\d+)", wav).group(1)) < FIRST:
        continue
    key = wav[:-4]; meta = json.load(open(key + ".json"))
    ann = [(float(a), float(b), c) for a, b, c in (l.split(";") for l in open(key + ".chords.csv").read().split("\n")[1:] if l.strip())]
    x = fp.load(wav); n = len(x) // fp.HOP; times = (np.arange(n) + 1) * fp.HOP / fp.SR
    pv = aubio.pvoc(4096, fp.HOP)
    S = [pv(x[i * fp.HOP:(i + 1) * fp.HOP]).norm.copy() for i in range(n)]
    a = 0.97
    for name, rng, comp in (("aubio 80-1000", (80, 1000), False), ("aubio 80-1000 log", (80, 1000), True), ("aubio 55-2000", (55, 2000), False)):
        ch = aubio.chroma(4096, fp.SR); ch.set_range(*rng); cv = aubio.cvec(4096); C = []
        for s in S:
            cv.norm = s; C.append(ch(cv).copy())
        C = np.array(C)
        if comp: C = np.log1p(100 * C)
        res[name].append(score(times, label(C, times, a), ann, meta["start"], meta["length"]))
    Cs = librosa.feature.chroma_stft(y=x, sr=fp.SR, n_fft=4096, hop_length=fp.HOP, center=False).T
    ts = (np.arange(len(Cs)) * fp.HOP + 4096) / fp.SR
    res["librosa_stft"].append(score(ts, label(Cs, ts, a), ann, meta["start"], meta["length"]))
    Cq = librosa.feature.chroma_cqt(y=x, sr=fp.SR, hop_length=fp.HOP).T
    tq = (np.arange(len(Cq)) * fp.HOP) / fp.SR + fp.HOP / fp.SR
    res["librosa_cqt"].append(score(tq, label(Cq, tq, a), ann, meta["start"], meta["length"]))
    keys.append(key[-8:])
    print(key[-8:], {k: round(v[-1], 3) for k, v in res.items()}, flush=True)
R = {k: np.array(v) for k, v in res.items()}
print("excerpts:", len(keys), keys[0], "to", keys[-1])
print("majmin weighted accuracy, mean:", {k: round(float(v.mean()), 3) for k, v in R.items()})
d = R["aubio 80-1000"] - R["librosa_stft"]
print("aubio 80-1000 minus librosa_stft: mean %.3f, wins %d of %d" % (d.mean(), (d > 0).sum(), len(d)))
d = R["aubio 80-1000"] - R["aubio 55-2000"]
print("80-1000 minus 55-2000: mean %.3f, wins %d of %d" % (d.mean(), (d > 0).sum(), len(d)))
