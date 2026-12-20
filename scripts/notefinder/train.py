"""Train a small causal pitch-class network on the note finder's bands. One process trains the configs it is given, in turn."""
import sys, os, json, time, math, numpy as np, torch, torch.nn as nn
import numpy.typing as npt
torch.set_num_threads(int(os.environ.get('FF_SLOTS', '8')))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from data import FEAT  # noqa: E402
OUT = sys.argv[1]
TRAIN = os.environ.get('NN_TRAIN', 'maestro,musicnet,guitarset').split(','); VAL = os.environ.get('NN_VAL', 'maestro,musicnet,guitarset,rwcpop').split(',')
SETS = ['30k', '44k']
F32 = npt.NDArray[np.float32]
Split = tuple[npt.NDArray[np.float16], npt.NDArray[np.uint8], npt.NDArray[np.bool_], npt.NDArray[np.int64]]
def load(ds: str, split: str, s: str) -> Split:
    z = np.load(f'{FEAT}/{ds}-{split}-{s}.npz')
    Y = np.unpackbits(z['Y'], axis=1)[:, :12]
    return z['X'], Y, z['ex'], z['offsets']
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from model import Cfg, Net, fold_np, NB
cfgs: list[Cfg] = json.loads(sys.argv[2])
def macs(c: Cfg) -> int:
    nin = (24 if c['kind'] == 'fold' else NB) + 1
    m = nin * c['ctx'] * c['hidden'] + 12 * (c['gru'] or c['hidden'])
    m += 3 * c['gru'] * (c['hidden'] + c['gru']) if c['gru'] else c['hidden'] ** 2
    return m

print('loading', flush=True)
train = {(ds, s): load(ds, 'train', s) for ds in TRAIN for s in SETS}
val = {(ds, s): load(ds, 'validation', s) for ds in VAL for s in SETS}
def stats(kind: str) -> tuple[F32, F32]:
    Xs = np.concatenate([train[k][0][::50].astype(np.float32) for k in train])
    if kind == 'fold': Xs = np.concatenate([fold_np(Xs), Xs[:, NB:]], 1)
    Xs[:, -1] = np.clip(Xs[:, -1], -100, 0)
    return Xs.mean(0), Xs.std(0) + 1e-3
W = {'maestro': 0.35, 'musicnet': 0.45, 'guitarset': 0.2}
# LedFx's three pre-emphasis biquads (at its 30 kHz), as gains in dB at the band centres: an augmentation, since
# LedFx's spectrum is taken after one of them
_fk = 440.0 * 2 ** ((np.arange(NB) - 90) / 24.0)
_z = np.exp(-1j * 2 * np.pi * _fk / 30000.0)
PE_GAINS: list[F32] = []
for b0, b1, b2, a1, a2 in [(0.8268, -1.6536, 0.8268, -1.6536, 0.6536), (1.3662, -1.9256, 0.5621, -1.9256, 0.9283),
                           (0.85870, -1.71740, 0.85870, -1.71605, 0.71874)]:
    h = (b0 + b1 * _z + b2 * _z ** 2) / (1 + a1 * _z + a2 * _z ** 2)
    PE_GAINS.append((20 * np.log10(np.abs(h) + 1e-12)).astype(np.float32))
def pre_emphasis(x: F32, g: F32) -> F32:
    db = np.where(x[:, :NB] > 0, 80.0 * (x[:, :NB] - 1), -90.0) + g
    m = db.max(1, keepdims=True)
    x[:, :NB] = np.clip((db - m + 80.0) / 80.0, 0, 1); x[:, NB] += m[:, 0]
    return x
PE_P = 0.0
def batch(rng: np.random.Generator, B: int, T: int) -> tuple[torch.Tensor, torch.Tensor, torch.Tensor]:
    X = np.zeros((B, T, NB + 1), np.float32); Y = np.zeros((B, T, 12), np.float32); M = np.ones((B, T), np.float32)
    keys = list(train.keys()); p = np.array([W.get(k[0], 0.3) / len(SETS) for k in keys]); p /= p.sum()
    for b in range(B):
        k = keys[rng.choice(len(keys), p=p)]; Xa, Ya, Ea, offs = train[k]
        i = rng.integers(0, len(Xa) - T)
        x = Xa[i:i+T].astype(np.float32); y = Ya[i:i+T].astype(np.float32)
        sh = int(rng.integers(-6, 6))
        if sh:
            sp = np.zeros_like(x[:, :NB]); s2 = 2 * sh
            if s2 > 0: sp[:, s2:] = x[:, :NB - s2]
            else: sp[:, :NB + s2] = x[:, -s2:NB]
            x[:, :NB] = sp; y = np.roll(y, sh, axis=1)
        if PE_P and rng.random() < PE_P: x = pre_emphasis(x, PE_GAINS[rng.integers(0, 3)])
        x[:, NB] += rng.normal(0, 6)
        X[b], Y[b] = x, y; M[b] = ~Ea[i:i+T]
    return torch.from_numpy(X), torch.from_numpy(Y), torch.from_numpy(M)

def evaluate(net: Net) -> dict[str, float]:
    net.eval(); per: dict[str, float] = {}
    with torch.no_grad():
        for (ds, s), (Xa, Ya, Ea, offs) in val.items():
            P = []
            for a, b in zip(offs[:-1], offs[1:]):
                P.append(torch.sigmoid(net(torch.from_numpy(Xa[a:b].astype(np.float32))[None]))[0].numpy())
            P = np.concatenate(P); keep = ~Ea
            best = 0
            for thr in [0.2, 0.3, 0.4, 0.5, 0.6]:
                p = P[keep] >= thr; g = Ya[keep].astype(bool)
                tp = (p & g).sum(); fp = (p & ~g).sum(); fn = (~p & g).sum()
                f = 2 * tp / max(2 * tp + fp + fn, 1); best = max(best, f)
            per[f'{ds}-{s}'] = float(best)
    net.train()
    return per

results: list[dict[str, object]] = []
for c in cfgs:
    torch.manual_seed(c.get('seed', 0)); rng = np.random.default_rng(c.get('seed', 0)); PE_P = c.get('pe', 0.0)
    mu, sd = stats(c['kind'])
    net = Net(c['kind'], c['ctx'], c['hidden'], c['gru'], mu, sd)
    opt = torch.optim.AdamW(net.parameters(), lr=c.get('lr', 2e-3), weight_decay=1e-4)
    steps = c.get('steps', 6000); T = 96 if c['gru'] else 32
    sched = torch.optim.lr_scheduler.OneCycleLR(opt, max_lr=c.get('lr', 2e-3), total_steps=steps)
    bce = nn.BCEWithLogitsLoss(reduction='none')
    best: tuple[float, int, dict[str, torch.Tensor], dict[str, float]] | None = None; t0 = time.time()
    for step in range(1, steps + 1):
        X, Y, M = batch(rng, 64, T)
        loss = (bce(net(X), Y).mean(-1) * M).sum() / M.sum()
        opt.zero_grad(); loss.backward(); nn.utils.clip_grad_norm_(net.parameters(), 1.0); opt.step(); sched.step()
        if step % 1000 == 0 or step == steps:
            per = evaluate(net); score = float(np.mean([v for k, v in per.items() if not k.startswith('rwcpop')]))
            print(json.dumps(dict(cfg=c, step=step, loss=float(loss), score=score, per=per, sec=time.time() - t0)), flush=True)
            if best is None or score > best[0]: best = (score, step, {k: v.detach().clone() for k, v in net.state_dict().items()}, per)
    assert best is not None
    name = c['name']
    torch.save(dict(cfg=c, state=best[2], step=best[1], score=best[0], per=best[3], macs=macs(c)), f'{OUT}/{name}.pt')
    results.append(dict(name=name, cfg=c, score=best[0], step=best[1], per=best[3], macs=macs(c)))
    print('BEST', json.dumps(results[-1]), flush=True)
