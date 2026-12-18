"""Kick hits and their features from aubio.drums, for training and checking its kick classifier.

aubio.drums computes the features in C (src/onset/drums.c); this script only
drives aubio_drums_do_kick() over a signal and collects them, so the features
a model is trained on are the ones the library computes. train_kick.py trains
the classifier on them and export_kick_model.py writes it to
src/onset/drums_kick_model.h.
"""
import numpy as np

import aubio

# what the classifier was trained on
SR, HOP, WIN = 30000, 500, 1024
NFEAT1 = 114            # stage 1: the hit's own features
# the kick template: an average of earlier hits stage 1 gave more than
# TMPL_P0, over the level features of the bands and the low bins
TMPL_ALPHA, TMPL_P0, TMPL_MAX_S, TMPL_MAX_N = 0.2, 0.6, 30.0, 20


def stage1_names(delay=2):
    """the names of the features of a kick hit, in the order of drums.c

    frame k is k hops after the hit (-2 .. delay); bands b0..b8 are 20, 60,
    120, 250, 500 Hz, 1, 2, 4, 8 and 15 kHz; low bins lowbin0..9 are every
    30000 / 1024 Hz from 29 Hz
    """
    out = []
    out += [f"band{b}_t{k}" for k in range(-1, delay + 1) for b in range(9)]
    out += [f"dband{b}" for b in range(9)]
    out += [f"lowbin{j}_t{k}" for k in range(0, delay + 1) for j in range(10)]
    out += [f"dlowbin{j}" for j in range(10)]
    for k in range(-1, delay + 1):
        out += [f"lowc_t{k}", f"lpmax_t{k}", f"hpe_t{k}", f"rise_t{k}", f"pkpos_t{k}"]
    for k in range(1, delay + 1):
        out += [f"lpdecay_t{k}", f"lowcsweep_t{k}"]
    out += ["odfrel0", "odfrel1", "odfrel2", "snare_hit", "hat_hit"]
    assert len(out) == NFEAT1
    return out


def template_columns():
    """the stage 1 features the template follows: the band and low bin levels"""
    return [j for j, n in enumerate(stage1_names()) if n.startswith("band") or n.startswith("lowbin")]


def feature_names():
    """all the features of a kick hit, as aubio.drums.get_kick_features() gives them"""
    s1 = stage1_names()
    return s1 + ["tmpl_" + s1[j] for j in template_columns()] + ["tmpl_cos", "tmpl_age", "tmpl_count"]


NTMPL = len(template_columns())
NFEAT = NFEAT1 + NTMPL + 3


def template_features(X1, t, p0):
    """the template features of a stream's kick hits, as drums.c computes them

    X1: the hits' stage 1 features (n, NFEAT1), in order; t: their times in
    seconds; p0: stage 1's probabilities. Each hit is compared with the
    template of the hits before it; a hit with p0 > TMPL_P0 then moves the
    template towards itself.
    """
    cols = template_columns()
    out = np.zeros((len(X1), NTMPL + 3), np.float32)
    T, last, cnt = None, 0.0, 0
    for i in range(len(X1)):
        v = np.asarray(X1[i, cols], np.float32)
        if T is None:
            out[i, -2] = TMPL_MAX_S
        else:
            d = v.astype(np.float64)
            tt = T.astype(np.float64)
            cs = d @ tt / (np.sqrt(d @ d) * np.sqrt(tt @ tt) + 1e-9)
            out[i, :NTMPL] = v - T
            out[i, NTMPL:] = [cs, min(t[i] - last, TMPL_MAX_S), min(cnt, TMPL_MAX_N)]
        if p0[i] > np.float32(TMPL_P0):
            T = v.copy() if T is None else np.float32(1 - TMPL_ALPHA) * T + np.float32(TMPL_ALPHA) * v
            last, cnt = t[i], cnt + 1
    return out


def kick_hits(x, sr=SR, hop=HOP, win=WIN):
    """run aubio.pvoc and aubio.drums.do_kick over mono samples x

    returns, for each kick hit, the time of its hop's end in seconds, its
    features (n, NFEAT) and the probability do_kick reported for it (n,)
    """
    x = np.ascontiguousarray(x, dtype=aubio.float_type)
    pv = aubio.pvoc(win, hop)
    d = aubio.drums(win, hop, sr)
    delay = d.get_kick_delay()
    n = len(x) // hop
    hit = np.zeros(n, bool)
    t, F, P = [], [], []
    for j in range(n):
        fr = x[j * hop:(j + 1) * hop]
        o = d.do_kick(pv(fr), fr)
        hit[j] = o[0] > 0
        if j >= delay and hit[j - delay]:
            t.append((j - delay + 1) * hop / sr)
            F.append(d.get_kick_features())
            P.append(o[6])
    F = np.array(F, np.float32).reshape(len(t), len(F[0]) if F else NFEAT)
    return np.array(t), F, np.array(P, np.float32)


def label(t, ref, before=0.06, after=0.03):
    """1 for a hit reported at t with a reference kick in [t - before, t + after]
    (hits are reported 11 to 15 ms after the kick), 0 otherwise"""
    ref = np.sort(np.asarray(ref, float))
    j = np.searchsorted(ref, np.asarray(t) - before)
    return np.array([int(j[k] < len(ref) and ref[j[k]] <= t[k] + after) for k in range(len(t))], int)
