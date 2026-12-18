
import glob, json, numpy as np, warnings
warnings.filterwarnings("ignore")
import aubio, fp
from eval_chroma import label, score, D
tracks = []
for wav in sorted(glob.glob(f"{D}/RWC_P*.wav")):
    key = wav[:-4]; meta = json.load(open(key + ".json"))
    ann = [(float(a), float(b), c) for a, b, c in (l.split(";") for l in open(key + ".chords.csv").read().split("\n")[1:] if l.strip())]
    x = fp.load(wav); n = len(x) // fp.HOP; times = (np.arange(n) + 1) * fp.HOP / fp.SR
    pv = aubio.pvoc(4096, fp.HOP); S = [pv(x[i * fp.HOP:(i + 1) * fp.HOP]).norm.copy() for i in range(n)]
    tracks.append((S, times, ann, meta))
for rng in ((55, 2000), (80, 1000), (100, 3000), (40, 5000)):
    for comp in ("none", "log"):
        for a in (0.97, 0.99):
            accs = []
            for S, times, ann, meta in tracks:
                ch = aubio.chroma(4096, fp.SR); ch.set_range(*rng)
                cv = aubio.cvec(4096)
                C = []
                for s in S:
                    cv.norm = s; C.append(ch(cv).copy())
                C = np.array(C)
                if comp == "log": C = np.log1p(100 * C)
                accs.append(score(times, label(C, times, a), ann, meta["start"], meta["length"]))
            print(rng, comp, a, round(float(np.mean(accs)), 3), flush=True)
