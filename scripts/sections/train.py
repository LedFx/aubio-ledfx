"""Train the aubio.sections classifier (2026-12-19).

usage: train.py FEATURES.npz OUTDIR [--drop chflux]

FEATURES.npz holds one entry per track, as written by aubio.sections through
features.beat_features(): the per-beat features F and labels y (0 other,
1 buildup, 2 drop, 3 breakdown). The model is the average of

- LightGBM, 60 rounds of 7 leaves per class, balanced class weights;
- three GRU networks of 32 units (seeds 0, 1 and 2), 60 epochs each.

The hyper-parameters and seeds are those of the research model it ports
("base_avg_s"). Writes OUTDIR/lgb.txt and OUTDIR/gru.npz for export_model.py.
"""
import os
import sys

import numpy as np


def cw(Y):
    w = len(Y) / (4 * np.bincount(Y, minlength=4))
    return w[Y]


def fit_lgb(data, tr, NT=60, NL=7):
    import lightgbm as lgb
    X = np.concatenate([data[i]["F"] for i in tr])
    Y = np.concatenate([data[i]["y"] for i in tr])
    return lgb.LGBMClassifier(n_estimators=NT, num_leaves=NL, learning_rate=0.05 * 200 / NT, min_child_samples=50,
                              subsample=0.8, subsample_freq=1, colsample_bytree=0.5, reg_lambda=1.0, verbose=-1,
                              n_jobs=2).fit(X, Y, sample_weight=cw(Y))


def gru_net(d, h):
    import torch.nn as nn
    import torch

    class GRUNet(nn.Module):
        def __init__(s, d, h, layers=1):
            super().__init__()
            s.inp = nn.Linear(d, h)
            s.gru = nn.GRU(h, h, num_layers=layers, batch_first=True)
            s.out = nn.Linear(h, 4)
            s.drop = nn.Dropout(0.2)

        def forward(s, x):
            z = torch.tanh(s.inp(s.drop(x)))
            y, _ = s.gru(z)
            return s.out(s.drop(y))
    return GRUNet(d, h)


def train_gru(data, tr, H=32, EP=60, seed=0):
    import torch
    import torch.nn as nn
    dev = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    torch.manual_seed(seed)
    rng = np.random.default_rng(seed)
    X = np.concatenate([data[i]["F"] for i in tr])
    mu = X.mean(0)
    sd = X.std(0) + 1e-6
    Y = np.concatenate([data[i]["y"] for i in tr])
    w = len(Y) / (4 * np.bincount(Y, minlength=4))
    net = gru_net(X.shape[1], H).to(dev)
    opt = torch.optim.AdamW(net.parameters(), 3e-3, weight_decay=1e-3)
    ce = nn.CrossEntropyLoss(weight=torch.tensor(w, dtype=torch.float32, device=dev), reduction="none")
    seqs = [(torch.tensor((data[i]["F"] - mu) / sd, dtype=torch.float32), torch.tensor(data[i]["y"])) for i in tr]
    for ep in range(EP):
        net.train()
        order = rng.permutation(len(seqs))
        for b in range(0, len(order), 8):
            bs = [seqs[j] for j in order[b:b + 8]]
            L = max(len(x) for x, _ in bs)
            xb = torch.zeros(len(bs), L, X.shape[1])
            yb = torch.zeros(len(bs), L, dtype=torch.long)
            mb = torch.zeros(len(bs), L)
            for k, (x, y) in enumerate(bs):
                xb[k, :len(x)] = x + 0.05 * torch.randn_like(x)
                yb[k, :len(y)] = y
                mb[k, :len(y)] = 1
            xb, yb, mb = xb.to(dev), yb.to(dev), mb.to(dev)
            out = net(xb)
            l_hard = ce(out.reshape(-1, 4), yb.reshape(-1))
            loss = (l_hard * mb.reshape(-1)).sum() / mb.sum()
            opt.zero_grad()
            loss.backward()
            nn.utils.clip_grad_norm_(net.parameters(), 1.0)
            opt.step()
    net.eval()
    return net, mu, sd


def gru_probs(m, F):
    """softmax outputs of one trained GRU over one track's features"""
    import torch
    net, mu, sd = m
    dev = next(net.parameters()).device
    with torch.no_grad():
        x = torch.tensor((F - mu) / sd, dtype=torch.float32, device=dev)[None]
        return torch.softmax(net(x)[0], -1).cpu().numpy()


def train(data, tr, seeds=(0, 1, 2)):
    return fit_lgb(data, tr), [train_gru(data, tr, seed=s) for s in seeds]


def predict(model, F):
    """the averaged class probabilities of one track, before smoothing"""
    lg, grus = model
    return 0.5 * (lg.predict_proba(F) + np.mean([gru_probs(g, F) for g in grus], 0))


def save(model, outdir, names):
    lg, grus = model
    os.makedirs(outdir, exist_ok=True)
    lg.booster_.save_model(os.path.join(outdir, "lgb.txt"))
    arr = {"names": np.array(names)}
    for k, (net, mu, sd) in enumerate(grus):
        arr[f"mu{k}"] = mu
        arr[f"sd{k}"] = sd
        for nm, v in net.state_dict().items():
            arr[f"g{k}.{nm}"] = v.detach().cpu().numpy()
    np.savez(os.path.join(outdir, "gru.npz"), **arr)


if __name__ == "__main__":
    src, outdir = sys.argv[1], sys.argv[2]
    drop = sys.argv[sys.argv.index("--drop") + 1].split(",") if "--drop" in sys.argv else []
    z = np.load(src, allow_pickle=True)
    data, names = list(z["data"]), list(z["names"])
    keep = [j for j, nm in enumerate(names) if nm.split("_")[0] not in drop]
    data = [dict(x, F=x["F"][:, keep]) for x in data]
    names = [names[j] for j in keep]
    model = train(data, list(range(len(data))))
    save(model, outdir, names)
    print("trained on", len(data), "tracks,", sum(len(x["y"]) for x in data), "beats,", len(names), "features")
