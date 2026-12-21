"""Choose each method's threshold, lag (and chroma's smoothing) on validation, then (with --test) score test once, with track bootstrap CIs."""
import sys, os, json, numpy as np
from collections.abc import Sequence
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from data import RAW as DATA_RAW, FEAT as DATA_FEAT, WORK as DATA_WORK  # noqa: E402,F401
from harness import F32, F64, Bools, counts, summarise, bootstrap, SETTINGS, REAL
OUT = os.path.join(DATA_WORK, 'scores')
THR = [0.02, 0.05, 0.1, 0.15, 0.2, 0.25, 0.3, 0.35, 0.4, 0.45, 0.5, 0.55, 0.6, 0.7, 0.8, 0.9]; LAGS = list(range(0, 11))
def load(m: str, ds: str, split: str, s: str) -> tuple[list[F32], list[Bools], list[Bools]]:
    z = np.load(f'{OUT}/{m}/{ds}-{split}-{s}.npz'); L = np.load(f'{OUT}/labels/{ds}-{split}-{s}.npz')
    n = len(L['names'])
    sc = [z[f'arr_{i}'].astype(np.float32) for i in range(n)]
    ys = [np.unpackbits(L[f'y{i}'], axis=1)[:, :12].astype(bool) for i in range(n)]
    ex = [L[f'e{i}'] for i in range(n)]
    return sc, ys, ex
def ema(v: F32, a: float) -> F32:
    if a == 0: return v
    out = np.empty_like(v); e = np.zeros(12, np.float32)
    for h in range(len(v)): e = a * e + (1 - a) * v[h]; out[h] = e
    return out
def per_set(m: str, split: str, s: str, thr: float, lag: int, alpha: float = 0,
            sets: Sequence[str] = REAL) -> dict[str, F64]:
    sr, hop, win = SETTINGS[s]; r: dict[str, F64] = {}
    for ds in sets:
        if not os.path.exists(f'{OUT}/{m}/{ds}-{split}-{s}.npz'): continue
        sc, ys, ex = load(m, ds, split, s)
        r[ds] = np.array([counts(ema(v, alpha), y, e, thr, lag, hop / sr) for v, y, e in zip(sc, ys, ex)])
    return r
Choice = tuple[float, float, int, float, dict[str, float]]
def choose(m: str, s: str, alphas: Sequence[float] = (0,)) -> Choice:
    best: Choice | None = None
    for a in alphas:
        data = {ds: load(m, ds, 'validation', s) for ds in REAL if os.path.exists(f'{OUT}/{m}/{ds}-validation-{s}.npz')}
        data = {ds: ([ema(v, a) for v in d[0]], d[1], d[2]) for ds, d in data.items()}
        sr, hop, win = SETTINGS[s]
        for thr in THR:
            for lag in LAGS:
                f = [summarise(np.array([counts(v, y, e, thr, lag, hop / sr) for v, y, e in zip(*data[ds])]))['F1'] for ds in data]
                sc = float(np.mean(f))
                if best is None or sc > best[0]: best = (sc, thr, lag, a, dict(zip(data, f)))
    if best is None: raise SystemExit(f'no validation scores for {m} at {s}')
    return best
if __name__ == '__main__':
    methods = sys.argv[1].split(','); test = '--test' in sys.argv
    res = {}
    for m in methods:
        for s in SETTINGS:
            alphas = (0, 0.5, 0.8, 0.9, 0.95) if m == 'chroma_ema' else (0,)
            mm = 'chroma' if m == 'chroma_ema' else m
            sc, thr, lag, a, f = choose(mm, s, alphas)
            row: dict[str, object] = dict(val_meanF1=sc, thr=thr, lag=lag, alpha=a, val=f)
            if test:
                C = per_set(mm, 'test', s, thr, lag, a, sets=REAL + ['babyslakh'])
                row['test'] = {ds: dict(point=summarise(c), ci=bootstrap(c), tracks=len(c)) for ds, c in C.items()}
            res[f'{m}-{s}'] = row
            print(m, s, json.dumps({k: v for k, v in row.items() if k != 'test'}), flush=True)
    json.dump(res, open(sys.argv[2], 'w'), indent=1)
