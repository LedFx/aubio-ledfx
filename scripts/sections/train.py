"""Train the aubio.sections classifier and riser (2026-12-19).

usage: train.py OUTDIR DATA.npz [DATA.npz ...] [--riser-knee K]

Each DATA.npz holds "data", one entry per training sequence, as
features.track_entry() and features.stream_entry() make them from
aubio.sections' own features:

- F (n, nfeat) and y (n,): the per-beat features and labels (0 other,
  1 buildup, 2 drop, 3 breakdown) of the track;
- drops: the beats on which a labelled drop starts;
- prefix (or None): for a stream entry, the same three for the end of
  another track that played first, with no reset in between, as a live
  stream runs one track into the next.

A stream entry is trained on as one sequence, prefix then track, so that
the model learns to recognise a section without having heard the track
start. The model is

- LightGBM, 200 rounds of 15 leaves per class, balanced class weights;
- three GRUs of 64 units (seeds 0, 1 and 2), 60 epochs each;
- the riser: one GRU of 32 units (seed 100) with a single output trained
  as a probability on a ramp from 0 to 1 over the RISER_N beats before
  each labelled drop start.

The section probabilities are the average of the trees and the mean of the
three GRUs. --riser-knee K is the riser GRU's output that aubio.sections
reports as 0.5 (its operating point, chosen on cross-validation: the
lowest level at which the smoothed riser gives at most 0.2 false alarms a
minute); below and above it the output is stretched linearly onto 0 to 0.5
and 0.5 to 1. Writes OUTDIR/lgb.txt,
OUTDIR/gru.npz and OUTDIR/riser.json for export_model.py.
"""
import json
import os
import sys

import numpy as np

LGB_ROUNDS, LGB_LEAVES = 200, 15
GRU_H, GRU_SEEDS, GRU_EPOCHS = 64, (0, 1, 2), 60
RISER_H, RISER_SEED, RISER_N = 32, 100, 32


def sequences(data):
    """(features, labels, riser target) of each entry, prefix first"""
    out = []
    for x in data:
        parts = ([x["prefix"]] if x.get("prefix") is not None else []) + [x]
        F = np.concatenate([p["F"] for p in parts]).astype(np.float32)
        y = np.concatenate([p["y"] for p in parts]).astype(np.int64)
        r = np.zeros(len(y), np.float32)
        off = 0
        for p in parts:
            for kd in p["drops"]:
                kd = int(kd) + off
                a = max(0, kd - RISER_N)
                r[a:kd] = np.maximum(r[a:kd], (np.arange(a, kd) - (kd - RISER_N) + 1) / RISER_N)
            off += len(p["y"])
        out.append((F, y, r))
    return out


def class_weights(Y):
    return len(Y) / (4 * np.bincount(Y, minlength=4))


def fit_lgb(seqs):
    import lightgbm as lgb
    X = np.concatenate([s[0] for s in seqs])
    Y = np.concatenate([s[1] for s in seqs])
    return lgb.LGBMClassifier(n_estimators=LGB_ROUNDS, num_leaves=LGB_LEAVES, learning_rate=0.05 * 200 / LGB_ROUNDS,
                              min_child_samples=50, subsample=0.8, subsample_freq=1, colsample_bytree=0.5,
                              reg_lambda=1.0, verbose=-1, n_jobs=int(os.environ.get("LGB_THREADS", "2"))
                              ).fit(X, Y, sample_weight=class_weights(Y)[Y])


def gru_net(d, h, nout=4):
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


def train_gru(seqs, H, seed, riser=False, EP=GRU_EPOCHS):
    """a class GRU (4 outputs, cross-entropy) or the riser GRU (1 output, on the ramp)"""
    import torch
    import torch.nn as nn
    dev = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    torch.manual_seed(seed)
    rng = np.random.default_rng(seed)
    X = np.concatenate([s[0] for s in seqs])
    mu = X.mean(0)
    sd = X.std(0) + 1e-6
    w = torch.tensor(class_weights(np.concatenate([s[1] for s in seqs])), dtype=torch.float32, device=dev)
    net = gru_net(X.shape[1], H, 1 if riser else 4).to(dev)
    opt = torch.optim.AdamW(net.parameters(), 3e-3, weight_decay=1e-3)
    ts = [(torch.tensor((F - mu) / sd, dtype=torch.float32), torch.tensor(y), torch.tensor(r)) for F, y, r in seqs]
    for ep in range(EP):
        net.train()
        order = rng.permutation(len(ts))
        for b in range(0, len(order), 8):
            bs = [ts[j] for j in order[b:b + 8]]
            L = max(len(x) for x, _, _ in bs)
            xb = torch.zeros(len(bs), L, X.shape[1])
            yb = torch.zeros(len(bs), L, dtype=torch.long)
            rb = torch.zeros(len(bs), L)
            mb = torch.zeros(len(bs), L)
            for k, (x, y, r) in enumerate(bs):
                xb[k, :len(x)] = x + 0.05 * torch.randn_like(x)
                yb[k, :len(y)] = y
                rb[k, :len(r)] = r
                mb[k, :len(y)] = 1
            xb, yb, rb, mb = xb.to(dev), yb.to(dev), rb.to(dev), mb.to(dev)
            out = net(xb)
            if riser:
                loss = nn.functional.binary_cross_entropy_with_logits(out[..., 0].reshape(-1), rb.reshape(-1), reduction="none")
            else:
                lp = torch.log_softmax(out.reshape(-1, 4), -1)
                yv = yb.reshape(-1)
                loss = -w[yv] * lp.gather(1, yv[:, None])[:, 0]
            loss = (loss * mb.reshape(-1)).sum() / mb.sum()
            opt.zero_grad()
            loss.backward()
            nn.utils.clip_grad_norm_(net.parameters(), 1.0)
            opt.step()
    net.eval()
    return net, mu, sd


def gru_out(m, F):
    """a class GRU's softmax, or the riser GRU's sigmoid, at each beat of F"""
    import torch
    net, mu, sd = m
    dev = next(net.parameters()).device
    with torch.no_grad():
        o = net(torch.tensor((F - mu) / sd, dtype=torch.float32, device=dev)[None])[0]
        return (torch.sigmoid(o[:, 0]) if o.shape[1] == 1 else torch.softmax(o, -1)).cpu().numpy()


def train(data, log=lambda *a: print(*a, file=sys.stderr, flush=True)):
    seqs = sequences(data)
    lg = fit_lgb(seqs)
    log("trees done")
    grus = []
    for s in GRU_SEEDS:
        grus.append(train_gru(seqs, GRU_H, s))
        log("GRU", s, "done")
    return lg, grus, train_gru(seqs, RISER_H, RISER_SEED, riser=True)


def predict(model, F):
    """the averaged class probabilities and the riser of one sequence, before smoothing"""
    lg, grus, rg = model
    P = 0.5 * (lg.predict_proba(F) + np.mean([gru_out(g, F) for g in grus], 0))
    return P, gru_out(rg, F)


def save(model, outdir, names, riser_knee):
    lg, grus, rg = model
    os.makedirs(outdir, exist_ok=True)
    lg.booster_.save_model(os.path.join(outdir, "lgb.txt"))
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
    knee = 0.5
    if "--riser-knee" in args:
        i = args.index("--riser-knee")
        knee = float(args[i + 1])
        del args[i:i + 2]
    outdir, srcs = args[0], args[1:]
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import features as fe
    data = []
    for src in srcs:
        data += list(np.load(src, allow_pickle=True)["data"])
    model = train(data)
    save(model, outdir, fe.feature_names(), knee)
    print("trained on", len(data), "sequences,", sum(len(s[1]) for s in sequences(data)), "beats")
