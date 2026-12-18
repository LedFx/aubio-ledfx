
import numpy as np, json, warnings
warnings.filterwarnings("ignore")
import sections_proto as sp
data = sp.load_all()
names = sp.FEATURE_NAMES
ik, isk, ilow, iloud = names.index("kick4"), names.index("since_kick"), names.index("low_rel"), names.index("loud_rel")
def evalev(fn):
    tp = fpos = nref = 0; lat = []
    for x in data:
        F = x["F"]; since = np.expm1(F[:, isk]).round()
        ev = [x["tb"][i] for i in range(1, len(F)) if fn(F, since, i)]
        ref = sp.ref_drop_starts(x["sections"]); nref += len(ref); used = set()
        # merge events closer than 8 s
        evm = []
        for e in ev:
            if not evm or e - evm[-1] > 8: evm.append(e)
        for e in evm:
            m = [k for k, r in enumerate(ref) if r - 1 <= e <= r + 8 and k not in used]
            if m: used.add(m[0]); tp += 1; lat.append(e - ref[m[0]])
            else: fpos += 1
    P = tp / max(1, tp + fpos); R = tp / max(1, nref)
    return round(P, 3), round(R, 3), round(2 * P * R / max(1e-9, P + R), 3), round(float(np.median(lat)), 2) if lat else None, tp + fpos
res = []
for N in (2, 4, 8, 16):
    for T in (-12, -6, -3, -1.5):
        for L in (-99, -6, -3):
            r = evalev(lambda F, s, i: s[i] == 0 and s[i - 1] >= N and F[i, ilow] > T and F[i, iloud] > L)
            res.append(((N, T, L), r))
for r in sorted(res, key=lambda r: -r[1][2])[:10]: print(r)
nd = sum(len(sp.ref_drop_starts(x["sections"])) for x in data); print("ref drop starts", nd, "tracks", len(data))
