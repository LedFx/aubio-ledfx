import sys, os, json, numpy as np, torch, aubio
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
os.environ.setdefault('NN_TRAIN', 'guitarset')
from harness import *
import model as tn
ck = torch.load(sys.argv[1], weights_only=False); c = ck['cfg']
net = tn.Net(c['kind'], c['ctx'], c['hidden'], c['gru'], ck['state']['mu'].numpy(), ck['state']['sd'].numpy()); net.load_state_dict(ck['state']); net.eval()
tracks, _ = load_split(sys.argv[2], 'validation')
worst = 0
for tr in tracks[:3]:
    for setting in ['30k', '44k']:
        x, n = track_audio(tr, setting); n = min(n, 3000); S = spectra(x, n, setting)
        X = nf_features(S, setting)
        with torch.no_grad(): ref = torch.sigmoid(net(torch.from_numpy(X)[None].double().float()))[0].numpy()
        sr, hop, win = SETTINGS[setting]
        nf = aubio.notefinder(win, sr); nf.set_frontend('nn')
        got = np.zeros_like(ref)
        for h, cv in enumerate(cvec_iter(S)):
            nf(cv); got[h] = nf.get_activations()
        d = np.abs(got - ref).max(); worst = max(worst, d)
        print(tr['name'], setting, 'max |C - torch|', d)
print('WORST', worst)
