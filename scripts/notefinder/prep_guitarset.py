import sys, json, zipfile, io, numpy as np, soundfile as sf
import os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from data import RAW as DATA_RAW, FEAT as DATA_FEAT, WORK as DATA_WORK  # noqa: E402,F401
from data import *
R = DATA_RAW
za = zipfile.ZipFile(f'{R}/annotation.zip'); zw = zipfile.ZipFile(f'{R}/audio_mono-mic.zip')
wavs = {n.split('/')[-1].replace('_mic.wav', ''): n for n in zw.namelist() if n.endswith('_mic.wav')}
jams = {n.split('/')[-1][:-5]: n for n in za.namelist() if n.endswith('.jams')}
splits = {'train': ['00', '01', '02', '03'], 'validation': ['04'], 'test': ['05']}
for split, players in splits.items():
    names: list[str] = []
    audios: list[I16] = []
    notes: list[F64] = []
    for k in sorted(jams):
        if k[:2] not in players or k not in wavs: continue
        j = json.loads(za.read(jams[k]))
        nn: list[tuple[float, float, float]] = []
        for a in j['annotations']:
            if a['namespace'] != 'note_midi': continue
            d = a['data']
            if isinstance(d, dict):
                rows = zip(d['time'], d['duration'], d['value'])
            else:
                rows = ((r['time'], r['duration'], r['value']) for r in d)
            for t, du, v in rows: nn.append((t, t + du, v))
        x, sr = sf.read(io.BytesIO(zw.read(wavs[k])), dtype='float32')
        names.append(k); audios.append(to_i16(to_mono_44k(x, sr))); notes.append(np.array(nn).reshape(-1, 3))
    save_split('guitarset', split, names, audios, notes, extra=dict(
        licence='CC BY 4.0 (GuitarSet, Xi et al. ISMIR 2018, Zenodo 3371780)', note='mono-mic audio; split by player: 00-03 train, 04 validation, 05 test'))
    print(split, len(names), flush=True)
