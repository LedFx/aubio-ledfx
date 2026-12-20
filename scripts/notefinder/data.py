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
3. extract.py SET SPLIT SETTING: the network's inputs (the note finder's 168
   bands and level, from aubio itself) and labels per hop.
4. train.py OUTDIR CONFIGS: the networks; tune_nn.py and tune_dsp.py (on
   specs.py's validation spectra) choose the tracker parameters; all on
   validation.
5. export_model.py CHECKPOINT HEADER PROVENANCE: src/notes/notefinder_nn_weights.h;
   parity.py checks aubio's C network against PyTorch.
6. scores.py, then summarise.py METHOD OUT.json --test (thresholds and lags
   chosen on validation, test scored once with track bootstrap CIs);
   table.py, paired.py and low_notes.py print the results.
"""
import numpy as np, io, json, os
SR = 44100
# NOTEFINDER_DATA holds raw/ (the downloads), data/ (the splits), feat/ (the
# network's inputs); NOTEFINDER_WORK the scores and tuning results.
ROOT = os.environ.get('NOTEFINDER_DATA', 'notefinder-data')
RAW, DATA, FEAT = (os.path.join(ROOT, d) for d in ('raw', 'data', 'feat'))
WORK = os.environ.get('NOTEFINDER_WORK', os.path.join(ROOT, 'work'))

def to_mono_44k(x, sr):
    import soxr
    x = np.asarray(x, dtype=np.float32)
    if x.ndim == 2: x = x.mean(axis=1)
    if sr != SR: x = soxr.resample(x, sr, SR, quality='HQ')
    return x

def to_i16(x):
    return np.clip(np.round(x * 32767), -32768, 32767).astype(np.int16)

def save_split(dataset, split, names, audios, notes, extra=None):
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

def load_split(dataset, split):
    z = np.load(f'{DATA}/{dataset}/{split}.npz')
    offs = z['offsets']; audio = z['audio']; names = list(z['names'])
    tracks = []
    for i, n in enumerate(names):
        sel = z['note_track'] == i
        tracks.append(dict(name=str(n), audio=audio[offs[i]:offs[i+1]], notes=z['notes'][sel]))
    return tracks, json.loads(str(z['extra']))

def midi_notes(data, pedal=True):
    """Notes (start, end, pitch) from a MIDI file's bytes; with pedal, sustain (CC64>=64) extends offsets, as in MAESTRO's frame labels."""
    import mido
    mf = mido.MidiFile(file=io.BytesIO(data))
    t = 0.0; active = {}; out = []; sustain = {}; pedal_on = {}
    held = {}  # (ch,pitch) -> list of (start) waiting pedal release
    events = []
    for msg in mf:
        t += msg.time
        events.append((t, msg))
    # per channel
    pend = {}  # (ch,p) -> start of note released while pedal down
    for t, msg in events:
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

    def __init__(self, url):
        import urllib.request
        self.url, self.pos = url, 0
        req = urllib.request.Request(url, method='HEAD')
        with urllib.request.urlopen(req, timeout=60) as r:
            self.size = int(r.headers['Content-Length'])

    def seekable(self):
        return True

    def readable(self):
        return True

    def tell(self):
        return self.pos

    def seek(self, off, whence=0):
        self.pos = off if whence == 0 else (self.pos + off if whence == 1 else self.size + off)
        return self.pos

    def readinto(self, b):
        import urllib.request
        n = min(len(b), self.size - self.pos)
        if n <= 0:
            return 0
        req = urllib.request.Request(self.url, headers={'Range': f'bytes={self.pos}-{self.pos + n - 1}'})
        for attempt in range(5):
            try:
                with urllib.request.urlopen(req, timeout=300) as r:
                    data = r.read()
                break
            except OSError:
                if attempt == 4:
                    raise
        b[:len(data)] = data
        self.pos += len(data)
        return len(data)


def remote_zip(url):
    """zipfile.ZipFile over HttpFile: members are read (and CRC checked) one at a time."""
    import zipfile
    return zipfile.ZipFile(io.BufferedReader(HttpFile(url), buffer_size=1 << 23))
