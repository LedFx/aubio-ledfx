import sys, tarfile, io, yaml, numpy as np, soundfile as sf
import os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from data import RAW as DATA_RAW, FEAT as DATA_FEAT, WORK as DATA_WORK  # noqa: E402,F401
from data import *
R = os.path.join(DATA_RAW, 'babyslakh_16k.tar.gz')
files: dict[str, bytes] = {}
with tarfile.open(R, 'r:gz') as tf:
    for m in tf:
        if m.isfile() and (m.name.endswith('mix.wav') or m.name.endswith('metadata.yaml') or '/MIDI/' in m.name):
            files[m.name] = extract(tf, m)
tracks = sorted({n.split('/')[-2] for n in files if n.endswith('mix.wav')})
names: list[str] = []
audios: list[I16] = []
notes: list[F64] = []
for t in tracks:
    base = [n for n in files if n.endswith(t + '/mix.wav')][0][:-len('mix.wav')]
    meta = yaml.safe_load(files[base + 'metadata.yaml'])
    parts: list[F64] = []
    for s, v in meta['stems'].items():
        if v.get('is_drum'): continue  # BabySlakh's midi_saved/audio_rendered flags are False even for stems it ships; use the files
        k = base + f'MIDI/{s}.mid'
        if k in files: parts.append(midi_notes(files[k], pedal=False))
    nn = np.concatenate(parts) if parts else np.zeros((0, 3))
    x, sr = sf.read(io.BytesIO(files[base + 'mix.wav']), dtype='float32')
    names.append(t); audios.append(to_i16(to_mono_44k(x, sr))); notes.append(nn)
    print(t, len(nn), flush=True)
save_split('babyslakh', 'test', names, audios, notes, extra=dict(licence='CC BY 4.0 (BabySlakh, Manilow et al. 2019, Zenodo 4603870)',
    note='SYNTHETIC (rendered from MIDI), 16 kHz audio upsampled; drums left out of the labels; reported separately, never deciding'))
