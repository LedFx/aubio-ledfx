"""Train causal pitch-class networks on the inputs of extract.py. One process trains the configs it is given, in turn.

usage: train_nn.py OUTDIR CONFIGS   (CONFIGS: a JSON list of model.Cfg)

Each batch: 64 windows of T hops drawn from the training splits (weights WEIGHTS, and cfg['slakh'] for
Slakh2100's renders), at 30 kHz/500 and 44.1 kHz/512; pitch shifts of up to 6 semitones (labels rolled with them),
level jitter of 6 dB, and, with probability pe, one of LedFx's three pre-emphasis filters applied to the inputs.
AdamW with a one-cycle rate; every 1000 steps the validation F1 (best of 5 thresholds) on MAESTRO, MusicNet,
GuitarSet and RWC Popular; the step with the best mean of the first three is kept. Writes OUTDIR/NAME.pt
(config, weights, step, scores) and OUTDIR/NAME.log.
$NOTEFINDER_INPUTS: a faster copy of $NOTEFINDER_DATA/feat, such as a local disk. The device is CUDA where there
is one, else the CPU.
"""
import json
import os
import sys
import time
from collections.abc import Sequence
from typing import TextIO, TypedDict

import numpy as np
import numpy.typing as npt
import torch
from torch import nn

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from data import FEAT  # noqa: E402
from inputs import DLIN  # noqa: E402
from model import NBANDS, NIN, Cfg, Net, macs  # noqa: E402

F32 = npt.NDArray[np.float32]
INPUTS = os.environ.get('NOTEFINDER_INPUTS', FEAT)
TRAIN = ('maestro', 'musicnet', 'guitarset')
VAL = ('maestro', 'musicnet', 'guitarset', 'rwcpop')
SETTINGS = ('30k', '44k')
WEIGHTS = {'maestro': 0.35, 'musicnet': 0.45, 'guitarset': 0.2}
BATCH = 64
THRESHOLDS = (0.2, 0.3, 0.4, 0.5, 0.6)
# LedFx's pre-emphasis biquads (b0, b1, b2, a1, a2) at its 30 kHz
PRE_EMPHASIS = ((0.8268, -1.6536, 0.8268, -1.6536, 0.6536), (1.3662, -1.9256, 0.5621, -1.9256, 0.9283),
                (0.85870, -1.71740, 0.85870, -1.71605, 0.71874))
Key = tuple[str, str, str]


class Labels(TypedDict):
    y: npt.NDArray[np.bool_]        # (hops, 12)
    keep: npt.NDArray[np.bool_]     # hops with known labels
    offsets: npt.NDArray[np.int64]  # first hop of each recording


class Result(TypedDict):
    cfg: Cfg
    state: dict[str, torch.Tensor]
    step: int
    score: float
    per: dict[str, float]
    macs: int
    sec: float


def load_inputs(key: Key, kind: str) -> npt.NDArray[np.float16]:
    return np.load(f"{INPUTS}/{'-'.join(key)}-{kind}.npy", mmap_mode='r')


def load_labels(key: Key) -> Labels:
    z = np.load(f"{FEAT}/{'-'.join(key)}.npz")
    return Labels(y=np.unpackbits(z['Y'], axis=1)[:, :12].astype(bool), keep=~z['ex'].astype(bool),
                  offsets=z['offsets'])


def centres(kind: str) -> npt.NDArray[np.float64]:
    """each input's centre frequency"""
    if kind == 'lin':
        return np.asarray((np.arange(NIN['lin'] - 1) + 1) * DLIN, np.float64)
    return np.asarray(440.0 * 2 ** ((np.arange(NBANDS) - 90) / 24.0), np.float64)


def pre_emphasis_gains(kind: str) -> F32:
    """(3, bins): each biquad's gain in dB at the inputs' centre frequencies"""
    z = np.exp(-1j * 2 * np.pi * centres(kind) / 30000.0)
    gains = [20 * np.log10(np.abs((b0 + b1 * z + b2 * z ** 2) / (1 + a1 * z + a2 * z ** 2)) + 1e-12)
             for b0, b1, b2, a1, a2 in PRE_EMPHASIS]
    return np.stack(gains).astype(np.float32)


class Batches:
    """draws and augments training batches on the network's device"""

    def __init__(self, cfg: Cfg, dev: torch.device) -> None:
        self.cfg, self.dev, self.kind = cfg, dev, cfg['input']
        w = dict(WEIGHTS)
        if cfg.get('slakh', 0.0) > 0:
            w['slakh'] = cfg.get('slakh', 0.0)
        self.keys: list[Key] = [(ds, 'train', s) for ds in w for s in SETTINGS]
        p = np.array([w[k[0]] for k in self.keys])
        self.p = p / p.sum()
        self.x = {k: load_inputs(k, self.kind) for k in self.keys}
        self.lab = {k: load_labels(k) for k in self.keys}
        self.gains = pre_emphasis_gains(self.kind)

    def draw(self, rng: np.random.Generator, n: int, T: int) -> tuple[torch.Tensor, torch.Tensor, torch.Tensor]:
        """n windows of T hops: inputs, labels and which hops count"""
        xs: list[npt.NDArray[np.float16]] = []
        ys: list[npt.NDArray[np.bool_]] = []
        ms: list[npt.NDArray[np.bool_]] = []
        counts = np.bincount(rng.choice(len(self.keys), size=n, p=self.p), minlength=len(self.keys))
        for k, c in zip(self.keys, counts):
            if not c:
                continue
            x, lab = self.x[k], self.lab[k]
            idx = rng.integers(0, len(x) - T, c)[:, None] + np.arange(T)[None, :]
            xs.append(x[idx])
            ys.append(lab['y'][idx])
            ms.append(lab['keep'][idx])

        def to(a: Sequence[npt.NDArray[np.generic]]) -> torch.Tensor:
            return torch.from_numpy(np.concatenate(a).astype(np.float32)).to(self.dev)
        return to(xs), to(ys), to(ms)

    def augment(self, rng: np.random.Generator, X: torch.Tensor,
                Y: torch.Tensor) -> tuple[torch.Tensor, torch.Tensor]:
        """pitch shift, pre-emphasis and level jitter"""
        dev, n, T, nb = self.dev, X.shape[0], X.shape[1], X.shape[2] - 1
        b, level = X[..., :nb], X[..., nb:]
        shift = torch.as_tensor(rng.integers(-6, 6, n), device=dev)
        bins = torch.arange(nb, device=dev)[None, :]
        if self.kind == 'bands':
            pos = (bins - 2 * shift[:, None]).float()  # 2 bands a semitone
        else:
            pos = (bins + 1) / 2.0 ** (shift[:, None] / 12.0) - 1
        lo = pos.floor().long()
        frac = (pos - lo)[:, None, :]

        def pick(j: torch.Tensor) -> torch.Tensor:
            ok = ((j >= 0) & (j < nb))[:, None, :]
            return torch.gather(b, 2, j.clamp(0, nb - 1)[:, None, :].expand(-1, T, -1)) * ok
        b = pick(lo) * (1 - frac) + pick(lo + 1) * frac
        roll = ((torch.arange(12, device=dev)[None, :] - shift[:, None]) % 12)[:, None, :].expand(-1, T, -1)
        Y = torch.gather(Y, 2, roll)
        pe = rng.random(n) < self.cfg.get('pe', 0.0)
        if pe.any():
            g = torch.as_tensor(self.gains[rng.integers(0, 3, n)], device=dev)[:, None, :]
            db = torch.where(b > 0, 80.0 * (b - 1), torch.full_like(b, -90.0)) + g
            top = db.amax(-1, keepdim=True)
            sel = torch.as_tensor(pe, device=dev)[:, None, None]
            b = torch.where(sel, ((db - top + 80.0) / 80.0).clamp(0, 1), b)
            level = torch.where(sel, level + top, level)
        jitter = torch.as_tensor(rng.normal(0, 6, n), device=dev, dtype=torch.float32)
        return torch.cat([b, level + jitter[:, None, None]], -1), Y

    def stats(self) -> tuple[F32, F32]:
        """mean and standard deviation of the inputs over sampled windows"""
        rng = np.random.default_rng(1234)
        xs = [self.draw(rng, 16, 96)[0] for _ in range(64)]
        X = torch.cat(xs).reshape(-1, NIN[self.kind])
        X[:, -1] = X[:, -1].clamp(-100, 0)
        return X.mean(0).cpu().numpy(), (X.std(0) + 1e-3).cpu().numpy()


class Validation:
    """the validation recordings, padded into one batch a set and setting"""

    def __init__(self, kind: str, dev: torch.device) -> None:
        self.sets: dict[str, tuple[torch.Tensor, Labels]] = {}
        for ds in VAL:
            for s in SETTINGS:
                k: Key = (ds, 'validation', s)
                x, lab = load_inputs(k, kind), load_labels(k)
                spans = list(zip(lab['offsets'][:-1], lab['offsets'][1:]))
                X = np.zeros((len(spans), max(b - a for a, b in spans), x.shape[1]), np.float32)
                for i, (a, b) in enumerate(spans):
                    X[i, :b - a] = x[a:b]
                self.sets[f'{ds}-{s}'] = torch.from_numpy(X).to(dev), lab

    def score(self, net: Net) -> dict[str, float]:
        """the best F1 over the thresholds, a set and setting"""
        net.eval()
        per: dict[str, float] = {}
        with torch.no_grad():
            for name, (X, lab) in self.sets.items():
                P = np.concatenate([torch.sigmoid(net(X[i:i + 4])).cpu().numpy() for i in range(0, len(X), 4)])
                off = lab['offsets']
                p = np.concatenate([P[i, :b - a] for i, (a, b) in enumerate(zip(off[:-1], off[1:]))])[lab['keep']]
                g = lab['y'][lab['keep']]
                best = 0.0
                for thr in THRESHOLDS:
                    on = p >= thr
                    tp, fp, fn = (on & g).sum(), (on & ~g).sum(), (~on & g).sum()
                    best = max(best, float(2 * tp / max(2 * tp + fp + fn, 1)))
                per[name] = best
        net.train()
        return per


def train(cfg: Cfg, log: TextIO, dev: torch.device) -> Result:
    torch.manual_seed(cfg['seed'])
    rng = np.random.default_rng(cfg['seed'])
    data, val = Batches(cfg, dev), Validation(cfg['input'], dev)
    mu, sd = data.stats()
    net = Net(cfg, mu, sd).to(dev)
    lr, steps, smooth = cfg.get('lr', 2e-3), cfg['steps'], cfg.get('smooth', 0.0)
    opt = torch.optim.AdamW(net.parameters(), lr=lr, weight_decay=1e-4)
    sched = torch.optim.lr_scheduler.OneCycleLR(opt, max_lr=lr, total_steps=steps)
    best: Result | None = None
    t0 = time.time()
    for step in range(1, steps + 1):
        X, Y, M = data.draw(rng, BATCH, cfg['T'])
        X, Y = data.augment(rng, X, Y)
        target = Y * (1 - 2 * smooth) + smooth
        loss = (nn.functional.binary_cross_entropy_with_logits(net(X), target, reduction='none').mean(-1)
                * M).sum() / M.sum()
        opt.zero_grad()
        loss.backward()
        nn.utils.clip_grad_norm_(net.parameters(), 1.0)
        opt.step()
        sched.step()
        if step % 1000 == 0 or step == steps:
            per = val.score(net)
            score = float(np.mean([v for k, v in per.items() if not k.startswith('rwcpop')]))
            log.write(json.dumps(dict(step=step, loss=float(loss.detach()), score=score, per=per,
                                      sec=time.time() - t0)) + '\n')
            log.flush()
            if best is None or score > best['score']:
                best = Result(cfg=cfg, state={k: v.detach().cpu().clone() for k, v in net.state_dict().items()},
                              step=step, score=score, per=per, macs=macs(cfg), sec=0.0)
    assert best is not None
    best['sec'] = time.time() - t0
    return best


if __name__ == '__main__':
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    torch.set_num_threads(int(os.environ.get('FF_SLOTS', '8')))
    device = torch.device('cuda' if torch.cuda.is_available() else 'cpu')
    configs: list[Cfg] = json.loads(sys.argv[2])
    for c in configs:
        with open(f"{out}/{c['name']}.log", 'w') as fh:
            res = train(c, fh, device)
        torch.save(res, f"{out}/{c['name']}.pt")
        print('BEST', c['name'], res['step'], round(res['score'], 4), json.dumps(res['per']), flush=True)
