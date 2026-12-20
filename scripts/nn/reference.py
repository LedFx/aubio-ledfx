"""The layers of src/nn/nn.c in numpy float32, for the parity fixtures (2026-12-20).

A recurrent model's expected outputs in a fixture come from here, from its
trained weights, and the C test checks the C build against them. The
layers are those of PyTorch (nn.Linear, nn.GRU with gates r, z, n).
"""
from collections.abc import Callable, Mapping
from typing import NamedTuple

import numpy as np
import numpy.typing as npt

F32 = npt.NDArray[np.float32]
F64 = npt.NDArray[np.float64]


class Dense(NamedTuple):
    """y = w x + b (PyTorch nn.Linear)"""
    w: F32
    b: F32


class Gru(NamedTuple):
    """one GRU layer (PyTorch nn.GRU, its _l0 weights)"""
    wih: F32
    whh: F32
    bih: F32
    bhh: F32


def dense(state: Mapping[str, F32], name: str) -> Dense:
    """the nn.Linear called name in a PyTorch state dict"""
    return Dense(state[f"{name}.weight"], state[f"{name}.bias"])


def gru(state: Mapping[str, F32], name: str) -> Gru:
    """the first layer of the nn.GRU called name in a PyTorch state dict"""
    return Gru(*(state[f"{name}.{k}_l0"] for k in ("weight_ih", "weight_hh", "bias_ih", "bias_hh")))


def sigmoid(x: F32) -> F32:
    f32 = np.float32
    return f32(1) / (f32(1) + np.exp(-x))


def gru_step(g: Gru, x: F32, h: F32) -> F32:
    """one step of a GRU: its new state from the input x and the state h"""
    H = len(h)
    gi = g.wih @ x + g.bih
    gh = g.whh @ h + g.bhh
    r = sigmoid(gi[:H] + gh[:H])
    u = sigmoid(gi[H:2 * H] + gh[H:2 * H])
    n = np.tanh(gi[2 * H:] + r * gh[2 * H:])
    return ((1 - u) * n + u * h).astype(np.float32)


def gru_net(F: npt.ArrayLike, mu: F32, sd: F32, first: Dense, act: Callable[[F32], F32], g: Gru,
            out: Dense) -> F64:
    """a dense layer through act, a GRU and a dense output layer, run over the
    rows of F scaled by (x - mu) / sd: the output layer at each row"""
    f32 = np.float32
    isd = (1.0 / sd).astype(f32)
    h = np.zeros(g.whh.shape[1], f32)
    res = []
    for x in np.asarray(F, f32):
        xn = (x - mu.astype(f32)) * isd
        h = gru_step(g, act(first.w @ xn + first.b), h)
        res.append((out.w @ h + out.b).astype(np.float64))
    return np.array(res)
