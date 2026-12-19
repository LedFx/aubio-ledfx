"""Per-beat features of aubio.sections, for training and checking its classifier.

aubio.sections computes the features in C (src/tempo/sections.c); this
script only drives it over a file, so the features a model is trained on
are the ones the library computes. train.py trains the classifier on them
and export_model.py writes it to src/tempo/sections_model.h.
"""
import numpy as np

import aubio

# what the classifier was trained on: LedFx's settings
SR, HOP, WIN, TEMPO_WIN = 30000, 500, 1024, 4096
CLASSES = ["other", "buildup", "drop", "breakdown"]

BANDS = [f"b{i}" for i in range(9)] + ["rms"]
LEVEL = ["odk", "ods", "odh"]


def series_names():
    """the beat series, in the order of sections.c"""
    return BANDS + ["lflat", "lcent"] + LEVEL + ["pump", "konf", "kon", "koff", "hat", "snare"]


def feature_names():
    """the names of the features aubio.sections gives, in its order"""
    out = []
    for s in series_names():
        level = s in BANDS or s in LEVEL
        sfx = ([] if level else ["e4", "e16"]) + ["sl8", "sl16", "rlong"]
        sfx += ["rmax"] if s in BANDS else []
        sfx += ([] if level else ["raw"]) + ["jump", "j2"]
        out += [f"{s}_{x}" for x in sfx]
    return out + ["since_kon", "since_pump", "since_nopump", "since_quiet", "bpm"]


def beat_features(x, sr=SR, hop=HOP, win=WIN, tempo_win=TEMPO_WIN):
    """run aubio.tempo and aubio.sections over mono samples x

    returns the time of each beat (the end of the hop it was reported on, in
    seconds), its features (n, nfeat) and the outputs on that hop (n, NOUT)
    """
    x = np.ascontiguousarray(x, dtype=aubio.float_type)
    t = aubio.tempo("default", tempo_win, hop, sr)
    s = aubio.sections(win, hop, sr)
    tb, F, O = [], [], []
    nb = 0
    for i in range(len(x) // hop):
        fr = x[i * hop:(i + 1) * hop]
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


def drop_beats(tb, sections):
    """the beats on which a labelled drop starts: the first beat at or after
    the start of each drop that follows something else (0 too: after a
    stream entry's prefix, the ramp before it falls in the prefix)"""
    out = []
    for k, s in enumerate(sections):
        if s["name"] == "drop" and (k == 0 or sections[k - 1]["name"] != "drop"):
            j = int(np.searchsorted(tb, s["start"]))
            if j < len(tb):
                out.append(j)
    return np.array(out, int)


def track_entry(x, sections, sr=SR, hop=HOP, win=WIN):
    """a training entry for train.py: one track from its start"""
    tb, F, O = beat_features(x, sr, hop, win)
    y = np.array([label(section_at(sections, t)) for t in tb])
    return dict(tb=tb, F=F, y=y, drops=drop_beats(tb, sections), prefix=None)


def stream_entry(prev, prev_sections, x, sections, prefix_s, sr=SR, hop=HOP, win=WIN):
    """a training entry for train.py: the last prefix_s seconds of the track
    prev, then the track x, with no reset in between, as a live stream runs
    one track into the next; each part labelled from its own sections"""
    n = min(len(prev), int(prefix_s * sr)) // hop * hop   # whole hops
    p = prev[len(prev) - n:]
    off = (len(prev) - n) / sr                       # where the prefix starts in prev
    tb, F, O = beat_features(np.concatenate([p, x]), sr, hop, win)
    cut = len(p) / sr
    pre = tb < cut + hop / (2 * sr)                  # beats reported on the prefix's hops
    tp, tx = tb[pre] + off, tb[~pre] - cut
    yp = np.array([label(section_at(prev_sections, t)) for t in tp])
    yx = np.array([label(section_at(sections, t)) for t in tx])
    dp = np.array([k for k in range(1, len(yp)) if yp[k] == 2 and yp[k - 1] != 2], int)
    return dict(tb=tx, F=F[~pre], y=yx, drops=drop_beats(tx, sections),
                prefix=dict(F=F[pre], y=yp, drops=dp))


def section_at(sections, t):
    """the label of time t from a list of {start, end, name}"""
    for s in sections:
        if s["start"] <= t < s["end"]:
            return s["name"]
    return "none"


def label(name):
    return {"buildup": 1, "drop": 2, "breakdown": 3}.get(name, 0)
