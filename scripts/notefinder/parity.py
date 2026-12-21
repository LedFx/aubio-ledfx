"""The compiled network against PyTorch on validation recordings: the largest difference of any activation. PyTorch
runs in double precision, so that the difference is C's rounding alone (its float32 differs by as much again).

usage: parity.py CHECKPOINT SET   (aubio built with that checkpoint's header, export_nn.py)
"""
import sys, os, numpy as np, torch, aubio
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from harness import *
from model import load
net, c = load(sys.argv[1])
net = net.double()
tracks, _ = load_split(sys.argv[2], 'validation')
worst = 0
for tr in tracks[:3]:
    for setting in ['30k', '44k']:
        x, n = track_audio(tr, setting); n = min(n, 3000); S = spectra(x, n, setting)
        X = net_inputs(S, setting, c['input'])
        with torch.no_grad(): ref = torch.sigmoid(net(torch.from_numpy(X.astype(np.float64))[None]))[0].numpy()
        sr, hop, win = SETTINGS[setting]
        nf = aubio.notefinder(win, sr); nf.set_frontend('nn')
        got = np.zeros_like(ref)
        for h, cv in enumerate(cvec_iter(S)):
            nf(cv); got[h] = nf.get_activations()
        d = np.abs(got - ref).max(); worst = max(worst, d)
        print(tr['name'], setting, 'max |C - torch|', d)
print('WORST', worst)
