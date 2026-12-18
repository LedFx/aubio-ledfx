
import numpy as np, glob
import fp, drums_proto as d
from ledfx_rig import corpus
from kick_variants import norm as norm_odf  # the same running-mean normalisation
clips = fp.egmd_clips()
def refs_vel(c, vmin):
    src = c["annotations"]["onset"]["source"]
    f = glob.glob(f"{fp.CORPUS}/cache/{src}/*.mid*")[0]
    _, ev = corpus._midi_events(open(f, "rb").read())
    s0, L = c["start"], c["length"]
    notes = [(t - s0, m.note, m.velocity) for t, m in ev if m.type == "note_on" and m.velocity > 0 and s0 <= t < s0 + L]
    return {k: corpus.merge_close(np.array(sorted(t for t, n, v in notes if n in S and v >= vmin)), 0.03) for k, S in (("kick", fp.KICK), ("snare", fp.SNARE), ("cym", fp.CYM))}
fns = {"kick": lambda S: d.pick(d.band_odf(S, 30, 120, 1), 2.2, 0.05, mode="rise"),
       "cym": lambda S: d.pick(d.band_odf(S, 8000, 15000, 100), 1.2, 0.02, mode="rise"),
       "snare": lambda S: d.pick(np.sqrt(norm_odf(d.band_odf(S, 150, 400, 1)) * norm_odf(d.band_odf(S, 2000, 6000, 1))), 1.5, 0.0, mode="rise")}
for vmin in (1, 60, 90):
    for cls, fn in fns.items():
        rows = []
        for c in clips:
            S = fp.spectra(fp.load(f"{fp.CORPUS}/clips/{c['id']}/30k.wav"))
            r = refs_vel(c, vmin)[cls]
            est = fn(S)
            best = max(np.arange(-0.1, 0.1001, 0.005), key=lambda o: d.score(r, est - o)["F"]) if len(r) else 0
            s = d.score(r, est - best)
            rows.append((c["id"][5:10], len(r), round(s["F"], 2), round(s["P"], 2), round(s["R"], 2), round(best * 1000)))
        print(vmin, cls, "meanF", round(np.nanmean([x[2] for x in rows]), 3), rows)
