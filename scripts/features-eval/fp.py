
"""Feature prototypes: shared loading, spectra and references (2026-12-18)."""
import sys, json, glob, os
import numpy as np, soundfile as sf
# LEDFX_RIG_DIR: a ledfx-rig checkout (its corpus helpers and manifest);
# FEATURES_EVAL_DATA: where the features and results go.
RIG = os.environ["LEDFX_RIG_DIR"]
FD = os.environ["FEATURES_EVAL_DATA"]
sys.path.insert(0, RIG)
SR, HOP = 30000, 500
CORPUS = os.environ.get("LEDFX_RIG_CORPUS", os.path.expanduser("~/.local/share/ledfx-rig/corpus"))
EDM = os.path.join(os.environ.get("LEDFX_RIG_EDM", os.path.expanduser("~/.local/share/ledfx-rig/edm")), "raveform")

def load(path):
    x, sr = sf.read(path, dtype="float32", always_2d=True)
    assert sr == SR, (path, sr)
    return np.ascontiguousarray(x.mean(1))

def spectra(x, win=1024, hop=HOP):
    import aubio
    pv = aubio.pvoc(win, hop)
    n = len(x) // hop
    out = np.empty((n, win // 2 + 1), np.float32)
    for i in range(n):
        out[i] = pv(x[i * hop:(i + 1) * hop]).norm
    return out  # frame i is known at (i + 1) * hop / SR

def frame_times(n, hop=HOP):
    return (np.arange(n) + 1) * hop / SR

# E-GMD / Groove MIDI drum map (Gillick et al. 2019, table 2)
KICK = {36, 35}
SNARE = {38, 40, 37}
HAT = {42, 22, 44, 46, 26}
CYM = HAT | {51, 59, 53, 49, 55, 57, 52}
TOMS = {43, 58, 47, 50, 48, 45}

def egmd_clips():
    m = json.load(open(RIG + "/corpus/manifest.json"))
    return [c for c in m["clips"] if c["id"].startswith("egmd")]

def egmd_refs(clip):
    from ledfx_rig import corpus
    src = clip["annotations"]["onset"]["source"]
    f = glob.glob(f"{CORPUS}/cache/{src}/*.mid*")[0]
    _, ev = corpus._midi_events(open(f, "rb").read())
    s0, L = clip["start"], clip["length"]
    notes = [(t - s0, m.note) for t, m in ev if m.type == "note_on" and m.velocity > 0 and s0 <= t < s0 + L]
    def cls(S):
        return corpus.merge_close(np.array(sorted(t for t, n in notes if n in S)), 0.03)
    return {"kick": cls(KICK), "snare": cls(SNARE), "hat": cls(HAT), "cym": cls(CYM), "toms": cls(TOMS),
            "all": corpus.merge_close(np.array(sorted(t for t, _ in notes)), 0.03)}

def raveform_tracks():
    out = []
    for d in sorted(glob.glob(f"{EDM}/*/")):
        if not (os.path.exists(d + "meta.json") and os.path.exists(d + "30k.flac") and os.path.exists(d + "sections.json")):
            continue
        meta = json.load(open(d + "meta.json"))
        out.append({"id": os.path.basename(d.rstrip("/")), "dir": d, "genre": meta.get("genre"), "bpm": meta.get("bpm"),
                    "beats": np.loadtxt(d + "ref.beats", ndmin=1), "downbeats": np.loadtxt(d + "ref.downbeats", ndmin=1),
                    "sections": json.load(open(d + "sections.json"))})
    return out

def section_at(sections, t):
    for s in sections:
        if s["start"] <= t < s["end"]:
            return s["name"]
    return "none"
