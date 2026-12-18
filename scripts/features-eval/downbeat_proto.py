
"""Causal downbeat (bar phase) on Raveform: per-beat evidence + 4-slot accumulator (2026-12-18)."""
import numpy as np, json, warnings
warnings.filterwarnings("ignore")
import mir_eval
import fp, drums_proto as d
FEAT = fp.FD + "/feat"

def per_beat_feats(z, tb):
    """features of each beat interval [tb[i-1], tb[i]) and the hop right at the beat; causal at tb[i] + 1 hop"""
    t = fp.frame_times(len(z["beat"]))
    bh = np.clip(np.searchsorted(t, tb), 1, len(t) - 1)
    lo = np.concatenate([[max(0, bh[0] - 30)], bh[:-1]])
    def seg_mean(v):
        c = np.concatenate([np.zeros((1,) + v.shape[1:]), np.cumsum(v, axis=0)])
        return (c[bh] - c[lo]) / np.maximum(1, bh - lo).reshape((-1,) + (1,) * (v.ndim - 1))
    def cchg(C):
        c = np.log(seg_mean(C) + 1e-9); c = c - c.mean(1, keepdims=True); c = c / (np.linalg.norm(c, axis=1, keepdims=True) + 1e-9)
        return np.concatenate([[0], 1 - (c[1:] * c[:-1]).sum(1)])
    chg = cchg(z["chroma_treble"]); bchg_ = cchg(z["chroma_bass"])
    B = seg_mean(z["bands"]); bchg = np.concatenate([[0], np.abs(np.diff(B, axis=0)).mean(1)])
    lowchg = np.concatenate([[0], np.diff(B[:, :2].mean(1))])
    # onset strength right at the beat (+-2 hops)
    def at(v):
        return np.array([v[max(0, h - 2):h + 3].max() for h in bh])
    kick, hat, snr = at(z["odf_kick"]), at(z["odf_hat"]), at(z["odf_snare"])
    def rel(v):  # relative to the mean of the previous 8 beats
        c = np.concatenate([[0], np.cumsum(v)]); i = np.arange(len(v)); l8 = np.maximum(0, i - 8)
        return v / ((c[i] - c[l8]) / np.maximum(1, i - l8) + 1e-6)
    hatv = at(z["odf_hat"]); cym = rel(hatv)  # crash on the one
    loud = seg_mean(z["rms"]); loudchg = np.concatenate([[0], np.diff(loud)])
    sh = lambda v: np.concatenate([[0], v[:-1]])  # onsets at beat i-1, known at beat i
    F = np.stack([bchg_, chg, bchg, lowchg, sh(rel(kick)), sh(rel(snr)), sh(cym), loudchg], 1)
    return F  # row i describes beat i-1

def truth(tr, tb):
    """bar position of each beat from the reference: 0 at a downbeat, counted from the nearest reference beat"""
    rb, db = tr["beats"], tr["downbeats"]
    pos_ref = np.full(len(rb), -1)
    j = np.searchsorted(rb, db - 0.035)
    k = -1
    isdb = np.zeros(len(rb), bool)
    for jj in j:
        if jj < len(rb) and abs(rb[jj] - db[np.searchsorted(db, rb[jj] - 0.035)]) < 0.07: isdb[jj] = True
    cnt = -1
    for i in range(len(rb)):
        cnt = 0 if isdb[i] else (cnt + 1 if cnt >= 0 else -1); pos_ref[i] = cnt
    near = np.searchsorted(rb, tb); out = np.full(len(tb), -1)
    for i, t in enumerate(tb):
        cands = [q for q in (near[i] - 1, near[i]) if 0 <= q < len(rb)]
        q = min(cands, key=lambda q: abs(rb[q] - t))
        if abs(rb[q] - t) < 0.07: out[i] = pos_ref[q]
    return out

def track(score, decay=0.9, warm=8):
    acc = np.zeros(4); pred = np.zeros(len(score), int)
    for i, s in enumerate(score):
        acc *= decay; acc[(i - 1) % 4] += s  # evidence at i is about beat i-1
        ph = int(np.argmax(acc))  # slot that holds the downbeats
        pred[i] = (i - ph) % 4      # bar position of beat i
    return pred

def load(source):
    data = []
    for tr in fp.raveform_tracks():
        z = dict(np.load(f"{FEAT}/rf-{tr['id']}.npz")); zc = np.load(f"{FEAT}/rf-{tr['id']}.chroma.npz"); z["chroma_bass"] = zc["bass"]; z["chroma_treble"] = zc["treble"]
        if source == "ref":
            tb = tr["beats"]
        else:
            tb = fp.frame_times(len(z["beat"]))[np.flatnonzero(z["beat"])]
        F = per_beat_feats(z, tb); y = truth(tr, tb)
        data.append(dict(id=tr["id"], genre=tr["genre"], tb=tb, F=F, y=y, db=tr["downbeats"]))
    return data

def evaluate(data, preds):
    acc_all, n_all, dbF = 0, 0, []
    for x, p in zip(data, preds):
        m = (x["y"] >= 0) & (x["y"] <= 3) & (x["tb"] > 10)
        acc_all += (p[m] == x["y"][m]).sum(); n_all += m.sum()
        est = x["tb"][p == 0]; ref = x["db"]
        ref = ref[ref > 10]; est = est[est > 10]
        dbF.append(mir_eval.onset.f_measure(ref, est, window=0.07)[0] if len(ref) and len(est) else 0)
    return dict(bar_pos_acc=round(acc_all / max(1, n_all), 3), downbeat_F=round(float(np.mean(dbF)), 3),
                tracks_F_over_0_9=int(sum(f > 0.9 for f in dbF)), n=len(dbF))

if __name__ == "__main__":
    from sklearn.linear_model import LogisticRegression
    from sklearn.preprocessing import StandardScaler
    names = ["bass_chroma_chg", "treble_chroma_chg", "band_chg", "low_chg", "kick_rel", "snare_rel", "cym_rel", "loud_chg"]
    for source in ("ref", "aubio"):
        data = load(source)
        rng = np.random.default_rng(0); order = rng.permutation(len(data)); folds = [order[i::3] for i in range(3)]
        print(source, "chance-level bar_pos_acc 0.25")
        for feat in ([0], [1], [2], [3], [0, 1, 2, 3], list(range(8))):
            for decay in (0.97, 0.99):
                preds = [None] * len(data)
                for k in range(3):
                    tr = [i for i in range(len(data)) if i not in set(folds[k])]
                    X = np.concatenate([data[i]["F"][:, feat] for i in tr]); Yr = np.concatenate([np.concatenate([[-1], data[i]["y"][:-1]]) for i in tr]); Y = Yr == 0; keep = Yr >= 0
                    sc = StandardScaler().fit(X[keep]); m = LogisticRegression(max_iter=1000).fit(sc.transform(X[keep]), Y[keep])
                    for i in folds[k]:
                        s = m.decision_function(sc.transform(data[i]["F"][:, feat]))
                        preds[i] = track(s, decay)
                print(source, [names[f] for f in feat], decay, json.dumps(evaluate(data, preds)))
        X = np.concatenate([x["F"] for x in data]); Y = np.concatenate([np.concatenate([[-1], x["y"][:-1]]) for x in data]); keep = Y >= 0
        sc = StandardScaler().fit(X[keep]); m = LogisticRegression(max_iter=1000).fit(sc.transform(X[keep]), Y[keep] == 0)
        print(source, "coef", dict(zip(names, np.round(m.coef_[0], 2).tolist())), "scale", sc.mean_.round(3).tolist(), sc.scale_.round(3).tolist(), m.intercept_.round(3).tolist())
