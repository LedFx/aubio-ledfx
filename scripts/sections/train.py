"""Train the aubio.sections classifier and riser (2026-12-21).

usage: train.py OUTDIR DATA.npz [DATA.npz ...] [--pool POOLDIR] [--riser-knee K]

Each DATA.npz holds "data", one entry per training sequence, as
features.track_entry() and features.stream_entry() make them from
aubio.sections' own features, with teacher.py's soft labels added:

- F (n, nfeat) and y (n,): the per-beat features and labels (0 other,
  1 buildup, 2 drop, 3 breakdown) of the track;
- soft (n, 4): the offline teacher's out-of-fold probabilities (teacher.py);
- drops: the beats on which a labelled drop starts;
- prefix (or None): for a stream entry, the same for the end of another
  track that played first, with no reset in between, as a live stream runs
  one track into the next.

POOLDIR (teacher.py --pool) holds unlabelled stream entries, one sequence
each, with the teacher's probabilities as their only labels: F.npy (rows,
nfeat, float16), soft.npy (rows, 4, float16) and index.npy (start, length)
of each sequence, read memory-mapped.

A stream entry is trained on as one sequence, prefix then track, so that
the model learns to recognise a section without having heard the track
start. The model is

- eight GRUs of 64 units (seeds 0 to 7), 60 epochs each, averaged. The loss
  is the class-weighted cross-entropy on the labels (weight 0.5) plus the
  cross-entropy on the teacher's probabilities (weight 0.5) for the
  labelled sequences, and on the teacher's probabilities alone for the
  pool's. Each epoch takes every labelled sequence and 1100 pool sequences
  drawn at random;
- the riser: one GRU of 32 units (seed 100) with a single output trained
  as a probability on a ramp from 0 to 1 over the RISER_N beats before
  each labelled drop start, on the labelled sequences.

All the GRUs scale their inputs alike, by the mean and deviation of the
labelled features. --riser-knee K is the riser GRU's output that
aubio.sections reports as 0.5 (its operating point, chosen on
cross-validation: the lowest level at which the smoothed riser gives at
most 0.2 false alarms a minute); below and above it the output is
stretched linearly onto 0 to 0.5 and 0.5 to 1. Writes OUTDIR/gru.npz and
OUTDIR/riser.json for export_model.py.
"""
from __future__ import annotations

import json
import os
import sys
from collections.abc import Callable, Sequence
from typing import TYPE_CHECKING

import numpy as np
import numpy.typing as npt

F16 = npt.NDArray[np.float16]
F32 = npt.NDArray[np.float32]
F64 = npt.NDArray[np.float64]
I64 = npt.NDArray[np.int64]
if TYPE_CHECKING:
    import torch
    from features import Entry, Part

    # a trained GRU with its input scaling
    GRU = tuple[torch.nn.Module, F32, F32]
# (features, labels, riser target, teacher probabilities or None)
Seq = tuple[F32, I64, F32, F32 | None]

GRU_H, GRU_SEEDS, GRU_EPOCHS = 64, tuple(range(8)), 60
ALPHA = 0.5                     # the labels' share of the loss, the teacher's the rest
POOL_PER_EPOCH = 1100
RISER_H, RISER_SEED, RISER_N = 32, 100, 32


def sequences(data: Sequence[Entry]) -> list[Seq]:
    """(features, labels, riser target, teacher probabilities) of each
    entry, prefix first"""
    out: list[Seq] = []
    for x in data:
        prefix = x.get("prefix")
        parts: list[Part] = [x] if prefix is None else [prefix, x]
        F = np.concatenate([p["F"] for p in parts]).astype(np.float32)
        y = np.concatenate([p["y"] for p in parts]).astype(np.int64)
        soft = np.concatenate([p["soft"] for p in parts]).astype(np.float32) if all("soft" in p for p in parts) else None
        r = np.zeros(len(y), np.float32)
        off = 0
        for p in parts:
            for kd in p["drops"]:
                kd = int(kd) + off
                a = max(0, kd - RISER_N)
                r[a:kd] = np.maximum(r[a:kd], (np.arange(a, kd) - (kd - RISER_N) + 1) / RISER_N)
            off += len(p["y"])
        out.append((F, y, r, soft))
    return out


class Pool:
    """the unlabelled sequences of a pool directory, read memory-mapped"""

    def __init__(self, path: str) -> None:
        self.F: F16 = np.load(os.path.join(path, "F.npy"), mmap_mode="r")
        self.soft: F16 = np.load(os.path.join(path, "soft.npy"), mmap_mode="r")
        self.index: I64 = np.load(os.path.join(path, "index.npy"))

    def __len__(self) -> int:
        return len(self.index)

    def get(self, i: int) -> tuple[F32, F32]:
        a, n = (int(v) for v in self.index[i])
        return np.asarray(self.F[a:a + n], np.float32), np.asarray(self.soft[a:a + n], np.float32)


def class_weights(Y: I64) -> F64:
    return len(Y) / (4 * np.bincount(Y, minlength=4))


def scaling(seqs: Sequence[Seq]) -> tuple[F32, F32]:
    X = np.concatenate([s[0] for s in seqs])
    return X.mean(0), X.std(0) + 1e-6


def gru_net(d: int, h: int, nout: int = 4):
    import torch.nn as nn

    class GRUNet(nn.Module):
        def __init__(s):
            super().__init__()
            s.inp = nn.Linear(d, h)
            s.gru = nn.GRU(h, h, num_layers=1, batch_first=True)
            s.out = nn.Linear(h, nout)
            s.drop = nn.Dropout(0.2)

        def forward(s, x):
            z = s.inp(s.drop(x)).tanh()
            y, _ = s.gru(z)
            return s.out(s.drop(y))
    return GRUNet()


def train_classes(seqs: Sequence[Seq], pool: Pool | None, H: int, seed: int, EP: int = GRU_EPOCHS) -> GRU:
    """a class GRU on the labels and the teacher's probabilities (and the
    pool's, when there is one)"""
    import torch
    import torch.nn as nn
    dev = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    torch.manual_seed(seed)
    rng = np.random.default_rng(seed)
    mu, sd = scaling(seqs)
    w = torch.tensor(class_weights(np.concatenate([s[1] for s in seqs])), dtype=torch.float32, device=dev)
    net = gru_net(len(mu), H, 4).to(dev)
    npool = min(len(pool), POOL_PER_EPOCH) if pool is not None else 0
    nb = (len(seqs) + npool + 7) // 8
    opt = torch.optim.AdamW(net.parameters(), 3e-3, weight_decay=1e-3)
    sched = torch.optim.lr_scheduler.OneCycleLR(opt, max_lr=3e-3, total_steps=EP * nb + 10, pct_start=0.15)
    for ep in range(EP):
        net.train()
        items = [("L", i) for i in range(len(seqs))]
        if pool is not None and npool:
            items += [("P", int(i)) for i in rng.choice(len(pool), npool, replace=False)]
        order = rng.permutation(len(items))
        for b in range(0, len(order), 8):
            bl = []
            for j in order[b:b + 8]:
                kind, i = items[j]
                if kind == "L":
                    F, y, _, soft = seqs[i]
                    n = len(y)
                    if soft is None:
                        bl.append(((F - mu) / sd, y, np.zeros((n, 4), np.float32), np.ones(n, np.float32), np.zeros(n, np.float32)))
                    else:
                        bl.append(((F - mu) / sd, y, soft, np.full(n, ALPHA, np.float32), np.full(n, 1 - ALPHA, np.float32)))
                else:
                    assert pool is not None
                    F, soft = pool.get(i)
                    n = len(F)
                    bl.append(((F - mu) / sd, np.zeros(n, np.int64), soft, np.zeros(n, np.float32), np.ones(n, np.float32)))
            L = max(len(q[1]) for q in bl)
            k = len(bl)
            xb = np.zeros((k, L, len(mu)), np.float32)
            yb = np.zeros((k, L), np.int64)
            pb = np.zeros((k, L, 4), np.float32)
            whb = np.zeros((k, L), np.float32)
            wsb = np.zeros((k, L), np.float32)
            for q, (x, y, so, wh, ws) in enumerate(bl):
                n = len(y)
                xb[q, :n], yb[q, :n], pb[q, :n], whb[q, :n], wsb[q, :n] = x, y, so, wh, ws
            xt = torch.from_numpy(xb).to(dev)
            xt = xt + 0.05 * torch.randn_like(xt)
            yt, pt = torch.from_numpy(yb).to(dev), torch.from_numpy(pb).to(dev)
            wht, wst = torch.from_numpy(whb).to(dev), torch.from_numpy(wsb).to(dev)
            lp = torch.log_softmax(net(xt), -1)
            lh = -w[yt] * lp.gather(2, yt[..., None])[..., 0]
            ls = -(pt * lp).sum(-1) * (pt * w).sum(-1)
            loss = ((lh * wht).sum() + (ls * wst).sum()) / (wht + wst).sum().clamp_min(1.0)
            opt.zero_grad()
            loss.backward()
            nn.utils.clip_grad_norm_(net.parameters(), 1.0)
            opt.step()
            sched.step()
    net.eval()
    return net, mu, sd


def train_riser(seqs: Sequence[Seq], H: int = RISER_H, seed: int = RISER_SEED, EP: int = GRU_EPOCHS) -> GRU:
    """the riser GRU: one output, on the ramp before each drop start"""
    import torch
    import torch.nn as nn
    dev = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    torch.manual_seed(seed)
    rng = np.random.default_rng(seed)
    mu, sd = scaling(seqs)
    net = gru_net(len(mu), H, 1).to(dev)
    opt = torch.optim.AdamW(net.parameters(), 3e-3, weight_decay=1e-3)
    ts = [(torch.tensor((F - mu) / sd, dtype=torch.float32), torch.tensor(r)) for F, _, r, _ in seqs]
    for ep in range(EP):
        net.train()
        order = rng.permutation(len(ts))
        for b in range(0, len(order), 8):
            bs = [ts[j] for j in order[b:b + 8]]
            L = max(len(x) for x, _ in bs)
            xb = torch.zeros(len(bs), L, len(mu))
            rb = torch.zeros(len(bs), L)
            mb = torch.zeros(len(bs), L)
            for k, (x, r) in enumerate(bs):
                xb[k, :len(x)] = x + 0.05 * torch.randn_like(x)
                rb[k, :len(r)] = r
                mb[k, :len(r)] = 1
            xb, rb, mb = xb.to(dev), rb.to(dev), mb.to(dev)
            out = net(xb)
            loss = nn.functional.binary_cross_entropy_with_logits(out[..., 0].reshape(-1), rb.reshape(-1), reduction="none")
            loss = (loss * mb.reshape(-1)).sum() / mb.sum()
            opt.zero_grad()
            loss.backward()
            nn.utils.clip_grad_norm_(net.parameters(), 1.0)
            opt.step()
    net.eval()
    return net, mu, sd


def gru_out(m: GRU, F: npt.ArrayLike) -> F32:
    """a class GRU's softmax, or the riser GRU's sigmoid, at each beat of F"""
    import torch
    net, mu, sd = m
    dev = next(net.parameters()).device
    with torch.no_grad():
        o = net(torch.tensor((np.asarray(F) - mu) / sd, dtype=torch.float32, device=dev)[None])[0]
        return (torch.sigmoid(o[:, 0]) if o.shape[1] == 1 else torch.softmax(o, -1)).cpu().numpy()


def log_err(*a: object) -> None:
    print(*a, file=sys.stderr, flush=True)


def train(data: Sequence[Entry], pool: Pool | None = None,
          log: Callable[..., None] = log_err) -> tuple[list[GRU], GRU]:
    seqs = sequences(data)
    grus = []
    for s in GRU_SEEDS:
        grus.append(train_classes(seqs, pool, GRU_H, s))
        log("GRU", s, "done")
    return grus, train_riser(seqs)


def predict(model: tuple[list[GRU], GRU], F: npt.ArrayLike) -> tuple[F32, F32]:
    """the averaged class probabilities and the riser of one sequence, before smoothing"""
    grus, rg = model
    return np.asarray(np.mean([gru_out(g, F) for g in grus], 0), np.float32), gru_out(rg, F)


def save(model: tuple[list[GRU], GRU], outdir: str, names: Sequence[str], riser_knee: float) -> None:
    grus, rg = model
    os.makedirs(outdir, exist_ok=True)
    arr = {"names": np.array(names)}
    for k, (net, mu, sd) in enumerate(grus):
        arr[f"mu{k}"] = mu
        arr[f"sd{k}"] = sd
        for nm, v in net.state_dict().items():
            arr[f"g{k}.{nm}"] = v.detach().cpu().numpy()
    net, mu, sd = rg
    arr["rmu"], arr["rsd"] = mu, sd
    for nm, v in net.state_dict().items():
        arr[f"r.{nm}"] = v.detach().cpu().numpy()
    np.savez(os.path.join(outdir, "gru.npz"), **arr)
    json.dump({"knee": riser_knee, "n": RISER_N}, open(os.path.join(outdir, "riser.json"), "w"))


if __name__ == "__main__":
    args = sys.argv[1:]
    knee, pooldir = 0.5, None
    if "--riser-knee" in args:
        i = args.index("--riser-knee")
        knee = float(args[i + 1])
        del args[i:i + 2]
    if "--pool" in args:
        i = args.index("--pool")
        pooldir = args[i + 1]
        del args[i:i + 2]
    outdir, srcs = args[0], args[1:]
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import features as fe
    data = []
    for src in srcs:
        data += list(np.load(src, allow_pickle=True)["data"])
    model = train(data, Pool(pooldir) if pooldir else None)
    save(model, outdir, fe.feature_names(), knee)
    print("trained on", len(data), "sequences,", sum(len(s[1]) for s in sequences(data)), "beats")
