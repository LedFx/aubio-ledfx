"""MAESTRO v3.0.0 (CC BY-NC-SA 4.0) splits: the official train, validation and test
lists; 80, 20 and 30 recordings drawn with seed 20261220, one excerpt of 300,
120 and 120 s from each, labels extended by the sustain pedal. Reads single
members of the remote zip (zipfile checks their CRC)."""
import csv
import io
import os
import random
import sys
from concurrent.futures import ThreadPoolExecutor

import numpy as np
import soundfile as sf

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from data import SR, F64, I16, midi_notes, remote_zip, save_split, to_i16, to_mono_44k  # noqa: E402

URL = 'https://storage.googleapis.com/magentadata/datasets/maestro/v3.0.0/maestro-v3.0.0.zip'
rows = list(csv.DictReader(io.StringIO(remote_zip(URL).read('maestro-v3.0.0/maestro-v3.0.0.csv').decode())))
rng = random.Random(20261220)
plan = {'train': (80, 300.), 'validation': (20, 120.), 'test': (30, 120.)}
for split, (n, dur) in plan.items():
    cand = [r for r in rows if r['split'] == split]
    rng.shuffle(cand)
    pick = cand[:n]

    def one(r: dict[str, str], dur: float = dur, split: str = split) -> tuple[str, I16, F64, dict[str, object]]:
        z = remote_zip(URL)  # one per thread
        a = z.read('maestro-v3.0.0/' + r['audio_filename'])
        m = z.read('maestro-v3.0.0/' + r['midi_filename'])
        x, sr = sf.read(io.BytesIO(a), dtype='float32')
        x = to_mono_44k(x, sr)
        notes = midi_notes(m, pedal=True)
        L = len(x) / SR
        rs = random.Random(r['audio_filename'])
        st = 0.0 if L <= dur else rs.uniform(0, L - dur)
        x = x[int(st * SR):int((st + dur) * SR)]
        nn = notes.copy()
        nn[:, :2] -= st
        nn = nn[(nn[:, 1] > 0) & (nn[:, 0] < len(x) / SR)]
        nn[:, 0] = np.maximum(nn[:, 0], 0)
        print(split, r['audio_filename'], f'{st:.1f}', len(nn), flush=True)
        return r['audio_filename'], to_i16(x), nn, dict(composer=r['canonical_composer'], title=r['canonical_title'],
                                                       start=st, year=r['year'])
    with ThreadPoolExecutor(6) as ex:
        res = list(ex.map(one, pick))
    save_split('maestro', split, [r[0] for r in res], [r[1] for r in res], [r[2] for r in res],
               extra=dict(licence='CC BY-NC-SA 4.0 (MAESTRO v3.0.0, Hawthorne et al. ICLR 2019)', source=URL,
                          tracks=[r[3] for r in res]))
    print('saved', split, flush=True)
