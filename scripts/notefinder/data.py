"""Data for aubio.notefinder's network and its evaluation (2026-12-20).

The steps, each a script here:

1. download.py URL FILE PARTS MD5: the archives into $NOTEFINDER_DATA/raw
   (GuitarSet audio_mono-mic.zip and annotation.zip, Zenodo 3371780;
   MusicNet musicnet.tar.gz, Zenodo 5120004; BabySlakh babyslakh_16k.tar.gz,
   Zenodo 4603870), checked against Zenodo's md5.
2. prep_maestro.py, prep_musicnet.py, prep_guitarset.py, prep_rwc.py
   (RWC_DIR: the RWC Popular excerpts and chord labels of the chroma
   evaluation), prep_babyslakh.py: 44.1 kHz mono splits with note lists, in
   $NOTEFINDER_DATA/data.
3. extract.py SET SPLIT SETTING: the network's inputs (inputs.py's linear
   bins, and the note finder's 168 bands) and labels per hop; prep_slakh.py
   DIR: the same for Slakh2100, which is for training only.
4. train_nn.py OUTDIR CONFIGS: the networks; tune_nn.py and tune_dsp.py (on
   specs.py's validation spectra) choose the tracker parameters; all on
   validation.
5. export_nn.py CHECKPOINT HEADER: src/notes/notefinder_nn_weights.h, with its provenance;
   parity.py checks aubio's C network against PyTorch.
6. scores.py, then summarise.py METHOD OUT.json --test (thresholds and lags
   chosen on validation, test scored once with track bootstrap CIs);
   table.py, paired.py and low_notes.py print the results. Those test
   splits were read for the first network, on the bands: later ones are
   compared on validation, and once on prep_fresh.py's recordings
   (fresh_scores.py).
"""
import io
import json
import os
import tarfile
import zipfile
from collections.abc import Buffer, Sequence
from typing import TypedDict, override

import numpy as np
import numpy.typing as npt

SR = 44100
F32 = npt.NDArray[np.float32]
F64 = npt.NDArray[np.float64]
I16 = npt.NDArray[np.int16]
Bools = npt.NDArray[np.bool_]


class Track(TypedDict):
    """one recording of a split: 44.1 kHz int16 audio and its notes (start_s, end_s, midi; midi < 0 excludes)"""
    name: str
    audio: I16
    notes: F64


# NOTEFINDER_DATA holds raw/ (the downloads), data/ (the splits), feat/ (the
# network's inputs); NOTEFINDER_WORK the scores and tuning results.
ROOT = os.environ.get('NOTEFINDER_DATA', 'notefinder-data')
RAW, DATA, FEAT = (os.path.join(ROOT, d) for d in ('raw', 'data', 'feat'))
WORK = os.environ.get('NOTEFINDER_WORK', os.path.join(ROOT, 'work'))

def to_mono_44k(x: npt.ArrayLike, sr: int) -> F32:
    import soxr
    x = np.asarray(x, dtype=np.float32)
    if x.ndim == 2: x = x.mean(axis=1)
    if sr != SR: x = soxr.resample(x, sr, SR, quality='HQ')
    return x

def to_i16(x: F32) -> I16:
    return np.clip(np.round(x * 32767), -32768, 32767).astype(np.int16)

def save_split(dataset: str, split: str, names: Sequence[str], audios: Sequence[I16], notes: Sequence[F64],
               extra: dict[str, object] | None = None) -> None:
    """audios: list of int16 arrays at 44.1 kHz; notes: list of (n,3) float arrays (start_s, end_s, midi) relative to the audio start."""
    os.makedirs(f'{DATA}/{dataset}', exist_ok=True)
    offs = np.cumsum([0] + [len(a) for a in audios])
    nidx = np.concatenate([np.full(len(n), i) for i, n in enumerate(notes)]) if notes else np.zeros(0)
    allnotes = np.concatenate([np.asarray(n, dtype=np.float64).reshape(-1, 3) for n in notes]) if notes else np.zeros((0, 3))
    tmp = f'{DATA}/{dataset}/{split}.npz.tmp'
    with open(tmp, 'wb') as f:
        np.savez(f, audio=np.concatenate(audios) if audios else np.zeros(0, np.int16), offsets=offs,
                 names=np.array(names), note_track=nidx.astype(np.int32), notes=allnotes,
                 extra=json.dumps(extra or {}))
    os.replace(tmp, f'{DATA}/{dataset}/{split}.npz')

def load_split(dataset: str, split: str) -> tuple[list[Track], dict[str, object]]:
    z = np.load(f'{DATA}/{dataset}/{split}.npz')
    offs = z['offsets']; audio = z['audio']; names = list(z['names'])
    tracks: list[Track] = []
    for i, n in enumerate(names):
        sel = z['note_track'] == i
        tracks.append(Track(name=str(n), audio=audio[offs[i]:offs[i+1]], notes=z['notes'][sel]))
    extra: dict[str, object] = json.loads(str(z['extra']))
    return tracks, extra

def midi_notes(data: bytes, pedal: bool = True) -> F64:
    """Notes (start, end, pitch) from a MIDI file's bytes; with pedal, sustain (CC64>=64) extends offsets, as in MAESTRO's frame labels."""
    import mido
    mf = mido.MidiFile(file=io.BytesIO(data))
    msgs = list(mf)
    times = [float(v) for v in np.cumsum([m.time for m in msgs])]
    t = times[-1] if times else 0.0
    active: dict[tuple[int, int], float] = {}
    out: list[tuple[float, float, int]] = []
    pedal_on: dict[int, bool] = {}
    pend: dict[tuple[int, int], float] = {}  # (ch,p) -> start of note released while pedal down
    for t, msg in zip(times, msgs):
        ch = getattr(msg, 'channel', 0)
        if msg.type == 'control_change' and msg.control == 64:
            on = msg.value >= 64
            if pedal and not on and pedal_on.get(ch):
                for (c, p), s in list(pend.items()):
                    if c == ch:
                        out.append((s, t, p)); del pend[(c, p)]
            pedal_on[ch] = on
        elif msg.type == 'note_on' and msg.velocity > 0:
            k = (ch, msg.note)
            if k in pend: out.append((pend.pop(k), t, msg.note))
            if k in active: out.append((active.pop(k), t, msg.note))
            active[k] = t
        elif msg.type in ('note_off',) or (msg.type == 'note_on' and msg.velocity == 0):
            k = (ch, msg.note)
            if k in active:
                s = active.pop(k)
                if pedal and pedal_on.get(ch): pend[k] = s
                else: out.append((s, t, msg.note))
    for k, s in list(active.items()) + list(pend.items()):
        out.append((s, t, k[1]))
    return np.array(sorted(out), dtype=np.float64).reshape(-1, 3)


class HttpFile(io.RawIOBase):
    """A remote file read by HTTP range requests, seekable, so that zipfile can
    read single members of a large remote zip (MAESTRO's is 101 GB)."""

    def __init__(self, url: str) -> None:
        super().__init__()
        import urllib.request
        self.url, self.pos = url, 0
        req = urllib.request.Request(url, method='HEAD')
        with urllib.request.urlopen(req, timeout=60) as r:
            self.size = int(r.headers['Content-Length'])

    @override
    def seekable(self) -> bool:
        return True

    @override
    def readable(self) -> bool:
        return True

    @override
    def tell(self) -> int:
        return self.pos

    @override
    def seek(self, off: int, whence: int = 0) -> int:
        self.pos = off if whence == 0 else (self.pos + off if whence == 1 else self.size + off)
        return self.pos

    @override
    def readinto(self, b: Buffer) -> int:
        import urllib.request
        view = memoryview(b).cast('B')
        n = min(len(view), self.size - self.pos)
        if n <= 0:
            return 0
        req = urllib.request.Request(self.url, headers={'Range': f'bytes={self.pos}-{self.pos + n - 1}'})
        data = b''
        for attempt in range(5):
            try:
                with urllib.request.urlopen(req, timeout=300) as r:
                    data = r.read()
                break
            except OSError:
                if attempt == 4:
                    raise
        view[:len(data)] = data
        self.pos += len(data)
        return len(data)


def save_npz(path: str, arrays: dict[str, npt.ArrayLike]) -> None:
    """np.savez(path, **arrays), with each array's name as given (np.savez's keyword form, typed)"""
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_STORED, allowZip64=True) as z:
        for k, v in arrays.items():
            with z.open(k + '.npy', 'w', force_zip64=True) as f:
                np.lib.format.write_array(f, np.asanyarray(v), allow_pickle=False)


def extract(tf: tarfile.TarFile, m: tarfile.TarInfo) -> bytes:
    """a regular file member's bytes"""
    f = tf.extractfile(m)
    if f is None:
        raise ValueError(f'{m.name} is not a regular file')
    return f.read()


def remote_zip(url: str) -> zipfile.ZipFile:
    """zipfile.ZipFile over HttpFile: members are read (and CRC checked) one at a time."""
    return zipfile.ZipFile(io.BufferedReader(HttpFile(url), buffer_size=1 << 23))
