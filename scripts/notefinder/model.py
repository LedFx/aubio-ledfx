import numpy as np, torch, torch.nn as nn
NB = 168
def fold_np(X):
    return X[:, :NB].reshape(len(X), 7, 24).mean(1)

class Net(nn.Module):
    def __init__(self, kind, ctx, hidden, gru, mu, sd):
        super().__init__()
        self.kind, self.ctx = kind, ctx
        nin = (24 if kind == 'fold' else NB) + 1
        self.register_buffer('mu', torch.tensor(mu, dtype=torch.float32)); self.register_buffer('sd', torch.tensor(sd, dtype=torch.float32))
        self.fc1 = nn.Linear(nin * ctx, hidden)
        self.gru = nn.GRU(hidden, gru, batch_first=True) if gru else None
        self.fc2 = nn.Linear(hidden, hidden) if not gru else None
        self.out = nn.Linear(gru if gru else hidden, 12)
    def prep(self, X):  # X: (B,T,169) raw
        if self.kind == 'fold':
            X = torch.cat([X[..., :NB].reshape(*X.shape[:2], 7, 24).mean(2), X[..., NB:]], -1)
        X = X.clone(); X[..., -1] = X[..., -1].clamp(-100, 0)
        return (X - self.mu) / self.sd
    def forward(self, X):
        X = self.prep(X)
        if self.ctx > 1:  # causal stack: frame t sees t-ctx+1..t, zeros before the start
            pad = torch.zeros(X.shape[0], self.ctx - 1, X.shape[2])
            Xp = torch.cat([pad, X], 1)
            X = torch.cat([Xp[:, k:k + X.shape[1]] for k in range(self.ctx)], -1)
        h = torch.relu(self.fc1(X))
        if self.gru is not None: h, _ = self.gru(h)
        else: h = torch.relu(self.fc2(h))
        return self.out(h)

