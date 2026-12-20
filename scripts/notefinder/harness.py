"""Shared harness: pitch-class frames for the note finder, chroma, pitch and notes."""
import sys, numpy as np, aubio
import os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from data import load_split, SR
SETTINGS = {'30k': (30000, 500, 4096), '44k': (44100, 512, 4096), '30kpe': (30000, 500, 4096)}
REAL = ['maestro', 'musicnet', 'guitarset', 'rwcpop']

_cache = {}
def track_audio(tr, setting):
    sr, hop, win = SETTINGS[setting]
    x = tr['audio'].astype(np.float32) / 32768.0
    if sr != SR:
        import soxr
        x = soxr.resample(x, SR, sr, quality='HQ')
    if setting.endswith('pe'):  # LedFx's "generic" pre-emphasis biquad before the FFT
        from scipy.signal import lfilter
        x = lfilter([0.85870, -1.71740, 0.85870], [1, -1.71605, 0.71874], x)
    n = len(x) // hop
    return np.ascontiguousarray(x[:n*hop], dtype=aubio.float_type), n

def labels(tr, n, setting):
    """(n,12) bool active pitch classes at each hop's end time; (n,) bool excluded."""
    sr, hop, win = SETTINGS[setting]
    t = (np.arange(n) + 1) * hop / sr
    y = np.zeros((n, 12), bool); ex = np.zeros(n, bool)
    for a, b, m in tr['notes']:
        i0 = np.searchsorted(t, a, 'left'); i1 = np.searchsorted(t, b, 'left')
        if m < 0: ex[i0:i1] = True
        else: y[i0:i1, int(round(m)) % 12] = True
    return y, ex

def spectra(x, n, setting):
    sr, hop, win = SETTINGS[setting]
    pv = aubio.pvoc(win, hop)
    out = np.empty((n, win//2+1), np.float32)
    for h in range(n):
        out[h] = pv(x[h*hop:(h+1)*hop]).norm
    return out

def cvec_iter(S):
    c = aubio.cvec((S.shape[1]-1)*2)
    for row in S:
        c.norm = row
        yield c

# ---------------------------------------------------------------- methods
def run_notefinder(S, setting, params, acts=None):
    sr, hop, win = SETTINGS[setting]
    nf = aubio.notefinder(win, sr)
    nf.set_frontend('dsp' if acts is None else 'nn')  # sets that front end's defaults; params override them
    for k, v in params.items():
        if k == 'range': nf.set_range(*v)
        else: getattr(nf, 'set_' + k)(v)
    out = np.zeros((len(S), 12), np.float32)
    for h, c in enumerate(cvec_iter(S)):
        if acts is None: out[h] = nf(c)
        else: out[h] = nf.do_activations(c, acts[h].astype(aubio.float_type))
    return out

def nf_features(S, setting):
    """the network's inputs: the 168 bands (0..1) and the level (dB), per hop"""
    sr, hop, win = SETTINGS[setting]
    nf = aubio.notefinder(win, sr)
    X = np.zeros((len(S), 169), np.float32)
    for h, c in enumerate(cvec_iter(S)):
        nf(c); X[h, :168] = nf.get_spectrum(); X[h, 168] = nf.get_level()
    return X

def run_chroma(S, setting, alpha=0.0):
    sr, hop, win = SETTINGS[setting]
    ch = aubio.chroma(win, sr)
    out = np.zeros((len(S), 12), np.float32); e = np.zeros(12, np.float32)
    for h, c in enumerate(cvec_iter(S)):
        v = np.asarray(ch(c)); e = alpha * e + (1 - alpha) * v; out[h] = e
    return out

def run_pitch(x, n, setting, method):
    sr, hop, win = SETTINGS[setting]
    p = aubio.pitch(method, win, hop, sr); p.set_unit('midi')
    out = np.zeros((n, 12), np.float32)
    for h in range(n):
        m = p(x[h*hop:(h+1)*hop])[0]
        if m > 0:
            out[h, int(round(m)) % 12] = max(p.get_confidence(), 1e-3)
    return out

def run_notes(x, n, setting):
    sr, hop, win = SETTINGS[setting]
    nt = aubio.notes('default', win, hop, sr)
    out = np.zeros((n, 12), np.float32); cur = -1
    for h in range(n):
        o = nt(x[h*hop:(h+1)*hop])
        if o[2] > 0 and cur >= 0 and int(round(o[2])) % 12 == cur: cur = -1
        if o[0] > 0: cur = int(round(o[0])) % 12
        if cur >= 0: out[h, cur] = 1.0
    return out

# ---------------------------------------------------------------- metrics
def counts(score, y, ex, thr, lag, hop_s):
    """per-track counts: TP FP FN, top1 hits, frames with labels, pred set changes, label set changes, seconds"""
    if lag > 0:
        score = score[lag:]; y = y[:len(y)-lag]; ex = ex[:len(ex)-lag]
    keep = ~ex
    pred = score >= thr
    pred &= score > 0
    p, g = pred[keep], y[keep]
    tp = int((p & g).sum()); fp = int((p & ~g).sum()); fn = int((~p & g).sum())
    has = g.any(1)
    top = score[keep].argmax(1); topv = score[keep].max(1)
    hit = int(((topv >= thr) & (topv > 0) & g[np.arange(len(g)), top] & has).sum())
    nl = int(has.sum())
    pc = int((pred[1:] != pred[:-1]).any(1).sum()); gc = int((y[1:] != y[:-1]).any(1).sum())
    t1 = np.where((topv >= thr) & (topv > 0), top, -1)
    tc = int((t1[1:] != t1[:-1]).sum())
    return np.array([tp, fp, fn, hit, nl, pc, gc, tc, len(score) * hop_s], float)

def summarise(C):
    """C: (tracks, 9) summed -> dict"""
    s = C.sum(0)
    tp, fp, fn, hit, nl, pc, gc, tc, sec = s
    P = tp / max(tp + fp, 1); R = tp / max(tp + fn, 1); F = 2*P*R / max(P + R, 1e-9)
    return dict(P=P, R=R, F1=F, top1=hit / max(nl, 1), flicker=pc / max(gc, 1), set_changes_s=pc / max(sec, 1e-9),
                ref_changes_s=gc / max(sec, 1e-9), top1_changes_s=tc / max(sec, 1e-9))

def bootstrap(C, B=2000, seed=0):
    rng = np.random.default_rng(seed)
    keys = list(summarise(C).keys()); vals = {k: [] for k in keys}
    for b in range(B):
        idx = rng.integers(0, len(C), len(C))
        r = summarise(C[idx])
        for k in keys: vals[k].append(r[k])
    return {k: (float(np.percentile(v, 2.5)), float(np.percentile(v, 97.5))) for k, v in vals.items()}
