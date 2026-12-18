
"""Causal section state (drop / buildup / breakdown / other) per beat, on Raveform (2026-12-18)."""
import sys, json
import numpy as np
import fp, drums_proto as d

FEAT = fp.FD + "/feat"
CLASSES = ["other", "buildup", "drop", "breakdown"]
def lab(name):
    return {"buildup": 1, "drop": 2, "breakdown": 3}.get(name, 0)

def decaying_max(v, decay):
    m = np.empty_like(v); cur = -1e9
    for i, x in enumerate(v):
        cur = max(x, cur - decay); m[i] = cur
    return m

def track_beats(z):
    """beat hop indices from aubio's live beats; frames before the first are dropped"""
    return np.flatnonzero(z["beat"])

FEATURE_NAMES = []
def beat_features(z):
    bh = track_beats(z)
    t = fp.frame_times(len(z["beat"]))
    tb = t[bh]
    kick = z["kick"]; hat = z["hat"]
    snare = d.pick(z["odf_snare"], 1.5, 0.0, mode="rise")
    def hit_at(hits, w0=0.1, w1=0.02):
        j = np.searchsorted(hits, tb - w0)
        return np.array([(j[k] < len(hits)) and (hits[j[k]] <= tb[k] + w1) for k in range(len(tb))], float)
    def count_between(hits):
        c = np.searchsorted(hits, tb); return np.diff(np.concatenate([[0], c])).astype(float)
    k1 = hit_at(kick); h1 = count_between(hat); s1 = count_between(snare)
    B = z["bands"]; n = len(bh)
    # per-beat means of frame features over the last beat
    def per_beat(v):
        c = np.concatenate([[0], np.cumsum(v, axis=0)])
        lo = np.concatenate([[max(0, bh[0] - 30)], bh[:-1]])
        return (c[bh + 1] - c[lo]) / np.maximum(1, (bh + 1 - lo))[:, None] if v.ndim > 1 else (c[bh + 1] - c[lo]) / np.maximum(1, bh + 1 - lo)
    low = per_beat(B[:, :2].mean(1)); mid = per_beat(B[:, 3:6].mean(1)); high = per_beat(B[:, 7:].mean(1))
    loud = per_beat(z["rms"]); flat = per_beat(np.log(z["flat"] + 1e-6)); cent = per_beat(np.log(z["cent"] + 1))
    snd = per_beat(z["odf_snare"]); hatd = per_beat(z["odf_hat"])
    def rate(v, w):
        c = np.concatenate([[0], np.cumsum(v)]); i = np.arange(1, n + 1); lo = np.maximum(0, i - w)
        return (c[i] - c[lo]) / np.maximum(1, i - lo)
    def slope(v, w=4):
        a = rate(v, w); b = np.concatenate([np.full(w, a[0]), a[:-w]]); return a - b
    rel = lambda v: v - decaying_max(v, 0.02)  # dB below the recent max, forgetting 0.02 dB per beat
    since = np.zeros(n); s = 32
    for i in range(n):
        s = 0 if k1[i] else min(32, s + 1); since[i] = s
    F = np.stack([
        rate(k1, 4), rate(k1, 16), np.log1p(since),
        rate(h1, 4), rate(s1, 4), slope(s1, 4),
        rel(rate(low, 2)), rel(rate(loud, 2)), rel(rate(high, 2)), rel(rate(mid, 2)),
        rate(low, 2) - rate(mid, 2),
        slope(low, 4), slope(loud, 4), slope(high, 4), slope(flat, 4), slope(cent, 4), slope(snd, 4),
        flat, cent, slope(loud, 8), slope(high, 8),
    ], 1)
    FEATURE_NAMES[:] = ["kick4", "kick16", "since_kick", "hat4", "snare4", "snare_slope", "low_rel", "loud_rel",
                        "high_rel", "mid_rel", "low_minus_mid", "low_slope", "loud_slope", "high_slope", "flat_slope",
                        "cent_slope", "snd_slope", "flat", "cent", "loud_slope8", "high_slope8"]
    return tb, F

def load_all():
    data = []
    for tr in fp.raveform_tracks():
        z = np.load(f"{FEAT}/rf-{tr['id']}.npz")
        tb, F = beat_features(z)
        y = np.array([lab(fp.section_at(tr["sections"], x)) for x in tb])
        data.append(dict(id=tr["id"], genre=tr["genre"], tb=tb, F=F, y=y, sections=tr["sections"]))
    return data

def smooth_probs(P, a=0.5):
    out = np.empty_like(P); cur = P[0]
    for i, p in enumerate(P):
        cur = a * cur + (1 - a) * p; out[i] = cur
    return out

def drop_events(tb, pred, min_gap=4):
    ev = []; run = 0
    for i in range(1, len(pred)):
        if pred[i] == 2 and pred[i - 1] != 2 and run >= min_gap:
            ev.append(tb[i])
        run = 0 if pred[i] == 2 else run + 1
    return np.array(ev)

def ref_drop_starts(sections):
    out = []; prev = None
    for s in sections:
        if s["name"] == "drop" and prev != "drop": out.append(s["start"])
        prev = s["name"]
    return np.array(out)

def evaluate(data, preds):
    from sklearn.metrics import f1_score, confusion_matrix
    y = np.concatenate([x["y"] for x in data]); p = np.concatenate(preds)
    f1 = f1_score(y, p, average=None, labels=[0, 1, 2, 3])
    cm = confusion_matrix(y, p, labels=[0, 1, 2, 3], normalize="true")
    # drop start events: hit if the event falls in [start - 1 s, start + 8 s]
    tp = fpos = nref = 0; lat = []
    for x, pr in zip(data, preds):
        ev = drop_events(x["tb"], pr); ref = ref_drop_starts(x["sections"]); nref += len(ref); used = set()
        for e in ev:
            m = [k for k, r in enumerate(ref) if r - 1 <= e <= r + 8 and k not in used]
            if m: used.add(m[0]); tp += 1; lat.append(e - ref[m[0]])
            else: fpos += 1
    P = tp / max(1, tp + fpos); R = tp / max(1, nref)
    return dict(acc=round(float((y == p).mean()), 3), f1=dict(zip(CLASSES, np.round(f1, 3).tolist())),
                drop_P=round(P, 3), drop_R=round(R, 3), drop_lat_med_s=round(float(np.median(lat)), 2) if lat else None,
                cm=np.round(cm, 2).tolist())

if __name__ == "__main__":
    from sklearn.linear_model import LogisticRegression
    from sklearn.preprocessing import StandardScaler
    from sklearn.ensemble import HistGradientBoostingClassifier
    data = load_all()
    rng = np.random.default_rng(0); order = rng.permutation(len(data)); folds = [order[i::3] for i in range(3)]
    print("beats", sum(len(x["y"]) for x in data), "class share", np.bincount(np.concatenate([x["y"] for x in data])) / sum(len(x["y"]) for x in data))
    # hand rule baseline
    preds = []
    for x in data:
        F = x["F"]; p = np.zeros(len(F), int)
        p[(F[:, 0] >= 0.75) & (F[:, 6] > -8)] = 2
        p[(F[:, 0] <= 0.25)] = 3
        preds.append(p)
    print("rule", json.dumps(evaluate(data, preds)))
    for name, mk in [("logreg", lambda: LogisticRegression(max_iter=2000, C=1.0, class_weight="balanced")),
                     ("gbt", lambda: HistGradientBoostingClassifier(max_depth=4, max_iter=200, class_weight="balanced"))]:
        for a in (0.0, 0.6, 0.8):
            preds = [None] * len(data)
            for k in range(3):
                tr = [i for i in range(len(data)) if i not in set(folds[k])]
                X = np.concatenate([data[i]["F"] for i in tr]); Y = np.concatenate([data[i]["y"] for i in tr])
                sc = StandardScaler().fit(X); m = mk().fit(sc.transform(X), Y)
                for i in folds[k]:
                    P = m.predict_proba(sc.transform(data[i]["F"]))
                    preds[i] = smooth_probs(P, a).argmax(1) if a else P.argmax(1)
            print(name, "smooth", a, json.dumps(evaluate(data, preds)))
    X = np.concatenate([x["F"] for x in data]); Y = np.concatenate([x["y"] for x in data])
    sc = StandardScaler().fit(X); m = LogisticRegression(max_iter=2000, class_weight="balanced").fit(sc.transform(X), Y)
    for c, row in zip(CLASSES, m.coef_):
        top = np.argsort(-np.abs(row))[:5]
        print(c, [(FEATURE_NAMES[j], round(row[j], 2)) for j in top])
