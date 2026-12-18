
"""Evaluate the C objects of feat/realtime-features on real data (2026-12-18)."""
import os, sys, json, numpy as np, collections, warnings
warnings.filterwarnings("ignore")
import mir_eval, aubio
import fp, drums_proto as d
from kick_proxy import FOUR

def run_track(path, tempo=True):
    x = fp.load(path); n = len(x) // fp.HOP
    pv = aubio.pvoc(1024, fp.HOP); dr = aubio.drums(1024, fp.HOP, fp.SR)
    t = aubio.tempo("default", 4096, fp.HOP, fp.SR) if tempo else None
    hits = [[], [], []]; beats = []; barb = []
    for i in range(n):
        frame = x[i * fp.HOP:(i + 1) * fp.HOP]
        o = dr(pv(frame))
        ti = (i + 1) * fp.HOP / fp.SR
        for c in range(3):
            if o[c] > 0: hits[c].append(ti)
        if t is not None and t(frame)[0]:
            beats.append(t.get_last_s()); barb.append(t.get_bar_beat())
    return [np.array(h) for h in hits], np.array(beats), np.array(barb)

def rave(tr):
    hits, beats, barb = run_track(tr["dir"] + "30k.flac")
    k = hits[0]; b = tr["beats"]
    j = np.searchsorted(k, b - 0.03)
    hit = np.array([(j[i] < len(k)) and (k[j[i]] <= b[i] + 0.07) for i in range(len(b))])
    sec = np.array([fp.section_at(tr["sections"], q) for q in b])
    jb = np.searchsorted(b, k)
    off = sum(not any(abs(q - b[r]) < 0.1 for r in (jj - 1, jj) if 0 <= r < len(b)) for q, jj in zip(k, jb))
    est = beats[barb == 0]; ref = tr["downbeats"]
    dbF = mir_eval.onset.f_measure(ref[ref > 10], est[est > 10], window=0.07)[0] if len(est) else 0.
    bF = mir_eval.beat.f_measure(mir_eval.beat.trim_beats(b), mir_eval.beat.trim_beats(beats))
    return dict(id=tr["id"], genre=tr["genre"], four=tr["genre"] in FOUR, drop=(int(hit[sec == "drop"].sum()), int((sec == "drop").sum())),
                brk=(int(hit[sec == "breakdown"].sum()), int((sec == "breakdown").sum())), off=(int(off), len(k)), dbF=dbF, beatF=bF,
                nk=len(hits[0]), ns=len(hits[1]), nh=len(hits[2]))

if __name__ == "__main__":
    from multiprocessing import Pool
    out = {}
    # E-GMD
    from drums_proto2 import data as eg  # per-clip alignment as in the prototype
    rows = []
    for x in eg:
        c = [c for c in fp.egmd_clips() if c["id"] == x["id"]][0]
        hits, _, _ = run_track(f"{fp.CORPUS}/clips/{c['id']}/30k.wav", tempo=False)
        r = {}
        for ci, key in enumerate(("kick", "snare", "cym")):
            s = d.score(x["r"][key], hits[ci] - x["shift"]); r[key] = (round(s["F"], 3), round(s["P"], 2), round(s["R"], 2), round(s["lag"], 1))
        rows.append((x["id"], r))
    for key in ("kick", "snare", "cym"):
        print("egmd C", key, "meanF", round(np.mean([r[key][0] for _, r in rows]), 3), "lag ms", np.median([r[key][3] for _, r in rows]), [r[key][:3] for _, r in rows])
    trs = fp.raveform_tracks()
    with Pool(int(os.environ.get("FF_SLOTS", "4"))) as p:
        rs = p.map(rave, trs)
    json.dump(rs, open(fp.FD + "/eval_c_raveform.json", "w"), indent=0)
    four = [r for r in rs if r["four"]]
    tot = lambda key, R: sum(r[key][0] for r in R) / max(1, sum(r[key][1] for r in R))
    print("raveform 4x4 kick on-beat in drops", round(tot("drop", four), 3), "in breakdowns", round(tot("brk", four), 3), "off-beat share", round(tot("off", four), 3), "tracks", len(four))
    print("raveform downbeat F (aubio beats + bar tracker)", round(np.mean([r["dbF"] for r in rs]), 3), "beat F", round(np.mean([r["beatF"] for r in rs]), 3))
    g = collections.defaultdict(list)
    for r in rs: g[r["genre"]].append(r["dbF"])
    print({k: round(np.mean(v), 2) for k, v in g.items()})
