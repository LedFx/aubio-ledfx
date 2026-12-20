import sys, json, csv, numpy as np, soundfile as sf
import os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from data import *
import mir_eval
D = os.environ['RWC_DIR']
for split, ids in [('validation', range(1, 13)), ('test', range(13, 41))]:
    names: list[str] = []
    audios: list[I16] = []
    notes: list[F64] = []
    for i in ids:
        n = f'RWC_P{i:03d}'
        meta = json.load(open(f'{D}/{n}.json'))
        x, sr = sf.read(f'{D}/{n}.wav', dtype='float32')
        x = to_mono_44k(x, sr)
        L = len(x) / SR
        st = meta['start'] if abs(L - meta['length']) < 1 else 0.0
        rows = list(csv.DictReader(open(f'{D}/{n}.chords.csv'), delimiter=';'))
        nn: list[tuple[float, float, int]] = []
        for r in rows:
            a, b = float(r['t_start']) - st, float(r['t_end']) - st
            if b <= 0 or a >= L: continue
            a, b = max(a, 0), min(b, L)
            lab = r['chord']
            if lab == 'X':
                nn.append((a, b, -1)); continue
            root, bitmap, bass = mir_eval.chord.encode(lab)
            if root < 0: continue  # N: nothing
            for k in range(12):
                if bitmap[k]: nn.append((a, b, 60 + (root + k) % 12))
            nn.append((a, b, 48 + (root + bass) % 12))
        names.append(n); audios.append(to_i16(x)); notes.append(np.array(nn).reshape(-1, 3))
        print(n, f'{L:.1f}s start {st}', len(nn), flush=True)
    save_split('rwcpop', split, names, audios, notes, extra=dict(
        licence='RWC Music Database (Popular), audio from Zenodo record 18656623; chord annotations from rwc-music/rwc-annotations; research use. Chord tones (and the bass) stand in for the notes: an approximation, melody and passing notes are not in it.',
        note='excerpts of 60 s from 20 s, as for the chroma PR (#142): P001-P012 validation, P013-P040 test'))
