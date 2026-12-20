"""The pitch-class network, in PyTorch (src/notes/notefinder.c runs the exported one)."""
from typing import NotRequired, TypedDict

import numpy as np
import numpy.typing as npt
import torch
import torch.nn as nn

NB = 168


class Cfg(TypedDict):
    """one network to train: 'kind' is 'full' (the 168 bands) or 'fold' (24 folded bands); gru 0 for an MLP"""
    name: str
    kind: str
    ctx: int
    hidden: int
    gru: int
    steps: NotRequired[int]
    seed: NotRequired[int]
    pe: NotRequired[float]
    lr: NotRequired[float]


def fold_np(X: npt.NDArray[np.float32]) -> npt.NDArray[np.float32]:
    return X[:, :NB].reshape(len(X), 7, 24).mean(1)

class Net(nn.Module):
    def __init__(self, kind: str, ctx: int, hidden: int, gru: int, mu: npt.NDArray[np.float32],
                 sd: npt.NDArray[np.float32]) -> None:
        super().__init__()
        self.kind, self.ctx = kind, ctx
        nin = (24 if kind == 'fold' else NB) + 1
        self.register_buffer('mu', torch.tensor(mu, dtype=torch.float32)); self.register_buffer('sd', torch.tensor(sd, dtype=torch.float32))
        self.fc1 = nn.Linear(nin * ctx, hidden)
        self.gru = nn.GRU(hidden, gru, batch_first=True) if gru else None
        self.fc2 = nn.Linear(hidden, hidden) if not gru else None
        self.out = nn.Linear(gru if gru else hidden, 12)
    def prep(self, X: torch.Tensor) -> torch.Tensor:  # X: (B,T,169) raw
        if self.kind == 'fold':
            X = torch.cat([X[..., :NB].reshape(*X.shape[:2], 7, 24).mean(2), X[..., NB:]], -1)
        X = X.clone(); X[..., -1] = X[..., -1].clamp(-100, 0)
        return (X - self.mu) / self.sd
    def forward(self, X: torch.Tensor) -> torch.Tensor:
        X = self.prep(X)
        if self.ctx > 1:  # causal stack: frame t sees t-ctx+1..t, zeros before the start
            pad = torch.zeros(X.shape[0], self.ctx - 1, X.shape[2])
            Xp = torch.cat([pad, X], 1)
            X = torch.cat([Xp[:, k:k + X.shape[1]] for k in range(self.ctx)], -1)
        h = torch.relu(self.fc1(X))
        if self.gru is not None: h, _ = self.gru(h)
        elif self.fc2 is not None: h = torch.relu(self.fc2(h))
        return self.out(h)
