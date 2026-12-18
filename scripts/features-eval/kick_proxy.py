
"""Kick detector on Raveform: share of reference beats with a kick hit, by section, 4x4 genres (2026-12-18)."""
import numpy as np, collections, sys
import fp, drums_proto as d
FEAT = fp.FD + "/feat"
FOUR = {"Techno", "Tech House", "House", "Deep House", "Progressive House", "Trance", "Mainstage", "Melodic House & Techno"}
def run(params):
    lo, hi, alpha, delta, lam = params
    acc = collections.defaultdict(lambda: [0, 0]); extra = collections.defaultdict(lambda: [0, 0])
    for tr in fp.raveform_tracks():
        if tr["genre"] not in FOUR: continue
        z = np.load(f"{FEAT}/rf-{tr['id']}.npz")
        if (lo, hi) == (30, 120) and (alpha, delta, lam) == (2.2, 0.05, 1):
            k = z["kick"]
        else:
            k = d.pick(z["odf_kick"], alpha, delta, mode="rise")
        b = tr["beats"]
        j = np.searchsorted(k, b - 0.03)
        hit = np.array([(j[i] < len(k)) and (k[j[i]] <= b[i] + 0.07) for i in range(len(b))])
        for i, t in enumerate(b):
            s = fp.section_at(tr["sections"], t); acc[s][0] += hit[i]; acc[s][1] += 1
        # kicks not near any beat (off-beat false alarms), per section
        jb = np.searchsorted(b, k)
        for t, jj in zip(k, jb):
            near = any(abs(t - b[q]) < 0.1 for q in (jj - 1, jj) if 0 <= q < len(b))
            s = fp.section_at(tr["sections"], t); extra[s][0] += (not near); extra[s][1] += 1
    return {s: (round(a / max(1, n), 2), n) for s, (a, n) in acc.items()}, {s: round(a / max(1, n), 2) for s, (a, n) in extra.items()}
for p in [(30, 120, 2.2, 0.05, 1), (30, 120, 1.4, 0.0, 1), (30, 120, 1.2, 0.0, 1)]:
    print(p, run(p))
