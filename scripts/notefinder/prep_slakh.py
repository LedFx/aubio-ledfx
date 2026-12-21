"""Slakh2100-redux (CC BY 4.0, https://zenodo.org/record/4599666) training inputs: synthetic renders of MIDI pop
and rock arrangements, for the variety the recorded sets lack. Training only: nothing synthetic chooses or scores.

usage: prep_slakh.py DIR

DIR holds the train split, as Track* folders or as tar files of them, each track with mix.flac, metadata.yaml and
MIDI/S*.mid (from slakh2100_flac_redux.tar.gz, Zenodo md5 f4b71b6c45ac9b506f59788456b3f0c4). One 60 s excerpt a
track (seed 20261220), its pitched stems' notes (drum stems left out; the sustain pedal extends notes), written
straight as extract.py's files for the set 'slakh', split 'train'.
"""
import glob
import io
import os
import sys
import tarfile
from collections.abc import Iterator

import numpy as np
import numpy.typing as npt
import soundfile as sf
import yaml

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from data import FEAT, SR, F64, Track, midi_notes, to_i16, to_mono_44k  # noqa: E402
from harness import SETTINGS, labels, nf_features, spectra, track_audio  # noqa: E402
from inputs import lin_inputs  # noqa: E402

EXCERPT = 60.0


def read_tracks(root: str) -> Iterator[tuple[str, dict[str, bytes]]]:
    """(track, its files by path under the track) in track order, from folders or tar files"""
    def want(p: str) -> bool:
        return p in ('mix.flac', 'metadata.yaml') or (p.startswith('MIDI/') and p.endswith('.mid'))
    for d in sorted(glob.glob(f'{root}/**/Track*/', recursive=True)):
        files = {os.path.relpath(f, d): f for f in glob.glob(f'{d}/**/*', recursive=True)}
        yield os.path.basename(d.rstrip('/')), {p: open(f, 'rb').read() for p, f in files.items() if want(p)}
    for shard in sorted(glob.glob(f'{root}/*.tar')):
        with tarfile.open(shard) as t:
            by: dict[str, dict[str, tarfile.TarInfo]] = {}
            for m in t.getmembers():
                parts = m.name.split('/')
                i = next(j for j, s in enumerate(parts) if s.startswith('Track'))
                by.setdefault(parts[i], {})['/'.join(parts[i + 1:])] = m
            for name in sorted(by):
                out: dict[str, bytes] = {}
                for p, m in by[name].items():
                    f = t.extractfile(m) if want(p) else None
                    if f is not None:
                        out[p] = f.read()
                yield name, out


def excerpt(files: dict[str, bytes], rng: np.random.Generator) -> Track | None:
    if 'mix.flac' not in files or 'metadata.yaml' not in files:
        return None
    meta = yaml.safe_load(files['metadata.yaml'])
    x, sr = sf.read(io.BytesIO(files['mix.flac']), dtype='float32', always_2d=True)
    start = float(rng.uniform(0, max(len(x) / sr - EXCERPT, 0)))
    x = x[int(start * sr):int((start + EXCERPT) * sr)]
    notes: list[F64] = [np.zeros((0, 3))]
    for stem, info in meta['stems'].items():
        midi = files.get(f'MIDI/{stem}.mid')
        if midi is not None and not info.get('is_drum'):
            notes.append(midi_notes(midi, pedal=True))
    n = np.concatenate(notes)
    n = n[(n[:, 1] > start) & (n[:, 0] < start + EXCERPT)].copy()
    n[:, :2] = np.clip(n[:, :2] - start, 0, EXCERPT)
    return Track(name='', audio=to_i16(to_mono_44k(x, sr)), notes=n)


def main(root: str) -> None:
    rng = np.random.default_rng(20261220)
    os.makedirs(FEAT, exist_ok=True)
    parts: dict[tuple[str, str], list[npt.NDArray[np.float16]]] = {}
    ys: dict[str, list[npt.NDArray[np.uint8]]] = {s: [] for s in ('30k', '44k')}
    offs: dict[str, list[int]] = {s: [0] for s in ('30k', '44k')}
    names: list[str] = []
    for name, files in read_tracks(root):
        tr = excerpt(files, rng)
        if tr is None:
            continue
        names.append(name)
        for s in ys:
            sr, _, win = SETTINGS[s]
            x, n = track_audio(tr, s)
            S = spectra(x, n, s)
            parts.setdefault((s, 'bands'), []).append(nf_features(S, s).astype(np.float16))
            parts.setdefault((s, 'lin'), []).append(lin_inputs(S, sr, win).astype(np.float16))
            ys[s].append(np.packbits(labels(tr, n, s)[0], axis=1))
            offs[s].append(offs[s][-1] + n)
        if len(names) % 50 == 0:
            print(len(names), name, flush=True)
    for (s, kind), p in parts.items():
        np.save(f'{FEAT}/slakh-train-{s}-{kind}.npy', np.concatenate(p))
    for s, y in ys.items():
        Y = np.concatenate(y)
        np.savez(f'{FEAT}/slakh-train-{s}.npz', Y=Y, ex=np.zeros(len(Y), bool), offsets=np.array(offs[s]),
                 names=np.array(names))
    print(len(names), 'tracks', offs['30k'][-1], 'hops at 30k')


if __name__ == '__main__':
    main(sys.argv[1])
