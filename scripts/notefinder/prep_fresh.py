"""The fresh test set: recordings no network, threshold or tracker setting was trained or chosen on, for one last
comparison (fresh_scores.py). Four sets, each saved as the split 'test':

- maestro30: MAESTRO v3.0.0 (CC BY-NC-SA 4.0), the 30 recordings of its test split in fresh_maestro.txt (three a
  year, none of them in prep_maestro.py's draw), a 120 s excerpt of each, the sustain pedal holding notes;
- urmp: URMP (CC0, Zenodo 5034983), the mixes of its 44 pieces, with the Notes_*.txt annotations;
- trios: TRIOS (CC BY-NC-SA 2.0 UK, Zenodo 6797837), 5 mixes, with the aligned MIDI of the pitched parts (drums
  sound but have no labels);
- bach10: Bach10 v1.1 (no licence stated; used with the owner's approval for non-commercial work), 10 quartets,
  with the notes of GTNotes.mat.

usage: prep_fresh.py   (the archives unpacked in $NOTEFINDER_DATA/raw/{maestro_test30,urmp,trios,bach10})
"""
import glob
import os
import sys
from collections.abc import Iterator

import numpy as np
import scipy.io as sio
import soundfile as sf

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from data import RAW, F64, I16, midi_notes, save_split, to_i16, to_mono_44k  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
EXCERPT = 120.0
DRUMS = ('kick', 'snare', 'ride')
Recording = tuple[str, I16, F64]  # name, 44.1 kHz audio, notes (start_s, end_s, midi)


def audio(path: str, start: float = 0.0, seconds: float | None = None) -> I16:
    rate = sf.info(path).samplerate
    a = int(start * rate)
    x, _ = sf.read(path, start=a, stop=None if seconds is None else a + int(seconds * rate), dtype='float32',
                   always_2d=True)
    return to_i16(to_mono_44k(x, rate))


def read(path: str) -> bytes:
    with open(path, 'rb') as f:
        return f.read()


def maestro() -> Iterator[Recording]:
    rng = np.random.default_rng(20261220)
    with open(f'{HERE}/fresh_maestro.txt') as f:
        names = f.read().split()
    for name in names:
        path = f'{RAW}/maestro_test30/{name}'
        start = float(rng.uniform(0, max(sf.info(path).duration - EXCERPT, 0)))
        n = midi_notes(read(path[:-4] + '.midi'), pedal=True)
        n = n[(n[:, 1] > start) & (n[:, 0] < start + EXCERPT)].copy()
        n[:, :2] = np.clip(n[:, :2] - start, 0, EXCERPT)
        yield name, audio(path, start, EXCERPT), n


def urmp() -> Iterator[Recording]:
    for mix in sorted(glob.glob(f'{RAW}/urmp/**/AuMix_*.wav', recursive=True)):
        d = os.path.dirname(mix)
        parts = [np.loadtxt(f, ndmin=2) for f in sorted(glob.glob(f'{d}/Notes_*.txt'))]  # onset, Hz, duration
        n = np.concatenate(parts)
        yield os.path.basename(d), audio(mix), np.stack(
            [n[:, 0], n[:, 0] + n[:, 2], 69 + 12 * np.log2(n[:, 1] / 440.0)], 1)


def trios() -> Iterator[Recording]:
    for mix in sorted(glob.glob(f'{RAW}/trios/**/mix.wav', recursive=True)):
        d = os.path.dirname(mix)
        midi = [m for m in sorted(glob.glob(f'{glob.escape(d)}/*.mid')) if os.path.basename(m)[:-4] not in DRUMS]
        yield os.path.basename(d), audio(mix), np.concatenate([midi_notes(read(m)) for m in midi])


def bach10() -> Iterator[Recording]:
    for mat in sorted(glob.glob(f'{RAW}/bach10/**/*-GTNotes.mat', recursive=True)):
        name = os.path.basename(mat)[:-len('-GTNotes.mat')]
        rows: list[tuple[float, float, float]] = []
        for voice in sio.loadmat(mat)['GTNotes'][:, 0]:
            for frames, pitch in voice[:, 0]:  # 46 ms frames every 10 ms, counted from 1
                t = (frames - 1) * 0.01 + 0.023
                rows.append((float(t.min()), float(t.max()) + 0.01, float(np.median(pitch))))
        yield name, audio(f'{os.path.dirname(mat)}/{name}.wav'), np.array(rows)


for ds, recordings in (('maestro30', maestro()), ('urmp', urmp()), ('trios', trios()), ('bach10', bach10())):
    names, audios, notes = [list(v) for v in zip(*recordings)]
    save_split(ds, 'test', names, audios, notes)
    print(ds, len(names), 'recordings', round(sum(len(a) for a in audios) / 44100 / 60, 1), 'min', flush=True)
