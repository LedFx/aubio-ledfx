"""Per-beat features of aubio.sections, for training and checking its classifier.

aubio.sections computes the features in C (src/tempo/sections.c); this
script only drives it over a file, so the features a model is trained on
are the ones the library computes. train.py trains the classifier on them
and export_model.py writes it to src/tempo/sections_model.h.
"""
from collections.abc import Sequence
from typing import TypedDict

import numpy as np
import numpy.typing as npt

import aubio

F16 = npt.NDArray[np.float16]
F32 = npt.NDArray[np.float32]
F64 = npt.NDArray[np.float64]
I64 = npt.NDArray[np.int64]


class Section(TypedDict):
    """a labelled section of a track, in seconds"""
    start: float
    end: float
    name: str


class Part(TypedDict, total=False):
    """the beats of one track in a training entry (or of the end of one, in a
    stream entry's prefix)"""
    id: str | None
    tb: F64             # beat times
    F: F32              # (n, nfeat)
    y: I64              # labels
    drops: I64          # the beats on which a labelled drop starts
    soft: F32           # the teacher's probabilities (teacher.py)


class Entry(Part, total=False):
    """a training entry: a track's beats, and its prefix's"""
    bands: F16          # beat_bands()
    dur: float          # seconds
    prefix: Part | None
    # hop_levels() of the track, and its labelled drop starts in seconds
    # (provisional.py)
    hop: I64
    low: F32
    full: F32
    drop_times: F64

# what the classifier was trained on: LedFx's settings
SR, HOP, WIN, TEMPO_WIN = 30000, 500, 1024, 4096
CLASSES = ["other", "buildup", "drop", "breakdown"]

BANDS = [f"b{i}" for i in range(9)] + ["rms"]
LEVEL = ["odk", "ods", "odh"]


def series_names() -> list[str]:
    """the beat series, in the order of sections.c"""
    return BANDS + ["lflat", "lcent"] + LEVEL + ["pump", "konf", "kon", "koff", "hat", "snare"]


def feature_names() -> list[str]:
    """the names of the features aubio.sections gives, in its order"""
    out: list[str] = []
    for s in series_names():
        level = s in BANDS or s in LEVEL
        sfx: list[str] = ([] if level else ["e4", "e16"]) + ["sl8", "sl16", "rlong"]
        sfx += ["rmax"] if s in BANDS else []
        sfx += ([] if level else ["raw"]) + ["jump", "j2"]
        out += [f"{s}_{x}" for x in sfx]
    return out + ["since_kon", "since_pump", "since_nopump", "since_quiet", "bpm"]


def beat_features(x: npt.ArrayLike, sr: int = SR, hop: int = HOP, win: int = WIN,
                  tempo_win: int = TEMPO_WIN) -> tuple[F64, F32, F32]:
    """run aubio.tempo and aubio.sections over mono samples x

    returns the time of each beat (the end of the hop it was reported on, in
    seconds), its features (n, nfeat) and the outputs on that hop (n, NOUT)
    """
    y = np.ascontiguousarray(x, dtype=aubio.float_type)
    t = aubio.tempo("specflux", tempo_win, hop, sr)
    s = aubio.sections(win, hop, sr)
    tb: list[float] = []
    F: list[npt.NDArray[np.floating]] = []
    O: list[npt.NDArray[np.floating]] = []
    nb = 0
    for i in range(len(y) // hop):
        fr = y[i * hop:(i + 1) * hop]
        t(fr)
        o = s(fr, t)
        if s.get_beats() != nb:
            nb = s.get_beats()
            tb.append((i + 1) * hop / sr)
            F.append(s.get_features())
            O.append(np.array(o))
    nf = len(feature_names())
    return (np.array(tb), np.array(F, np.float32).reshape(-1, nf),
            np.array(O, np.float32).reshape(-1, aubio.sections.NOUT))


def drop_beats(tb: F64, sections: Sequence[Section]) -> I64:
    """the beats on which a labelled drop starts: the first beat at or after
    the start of each drop that follows something else (0 too: after a
    stream entry's prefix, the ramp before it falls in the prefix)"""
    out: list[int] = []
    for k, s in enumerate(sections):
        if s["name"] == "drop" and (k == 0 or sections[k - 1]["name"] != "drop"):
            j = int(np.searchsorted(tb, s["start"]))
            if j < len(tb):
                out.append(j)
    return np.array(out, np.int64)


BAND_EDGES_HZ = (30.0, 14000.0)
NBANDS = 24


def beat_bands(x: npt.ArrayLike, tb: npt.ArrayLike, sr: int = SR, hop: int = HOP, win: int = WIN) -> F16:
    """the offline teacher's spectrum (teacher.py): the log10 power of 24
    bands from 30 Hz to 14 kHz, geometrically spaced, in each hop (a Hann
    window of win samples ending on the hop), averaged over the hops since
    the previous beat; (n, 24) float16"""
    y = np.asarray(x, np.float32)
    t = np.asarray(tb, np.float64)
    nh = len(y) // hop
    if nh < 4:
        return np.zeros((len(t), NBANDS), np.float16)
    pad = np.concatenate([np.zeros(win - hop, np.float32), y[:nh * hop]])
    w = np.hanning(win).astype(np.float32)
    f = np.geomspace(BAND_EDGES_HZ[0], BAND_EDGES_HZ[1], NBANDS + 1)
    e = np.unique(np.minimum(np.ceil(f * win / sr).astype(int), win // 2 + 1))
    H = np.empty((nh, len(e) - 1), np.float32)
    for a in range(0, nh, 2048):
        idx = np.arange(win)[None, :] + hop * np.arange(a, min(nh, a + 2048))[:, None]
        p = np.abs(np.fft.rfft(pad[idx] * w, axis=1)) ** 2
        c = np.concatenate([np.zeros((len(p), 1)), np.cumsum(p, 1)], 1)
        H[a:a + 2048] = np.log10(c[:, e[1:]] - c[:, e[:-1]] + 1e-10)
    out = np.zeros((len(t), NBANDS), np.float32)
    hb = np.clip(np.round(t * sr / hop).astype(int), 1, nh)
    prev = 0
    for k, h in enumerate(hb):
        a = min(prev, h - 1)
        out[k, :H.shape[1]] = H[a:h].mean(0)
        prev = h
    return out.astype(np.float16)


def hop_levels(x: npt.ArrayLike, sr: int = SR, hop: int = HOP, win: int = WIN) -> tuple[I64, F32, F32]:
    """what aubio.sections' provisional drop start hears: for each hop that is
    not silent, its number, its low-band level (the mean of 20-60 Hz and
    60-120 Hz) and its full level, in dB, as sections.c measures them"""
    y = np.ascontiguousarray(x, dtype=aubio.float_type)
    pv = aubio.pvoc(win, hop)
    e = [int(np.ceil(f * win / sr)) for f in (20, 60, 120)]
    num: list[int] = []
    low: list[float] = []
    full: list[float] = []

    def db(p: F64) -> float:
        return float(10 * np.log10(p.sum() + 1e-10))
    for i in range(len(y) // hop):
        h = y[i * hop:(i + 1) * hop]
        m = np.asarray(pv(h).norm, np.float64)
        if aubio.silence_detection(h, -70.0):
            continue
        p = (m * 2 / win) ** 2
        num.append(i)
        low.append(0.5 * (db(p[e[0]:e[1]]) + db(p[e[1]:e[2]])))
        full.append(db(p))
    return np.array(num, np.int64), np.array(low, np.float32), np.array(full, np.float32)


def drop_times(sections: Sequence[Section]) -> F64:
    """the start of each labelled drop that follows something else, seconds"""
    return np.array([s["start"] for k, s in enumerate(sections)
                     if s["name"] == "drop" and (k == 0 or sections[k - 1]["name"] != "drop")], np.float64)


def add_levels(e: Entry, x: npt.ArrayLike, sections: Sequence[Section]) -> Entry:
    """an entry with what provisional.py needs of its track x"""
    e["hop"], e["low"], e["full"] = hop_levels(x)
    e["drop_times"] = drop_times(sections)
    return e


def track_entry(x: npt.ArrayLike, sections: Sequence[Section], sr: int = SR, hop: int = HOP, win: int = WIN,
                tid: str | None = None) -> Entry:
    """a training entry for train.py: one track from its start (with the
    teacher's inputs: its beat times, bands and duration)"""
    tb, F, O = beat_features(x, sr, hop, win)
    y = np.array([label(section_at(sections, t)) for t in tb], np.int64)
    return Entry(id=tid, tb=tb, F=F, y=y, drops=drop_beats(tb, sections), prefix=None,
                 bands=beat_bands(x, tb, sr, hop, win), dur=len(np.asarray(x)) / sr)


def _stream(prev: F32, x: F32, prefix_s: float, sr: int, hop: int, win: int) -> tuple[F64, F32, F64, F32]:
    """the beats of prev's last prefix_s seconds then x, with no reset in
    between: (beat times in prev, prefix features, beat times in x, features)"""
    n = min(len(prev), int(prefix_s * sr)) // hop * hop   # whole hops
    p = prev[len(prev) - n:]
    off = (len(prev) - n) / sr                       # where the prefix starts in prev
    tb, F, O = beat_features(np.concatenate([p, x]), sr, hop, win)
    cut = len(p) / sr
    pre = tb < cut + hop / (2 * sr)                  # beats reported on the prefix's hops
    return tb[pre] + off, F[pre], tb[~pre] - cut, F[~pre]


def stream_entry(prev: F32, prev_sections: Sequence[Section], x: F32, sections: Sequence[Section], prefix_s: float,
                 sr: int = SR, hop: int = HOP, win: int = WIN, tid: str | None = None,
                 prev_id: str | None = None) -> Entry:
    """a training entry for train.py: the last prefix_s seconds of the track
    prev, then the track x, with no reset in between, as a live stream runs
    one track into the next; each part labelled from its own sections"""
    tp, Fp, tx, Fx = _stream(prev, x, prefix_s, sr, hop, win)
    yp = np.array([label(section_at(prev_sections, t)) for t in tp], np.int64)
    yx = np.array([label(section_at(sections, t)) for t in tx], np.int64)
    dp = np.array([k for k in range(1, len(yp)) if yp[k] == 2 and yp[k - 1] != 2], np.int64)
    return Entry(id=tid, tb=tx, F=Fx, y=yx, drops=drop_beats(tx, sections), bands=beat_bands(x, tx, sr, hop, win),
                 dur=len(x) / sr, prefix=Part(id=prev_id, tb=tp, F=Fp, y=yp, drops=dp))


def pool_entry(prev: F32 | None, x: F32, prefix_s: float, sr: int = SR, hop: int = HOP, win: int = WIN,
               tid: str | None = None, prev_id: str | None = None) -> Entry:
    """an unlabelled entry for teacher.py: as stream_entry(), without labels
    (prev None: the track alone, from its start)"""
    if prev is None:
        tb, F, O = beat_features(x, sr, hop, win)
        return Entry(id=tid, tb=tb, F=F, bands=beat_bands(x, tb, sr, hop, win), dur=len(x) / sr, prefix=None)
    tp, Fp, tx, Fx = _stream(prev, x, prefix_s, sr, hop, win)
    return Entry(id=tid, tb=tx, F=Fx, bands=beat_bands(x, tx, sr, hop, win), dur=len(x) / sr,
                 prefix=Part(id=prev_id, tb=tp, F=Fp))


def section_at(sections: Sequence[Section], t: float) -> str:
    """the label of time t from a list of {start, end, name}"""
    for s in sections:
        if s["start"] <= t < s["end"]:
            return s["name"]
    return "none"


def label(name: str) -> int:
    return {"buildup": 1, "drop": 2, "breakdown": 3}.get(name, 0)
