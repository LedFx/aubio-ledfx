import sys, tarfile, io, csv, random, numpy as np, soundfile as sf
import os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from data import RAW as DATA_RAW, FEAT as DATA_FEAT, WORK as DATA_WORK  # noqa: E402,F401
from data import *
R = os.path.join(DATA_RAW, 'musicnet.tar.gz')
labels: dict[str, tuple[str, F64]] = {}
with tarfile.open(R, 'r|gz') as tf:
    for m in tf:
        if m.isfile() and m.name.endswith('.csv') and '_labels/' in m.name:
            split = 'test' if 'test_labels' in m.name else 'train'
            tid = m.name.split('/')[-1][:-4]
            rows = list(csv.DictReader(io.StringIO(extract(tf, m).decode())))
            labels[tid] = (split, np.array([(int(r['start_time'])/44100., int(r['end_time'])/44100., int(r['note'])) for r in rows]))
print('labels', len(labels), flush=True)
train_ids = sorted(k for k, v in labels.items() if v[0] == 'train')
rng = random.Random(20261220); rng.shuffle(train_ids)
val_ids = set(train_ids[:20])
plan: dict[str, str] = {}
for k, (s, _) in labels.items():
    plan[k] = 'test' if s == 'test' else ('validation' if k in val_ids else 'train')
dur: dict[str, float | None] = {'train': 120., 'validation': 120., 'test': None}
out: dict[str, tuple[list[str], list[I16], list[F64]]] = {s: ([], [], []) for s in dur}
with tarfile.open(R, 'r|gz') as tf:
    for m in tf:
        if not (m.isfile() and m.name.endswith('.wav')): continue
        tid = m.name.split('/')[-1][:-4]
        if tid not in plan: continue
        split = plan[tid]
        x, sr = sf.read(io.BytesIO(extract(tf, m)), dtype='float32')
        x = to_mono_44k(x, sr); L = len(x) / SR
        d = dur[split]
        st = 0.0 if d is None or L <= d else random.Random(tid).uniform(0, L - d)
        if d is not None: x = x[int(st*SR):int((st+d)*SR)]
        nn = labels[tid][1].copy(); nn[:, :2] -= st
        nn = nn[(nn[:, 1] > 0) & (nn[:, 0] < len(x)/SR)]; nn[:, 0] = np.maximum(nn[:, 0], 0)
        out[split][0].append(tid); out[split][1].append(to_i16(x)); out[split][2].append(nn)
        print(split, tid, f'{L:.0f}s', flush=True)
for s, (n, a, nn) in out.items():
    save_split('musicnet', s, n, a, nn, extra=dict(licence='CC BY 4.0 (MusicNet, Thickstun et al. ICLR 2017, Zenodo 5120004)',
        note='official test split; 20 train recordings held out for validation (120 s excerpts); train 120 s excerpts'))
