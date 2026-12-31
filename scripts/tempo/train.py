"""Fit the weights of the band tracker, the "default" method of aubio.tempo (2026-12-31).

usage: train.py RECORDINGS.tsv [HEADER]

Each line of RECORDINGS.tsv is the name of a style, a sound file at 30000 Hz and
a text file whose lines start with the time of a beat, in seconds, with a tab
between them. SHARES has the styles and what each counts, however many
recordings it has. Writes HEADER, by default src/tempo/bandtracker_weights.h.

Two softmax regressions, each a convex problem with one solution:

- the tempo: every EVERY times ESTIMATE seconds of a recording is a choice
  between TEMPOS tempos. The features of a tempo are the means of the seven correlations of
  src/tempo/bandtracker.c around MULTIPLES of its period, KNOTS hat functions
  over the tempo, and twelve traits of the sound times the tempo in octaves
  from TRAIT_BPM, and times its square. The target is the tempo of the five beats
  around that time. Pairs of 20 s of two recordings, one after the other, teach
  it to change its mind after a cut. Raveform is left out of them.
- the phase: the place in the beat, one of PHASES, from the DFT bins of the
  four bands at 1 to HARMONICS times the frequency of the marked beats.

Rhythms that the script makes are lessons too: a metronome, a swung eighth, a
drum loop, a kick with hi-hats. Recordings teach little about sound that plain,
and people try a beat tracker with it. The tempo gets more of them at the
settings of PLAIN_AT: in a shorter window a hit is over sooner, which the
recordings, all read as LedFx does, don't show.

The features are computed here as src/tempo/bandtracker.c does, on the spectra
of aubio.pvoc: an aubio has to be importable. Run from the repository root.
"""
from __future__ import annotations

import os
import sys
from functools import cache
from typing import NamedTuple

import aubio
import numpy as np
import numpy.typing as npt
import soundfile
from scipy.optimize import minimize
from scipy.signal import lfilter

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from nn import cheader as ch  # noqa: E402

F32 = npt.NDArray[np.float32]
F64 = npt.NDArray[np.float64]
I64 = npt.NDArray[np.int64]

# sample rate, window and hop: of the recordings, and of more made rhythms
HOME = (30000, 4096, 500)
PLAIN_AT = ((44100, 1024, 512), (44100, 2048, 512))
# as in src/tempo/bandtracker.c
BANDS, PER_BAND, LOWEST_HZ, HIGHEST_HZ = 4, 10, 30.0, 14000.0
RISE_TIME, LATENCY_WINDOW, LATENCY_RISE = 1 / 30, 0.25, 0.475
MEAN_TIME, TRAIT_TIME, TEMPO_TIME, PHASE_TIME, ESTIMATE = 1.0, 4.0, 1.5, 1.0, 0.25
LAGGED = ((0, 0), (1, 1), (2, 2), (3, 3), (0, 1), (0, 2), (1, 2))
PHASES = 48
# what goes into the header
TEMPOS, FASTEST, STEP, KNOTS, TRAITS, HARMONICS = 75, 212.0, 0.02, 9, 12, 4
AROUND, TRAIT_BPM = 0.06, 110.0
MULTIPLES = np.array([1 / 8, 1 / 6, 1 / 4, 1 / 3, 3 / 8, 1 / 2, 5 / 8, 2 / 3, 3 / 4, 7 / 8, 1, 5 / 4, 4 / 3, 3 / 2,
                      5 / 3, 7 / 4, 2, 5 / 2, 3, 7 / 2, 4], np.float64)
PERIODS = 60 / FASTEST * np.exp(STEP * np.arange(TEMPOS))           # s
OCTAVES = np.log2(60 / PERIODS / TRAIT_BPM)
# what each style counts
SHARES = {"jazz": 1.0, "reggae": 1.0, "latin": 1.0, "world": 1.0, "funk": 1.0, "country": 1.0, "folk": 1.0, "metal": 1.0,
          "hiphop": 1.0, "rock": 1.0, "house": 0.5, "dnb": 0.5, "electronic": 1.0, "raveform": 3.0, "brid": 0.5,
          "candombe": 0.25, "made": 1.5}
KINDS = ("clicks", "clicks", "loop", "swing", "swing", "kick and hi-hat")
MADE = 40                                   # of each kind of made rhythm
PLAIN_SHARE = 1.0                           # of those at PLAIN_AT together
EVERY = 6                                   # estimates from one that is used to the next
CUTS_SHARE, CUT = 0.25, 20                  # of all the others together; s
LONGEST = 120                               # s, of a recording
TEMPO_L2, PHASE_L2 = 4e-4, 1e-5

PROVENANCE = """  Provenance (2026-12-31)

  - Our own weights: two linear softmax regressions, fitted by
    scripts/tempo/train.py. No audio and no teacher's weights are included.
  - Recordings, all of which "beatnn" or aubio.sections was trained on too,
    used only to compute features and never distributed:
    - Free Music Archive (Defferrard et al., ISMIR 2017, fma_full), 40 s of
      each of %(fma)d tracks in 13 styles, each under its artist's licence: CC
      BY, BY-SA, BY-ND, BY-NC, BY-NC-SA, BY-NC-ND, Sampling Plus, CC0, Free Art
      or public domain; most are NC. Their beats are those of Beat This!
      (Foscarin, Schlueter, Widmer, ISMIR 2024, github.com/CPJKU/beat_this; code
      and weights MIT), the mean of its checkpoints final0, final1 and final2.
    - Raveform (Kim et al., TISMIR 2026), a minute of each of %(raveform)d tracks
      with human beats (annotations CC BY 4.0); audio from YouTube, used
      locally only.
    - BRID, the Brazilian Rhythmic Instruments Dataset (Maia et al., AES LAC
      2018, Zenodo 14051323, CC BY 4.0): %(brid)d mixtures, human beats.
    - Uruguayan Candombe drumming (Nunes et al., ISMIR 2015, Zenodo 6533068,
      CC BY 4.0): %(candombe)d recordings, human beats.
  - %(made)d rhythms that the script makes: metronomes, drum loops, swung
    eighths, and a kick with hi-hats between the beats.
  - What each style counts, the strength of the regularization and the constants
    of src/tempo/bandtracker.c were chosen by cross-validation on the same
    recordings, those about even hits and the latency on made clicks and kicks.
  - No clip of the sets that aubio's beats are tested on (GTZAN, Ballroom,
    Hainsworth, RWC, RBMA13, GlobalTap and the other tracks of Raveform) was
    trained on.
  - LedFx is non-commercial; its owner approved non-commercial training data
    for it (2026-12-19).
"""


class Setting(NamedTuple):
    win: int
    hop: int
    sr: int
    rate: float     # hops a second
    rise: int       # hops
    latency: float  # hops
    periods: F64    # of the tempos, in hops
    maxlag: int
    filters: F64    # [bin, filter]


class Clip(NamedTuple):
    on: Setting
    group: str
    flux: F64       # [hop, band]
    traits: F64     # [estimate, TRAITS]
    lags: F32       # [estimate, pair, lag]
    at: F64         # the time of each estimate, s
    period: F64     # the marked one there, in hops: nan where there is none
    beats: F64


def pole(seconds: float, rate: float) -> float:
    return float(np.exp(-1 / (seconds * rate)))


def smooth(x: F64, seconds: float, rate: float) -> F64:
    a = pole(seconds, rate)
    return np.asarray(lfilter([1 - a], [1, -a], x, axis=0), np.float64)


def filters(sr: int, win: int) -> F64:
    """[bin, filter]: the triangles, the sum of each 1

    At 44100 Hz with a window of 1024, one of PLAIN_AT, bin 0 has 0.30, 0.19 and
    0.05 of the lowest three, which src/tempo/bandtracker.c leaves out. No other
    setting here has any. The shipped weights were fitted and judged so: the next
    fit should set out[0] to 0 before the division."""
    n = BANDS * PER_BAND
    bins, width = np.arange(win // 2 + 1) * sr / win, sr / win
    mid = LOWEST_HZ * (HIGHEST_HZ / LOWEST_HZ) ** (np.arange(-1, n + 1) / n)
    out = np.zeros((len(bins), n))
    for f in range(n):
        m = mid[f + 1]
        low, high = min(mid[f], m - width), max(mid[f + 2], m + width)
        out[:, f] = np.maximum(np.minimum((bins - low) / (m - low), (high - bins) / (high - m)), 0)
    return out / out.sum(0)


@cache
def setting(sr: int, win: int, hop: int) -> Setting:
    rate = sr / hop
    periods = PERIODS * rate
    rise = max(int(RISE_TIME * rate + 0.5), 1)
    return Setting(win, hop, sr, rate, rise, LATENCY_WINDOW * win / hop + LATENCY_RISE * rise,
                   periods, int(4.3 * periods[-1]) + 2, filters(sr, win))


def read(path: str) -> F64:
    x, rate = soundfile.read(path, dtype="float64", always_2d=True)
    assert rate == HOME[0], path
    return np.asarray(x[:LONGEST * rate].mean(1), np.float64)


def roots(sound: F64, on: Setting) -> F64:
    """[hop, filter]: the square roots of the filtered magnitudes"""
    x = sound.astype(aubio.float_type)
    pv = aubio.pvoc(on.win, on.hop)
    return np.array([np.sqrt(pv(x[i:i + on.hop]).norm @ on.filters) for i in range(0, len(x) - on.hop + 1, on.hop)])


def made(kind: str, rng: np.random.Generator, sr: int) -> tuple[F64, F64]:
    """a rhythm as plain as no recording is, and its beats: the click or the
    drum of a metronome, a loop of kick and snare, a swung eighth after each beat,
    or a kick on each beat with louder hi-hats between them"""
    def noise(seconds: float, decay: float) -> F64:
        n = int(seconds * sr)
        return rng.uniform(-1, 1, n) * np.exp(-np.arange(n) / sr * decay)

    def tone(seconds: float, low: float, fall: float, speed: float, decay: float) -> F64:
        s = np.arange(int(seconds * sr)) / sr
        turns = np.cumsum(low + fall * np.exp(-s * speed)) / sr
        return np.asarray(np.sin(2 * np.pi * turns) * np.exp(-s * decay), np.float64)

    seconds = 20
    slowest, fastest = {"clicks": (58, 206), "loop": (70, 180)}.get(kind, (70, 150))
    bpm = float(np.exp(rng.uniform(np.log(slowest), np.log(fastest))))
    beats = np.arange(rng.uniform(0, 1), seconds, 60 / bpm)
    x = np.zeros(seconds * sr)

    def put(at: F64, sound: F64, level: float) -> None:
        for i in (at * sr).astype(np.int64):
            x[i:i + len(sound)] += level * sound[:len(x[i:])]

    if kind == "clicks":
        sound = rng.integers(3)
        if sound == 0:
            click = noise(rng.uniform(0.005, 0.03), rng.uniform(0, 300))
        elif sound == 1:
            click = tone(0.03, rng.uniform(400, 2000), 0, 1, 200)
        else:
            click = tone(0.2, 50, rng.uniform(50, 200), rng.uniform(20, 35), rng.uniform(15, 40))
        put(beats, click, 1)
    elif kind == "loop":
        drum = tone(0.2, 50, rng.uniform(50, 200), rng.uniform(20, 35), rng.uniform(12, 30))
        # on every beat, or in turn with the snare
        put(beats[::rng.integers(1, 3)], drum, 1)
        put(beats[1::2], noise(0.2, rng.uniform(15, 40)), rng.uniform(0.2, 0.8))
        hat = np.diff(noise(0.05, rng.uniform(60, 120)))
        put(beats, hat, rng.uniform(0, 0.4))
        if bpm < 140:
            put(beats + 0.5 * 60 / bpm, hat, rng.uniform(0, 0.4))
    elif kind == "swing":
        put(beats, noise(0.15, rng.uniform(12, 40)), 1)
        put(beats + 2 / 3 * 60 / bpm, noise(0.15, rng.uniform(12, 40)), rng.uniform(0.3, 0.8))
    else:
        put(beats, tone(0.4, 50, rng.uniform(70, 300), rng.uniform(20, 35), rng.uniform(2.5, 18)), 1)
        put(beats, noise(0.01, 500), rng.uniform(0, 0.3))
        put(beats + 0.5 * 60 / bpm, np.diff(noise(0.06, 70)), rng.uniform(0.1, 0.8))
        if rng.random() < 0.5:
            put(beats[1::2], noise(0.2, 18), rng.uniform(0, 0.4))
            put(beats + 0.75 * 60 / bpm, np.diff(noise(0.03, 150)), rng.uniform(0, 0.8))
    if rng.random() < 0.5:
        x += rng.uniform(-1e-3, 1e-3, len(x))
    return x, beats


def band_flux(root: F64, on: Setting) -> tuple[F64, F64]:
    """[hop, band]: the flux and the level"""
    rise = np.zeros_like(root)
    rise[on.rise:] = np.maximum(root[on.rise:] - root[:-on.rise], 0)
    flux, level = (v.reshape(len(root), BANDS, PER_BAND).mean(2) for v in (rise, root))
    return np.maximum(flux - smooth(flux, MEAN_TIME, on.rate), 0), level


def marked_period(beats: F64, at: F64, rate: float) -> F64:
    """the median of the five intervals between beats around each time, in hops"""
    d, out = np.diff(beats), np.full(len(at), np.nan)
    for i, t in enumerate(at):
        k = int(np.searchsorted(beats, t))
        near = d[max(0, k - 3):k + 2]
        if len(near) >= 2:
            out[i] = np.median(near) * rate
    return out


def make_clip(group: str, root: F64, beats: F64, on: Setting, cut: float = 0) -> Clip:
    flux, level = band_flux(root, on)
    rate, maxlag = on.rate, on.maxlag
    step = int(ESTIMATE * rate + 0.5)
    ends = np.arange(step, len(root) + 1, step * EVERY)
    at = ends / rate
    period = marked_period(beats, at, rate)
    if cut:
        # what the second song has, not the beats on both sides of the cut
        period = marked_period(beats[beats >= cut], at, rate)
        period[at < cut + 1] = np.nan
    else:
        period[at < 1] = np.nan
    k = ends - 1
    total = smooth(level, TRAIT_TIME, rate)[k]
    s = total.sum(1, keepdims=True) + 1e-9
    mean, power = smooth(flux, TRAIT_TIME, rate)[k], smooth(flux * flux, TRAIT_TIME, rate)[k]
    traits = np.concatenate([4 * total / s - 1, 20 * mean / s - 0.5, 0.5 * np.sqrt(power) / (mean + 1e-9) - 0.75], 1)
    a = pole(TEMPO_TIME, rate)
    late = np.zeros((maxlag + 1, len(flux), BANDS))
    for lag in range(min(maxlag + 1, len(flux))):
        late[lag, lag:] = flux[:len(flux) - lag]
    lags = np.empty((len(ends), len(LAGGED), maxlag + 1), np.float32)
    for i, (p, q) in enumerate(LAGGED):
        products = (flux[:, p] * late[:, :, q] + flux[:, q] * late[:, :, p]) / 2
        lags[:, i] = np.asarray(lfilter([1], [1, -a], products, axis=1))[:, k].T
    return Clip(on, group, flux, traits, lags, at, period, beats)


def hats() -> F64:
    """[tempo, knot]: evenly spaced over the logarithm, the slowest tempo first"""
    place = np.linspace(KNOTS - 1, 0, TEMPOS)
    return np.maximum(0, 1 - np.abs(place[:, None] - np.arange(KNOTS)))


def tempo_features(c: Clip, k: I64) -> F32:
    """[estimate, tempo, feature]"""
    lags = c.lags[k].astype(np.float64)
    power = np.stack([np.sqrt(lags[:, p, 0] * lags[:, q, 0]) for p, q in LAGGED], 1)
    sums = np.concatenate([np.zeros(lags.shape[:2] + (1,)), np.cumsum(lags, 2)], 2)
    near = np.zeros((len(k), TEMPOS, len(LAGGED), len(MULTIPLES)))
    for i, period in enumerate(c.on.periods):
        for m, multiple in enumerate(MULTIPLES):
            lag = multiple * period
            low, high = max(int(np.ceil(lag * (1 - AROUND) - 0.5)), 1), min(int(lag * (1 + AROUND) + 0.5), c.on.maxlag)
            if low <= high:
                near[:, i, :, m] = (sums[:, :, high + 1] - sums[:, :, low]) / (high - low + 1)
    near /= np.where(power > 0, power, np.inf)[:, None, :, None]
    traits = c.traits[k][:, None, :] * OCTAVES[None, :, None]
    knots = np.broadcast_to(hats(), (len(k), TEMPOS, KNOTS))
    near = near.reshape(len(k), TEMPOS, len(LAGGED) * len(MULTIPLES))
    return np.concatenate([near, knots, traits, traits * OCTAVES[None, :, None]], 2).astype(np.float32)


def phase_features(c: Clip, k: I64) -> F32:
    """[estimate, phase, feature]: the real parts of the bins turned to each
    phase, [band, harmonic], then the imaginary parts"""
    h = np.arange(HARMONICS + 1)
    turn = np.exp(-2j * np.pi * h * np.arange(PHASES)[:, None] / PHASES)
    out = np.empty((len(k), PHASES, 2 * BANDS * HARMONICS), np.float32)
    for n, i in enumerate(k):
        end = round(c.at[i] * c.on.rate)
        recent = c.flux[max(0, end - c.on.maxlag - 1):end][::-1]
        age = np.arange(len(recent))
        wave = pole(PHASE_TIME, c.on.rate) ** age * np.exp(2j * np.pi * h[:, None] * (age + c.on.latency) / c.period[i])
        bins = wave @ recent                                # [harmonic, band]
        bins = (bins[1:] / (wave[0].real @ recent + 1e-9)).T
        z = (bins[None] * turn[:, None, 1:]).reshape(PHASES, -1)
        out[n] = np.concatenate([z.real, z.imag], 1)
    return out


def tempo_lessons(c: Clip) -> tuple[F32, F64]:
    periods = c.on.periods
    k = np.flatnonzero((c.period > periods[0] * 0.98) & (c.period < periods[-1] * 1.02))
    off = np.log(periods[None] / c.period[k][:, None])
    return tempo_features(c, k), np.exp(-0.5 * (off / 0.025) ** 2)


def phase_lessons(c: Clip) -> tuple[F32, F64]:
    i = np.searchsorted(c.beats, c.at, side="right") - 1
    ok = (i >= 1) & (i + 1 < len(c.beats)) & ~np.isnan(c.period)
    i = np.clip(i, 0, len(c.beats) - 2)
    length = c.beats[i + 1] - c.beats[i]
    # the beat that the time is in has about the period of those around it
    with np.errstate(invalid="ignore"):
        k = np.flatnonzero(ok & (np.abs(length * c.on.rate / c.period - 1) < 0.15))
    off = np.arange(PHASES) / PHASES - ((c.at - c.beats[i]) / length)[k][:, None]
    off -= np.round(off)
    return phase_features(c, k), np.exp(-0.5 * (off / 0.03) ** 2)


def fit(lessons: list[tuple[F32, F64]], shares: list[float], l2: float) -> F64:
    """the weights of the softmax regression; shares: what each clip counts"""
    used = [i for i, (x, _) in enumerate(lessons) if len(x)]
    x = np.concatenate([lessons[i][0] for i in used])
    y = np.concatenate([lessons[i][1] for i in used])
    w = np.concatenate([np.full(len(lessons[i][0]), shares[i] / len(lessons[i][0])) for i in used])
    y /= y.sum(1, keepdims=True)
    w /= w.sum()
    n, choices, size = x.shape
    flat = x.reshape(-1, size)

    def loss(v: F64) -> tuple[float, F64]:
        s = (flat @ v.astype(np.float32)).reshape(n, choices).astype(np.float64)
        s -= s.max(1, keepdims=True)
        p = np.exp(s)
        z = p.sum(1, keepdims=True)
        slope = flat.T @ (w[:, None] * (p / z - y)).ravel().astype(np.float32)
        value = -float((w[:, None] * y * (s - np.log(z))).sum()) + l2 * float(v @ v)
        return value, slope.astype(np.float64) + 2 * l2 * v

    r = minimize(loss, np.zeros(size), jac=True, method="L-BFGS-B", options={"maxiter": 300})
    print(f"{n} lessons, {size} weights, loss {r.fun:.4f}", flush=True)
    return np.asarray(r.x, np.float64)


def write_header(path: str, tempo: F64, phase: F64, counts: dict[str, int]) -> None:
    lags, knots, traits = np.split(tempo.astype(np.float32),
                                   np.cumsum([len(LAGGED) * len(MULTIPLES), KNOTS]))
    guard = "AUBIO_BANDTRACKER_WEIGHTS_H"
    shapes = phase.astype(np.float32).reshape(2, BANDS, HARMONICS)
    human = ("raveform", "brid", "candombe", "made")
    used = {"fma": sum(n for style, n in counts.items() if style not in human), **{s: counts[s] for s in human}}
    sizes = {"BANDS": BANDS, "LAGGED": len(LAGGED), "MULTIPLES": len(MULTIPLES), "TEMPOS": TEMPOS, "KNOTS": KNOTS,
             "TRAITS": TRAITS, "HARMONICS": HARMONICS, "FASTEST": FASTEST, "AROUND": AROUND, "TRAIT_BPM": TRAIT_BPM}
    lines = ["/* generated by scripts/tempo/train.py: do not edit */",
             '/* The weights of the band tracker, the "default" tempo method.', "", (PROVENANCE % used).rstrip(), "*/",
             "", f"#ifndef {guard}", f"#define {guard}", ""]
    lines += [ch.define(f"BANDTRACKER_{k}", v) for k, v in sizes.items()]
    lines += ["", "/* the multiples of a period the correlations are read around */",
              ch.carr("bandtracker_multiples", "float", MULTIPLES, per_line=6),
              "/* what each correlation counts at each of them */",
              ch.carr2("bandtracker_lag_weights", list(lags.reshape(len(LAGGED), -1))),
              "/* the preference for a tempo, from the slowest */",
              ch.carr("bandtracker_knots", "float", knots, per_line=6),
              "/* what the traits add, times the octaves from TRAIT_BPM and their square */",
              ch.carr2("bandtracker_traits", list(traits.reshape(2, TRAITS))),
              "/* the shape of each band over the beat, at 1 to HARMONICS times its",
              "   frequency: the real and the imaginary part */",
              ch.carr2("bandtracker_shapes_re", list(shapes[0])),
              ch.carr2("bandtracker_shapes_im", list(shapes[1])), ch.end(guard)]
    with open(path, "w") as fo:
        fo.write("\n".join(lines) + "\n")


def main(listing: str, header: str) -> None:
    home = setting(*HOME)
    clips: list[Clip] = []
    songs: list[tuple[F64, F64]] = []
    counts = dict.fromkeys(SHARES, 0)
    with open(listing) as fi:
        rows = [line.rstrip("\n").split("\t") for line in fi]
    for group, sound, marks in rows:
        with open(marks) as fi:
            beats = np.array([float(line.split()[0]) for line in fi if line.strip()], np.float64)
        assert len(beats) > 1, marks
        root = roots(read(sound), home)
        counts[group] += 1
        clips.append(make_clip(group, root, beats, home))
        early = beats[beats < CUT]
        if group != "raveform" and len(root) >= CUT * home.rate and len(early) >= 12:
            songs.append((root[:int(CUT * home.rate)], early))
    rng = np.random.default_rng(7)
    plain: list[Clip] = []
    for kind in KINDS:
        for n in range(MADE):
            for into, on in ((clips, home), (plain, setting(*PLAIN_AT[n % len(PLAIN_AT)]))):
                x, beats = made(kind, rng, on.sr)
                into.append(make_clip("made", roots(x, on), beats, on))
                counts["made"] += 1
    songs_from = len(clips)
    order = np.random.default_rng(20261231).permutation(len(songs))
    for a, b in zip(order, np.roll(order, -1), strict=True):
        (ra, ba), (rb, bb) = songs[a], songs[b]
        clips.append(make_clip("cuts", np.concatenate([ra, rb]), np.concatenate([ba, bb + CUT]), home, CUT))
    print(counts, len(songs), "cuts", flush=True)
    sizes = {**counts, "made": len(plain)}
    shares = [SHARES[c.group] / sizes[c.group] for c in clips[:songs_from]]
    cuts = [CUTS_SHARE * sum(shares) / max(len(songs), 1)] * len(songs)
    more = [PLAIN_SHARE / len(plain)] * len(plain)
    tempo = fit([tempo_lessons(c) for c in clips + plain], shares + cuts + more, TEMPO_L2)
    phase = fit([phase_lessons(c) for c in clips[:songs_from]], shares, PHASE_L2)
    write_header(header, tempo, phase, counts)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2] if len(sys.argv) > 2
         else os.path.join(ROOT, "src", "tempo", "bandtracker_weights.h"))
