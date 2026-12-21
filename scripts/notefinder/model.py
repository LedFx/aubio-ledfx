"""The pitch-class network, in PyTorch (src/notes/notefinder.c runs the exported one).

Inputs (extract.py): 'bands', the note finder's 168 quarter-tone bands and level; or 'lin', the 389
linear-frequency bins and level of inputs.py. Both in relative dB (0..1), the level in dB last. The network: the
inputs standardised (the level clamped to -100..0), a ReLU layer over the last ctx hops, a causal GRU of one or
more layers (gru 0: a second ReLU layer instead), and 12 logits, one per pitch class.
"""
from collections.abc import Mapping
from typing import NotRequired, TypedDict, cast

import numpy as np
import numpy.typing as npt
import torch
from torch import nn

from inputs import NLIN

F32 = npt.NDArray[np.float32]
NBANDS = 168
NIN = {'bands': NBANDS + 1, 'lin': NLIN + 1}


class Cfg(TypedDict):
    """one network to train (train_nn.py)"""
    name: str
    input: str                      # 'bands' or 'lin'
    ctx: int                        # hops the first layer sees
    hidden: int
    gru: int                        # GRU units, 0 for an MLP
    layers: int                     # GRU layers
    T: int                          # hops of each training window
    steps: int
    seed: int
    pe: NotRequired[float]          # probability of one of LedFx's pre-emphasis filters
    smooth: NotRequired[float]      # label smoothing: targets smooth and 1 - smooth
    slakh: NotRequired[float]       # sampling weight of Slakh2100 (prep_slakh.py), 0 without it
    lr: NotRequired[float]


class Net(nn.Module):
    def __init__(self, cfg: Cfg, mu: F32, sd: F32) -> None:
        super().__init__()
        self.ctx = cfg['ctx']
        nin, hid, gru = NIN[cfg['input']], cfg['hidden'], cfg['gru']
        self.register_buffer('mu', torch.tensor(mu, dtype=torch.float32))
        self.register_buffer('sd', torch.tensor(sd, dtype=torch.float32))
        self.fc1 = nn.Linear(nin * self.ctx, hid)
        self.gru = nn.GRU(hid, gru, num_layers=cfg['layers'], batch_first=True) if gru else None
        self.fc2 = nn.Linear(hid, hid) if not gru else None
        self.out = nn.Linear(gru if gru else hid, 12)

    def forward(self, X: torch.Tensor) -> torch.Tensor:
        """(batch, hops, inputs) -> (batch, hops, 12) logits"""
        X = torch.cat([X[..., :-1], X[..., -1:].clamp(-100, 0)], -1)
        X = (X - self.get_buffer('mu')) / self.get_buffer('sd')
        if self.ctx > 1:  # causal: hop t sees t - ctx + 1 .. t, zeros before the start
            pad = torch.zeros(X.shape[0], self.ctx - 1, X.shape[2], device=X.device)
            Xp = torch.cat([pad, X], 1)
            X = torch.cat([Xp[:, k:k + X.shape[1]] for k in range(self.ctx)], -1)
        h = torch.relu(self.fc1(X))
        if self.gru is not None:
            h, _ = self.gru(h)
        elif self.fc2 is not None:
            h = torch.relu(self.fc2(h))
        return self.out(h)


def as_cfg(raw: Mapping[str, object]) -> Cfg:
    """a checkpoint's config as train_nn.py writes it today: the first networks, all on the bands, named no input, and
    the research runs named it, the label smoothing and the Slakh set in their own words"""
    c = dict(raw)
    if 'input' not in c:
        assert c.get('kind', 'full') == 'full' and c.get('xf', 'full') == 'full', 'an input train_nn.py no longer has'
        c['input'] = {'b24': 'bands', 'lin': 'lin'}[str(c.get('rep', 'b24'))]
    if c.get('loss') == 'ls':
        c['smooth'] = 0.05
    c.setdefault('layers', 1)
    c.setdefault('T', 96)
    return cast(Cfg, {k: v for k, v in c.items() if k in Cfg.__annotations__})


def load(path: str) -> tuple[Net, Cfg]:
    """a network train_nn.py saved, ready to run, and its config"""
    ck = torch.load(path, map_location='cpu', weights_only=False)
    cfg, state = as_cfg(ck['cfg']), ck['state']
    net = Net(cfg, state['mu'].numpy(), state['sd'].numpy())
    net.load_state_dict(state)
    net.eval()
    return net, cfg


def macs(cfg: Cfg) -> int:
    """multiply-accumulates a hop"""
    nin, hid, gru = NIN[cfg['input']], cfg['hidden'], cfg['gru']
    m = nin * cfg['ctx'] * hid + 12 * (gru or hid)
    if gru:
        return m + 3 * gru * (hid + gru) + (cfg['layers'] - 1) * 6 * gru * gru
    return m + hid * hid
