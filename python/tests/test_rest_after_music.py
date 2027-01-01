"""When the music stops, every class comes to rest: what it gives then has no old music in it.

Each case below plays music to one object and stops it at many places, each time for digital silence or faint noise.
Soon after each stop, every output and every getter has to be at rest. That is one of these:

- quiet: at most a hundredth of the largest value it had in the music. A normalised output isn't, as it is as large
  for the faintest sound as for music;
- in NOT_ZERO: what a new object gives for the same silence, with the reason why this isn't about 0;
- in SMALL: at most this share of the largest value, with the reason why it isn't less;
- in HELD: it doesn't change, with the reason why it is kept.

A getter with a setter of its own name is a setting and isn't read. A new class has to become a case, or go to
WITHOUT_MEMORY; a new getter is read by itself."""
from collections.abc import Callable

import numpy as np
import numpy.typing as npt
import pytest
from livebeat_model import made_up_model

import aubio

SR, HOP, WIN = 30000, 500, 4096
Samples = npt.NDArray[np.floating]
Values = dict[str, npt.NDArray[np.float64]]
Step = Callable[[Samples], Values]
# an object, and the function that takes a hop and returns the outputs by name
Made = tuple[object, Step]

# What they give depends on nothing but their input. chroma, mfcc and filterbank are cases all the same: their input
# is the spectrum of a window, and it is seen here what they make of a faint one.
WITHOUT_MEMORY = {"cvec", "dct", "fft", "fvec"}

# Settings, and what follows from them, that have no setter of the same name.
SETTINGS = {"get_prior_width", "get_fmin", "get_fmax", "get_kick_delay", "get_coeffs", "get_samplerate",
            "get_feedforward", "get_feedback"}
ARGUMENTS = {("sections", "get_probability"): range(4)}

LAST = "the time of the last one"
SONG = "what the song was, until there is other music: see set_silence()"
# (class or case, output or getter): why it is kept
HELD = {
    ("tempo", "get_last"): LAST, ("tempo", "get_last_s"): LAST, ("tempo", "get_last_ms"): LAST,
    ("tempo", "get_last_tatum"): LAST,
    ("tempo", "get_bpm"): SONG, ("tempo", "get_period"): SONG, ("tempo", "get_period_s"): SONG,
    ("tempo", "get_bar_beat"): SONG, ("tempo", "get_bar_position"): SONG, ("tempo", "get_bar_confidence"): SONG,
    ("livebeat", "get_last"): LAST, ("livebeat", "get_last_s"): LAST,
    ("livebeat", "get_last_ms"): LAST, ("livebeat", "get_count"): "a count",
    ("livebeat", "get_bpm"): SONG, ("livebeat", "get_period_s"): SONG,
    ("livebeat", "get_position"): "the last beat, as get_bar_position() of tempo",
    ("onset", "get_last"): LAST, ("onset", "get_last_s"): LAST, ("onset", "get_last_ms"): LAST,
    ("sections", "output"): SONG, ("sections", "get_probability"): SONG, ("sections", "get_intensity"): SONG,
    ("sections", "get_riser"): SONG, ("sections", "get_section"): SONG, ("sections", "get_breakdown"): SONG,
    ("sections", "get_features"): SONG, ("sections", "get_beats"): "a count",
    ("drums", "get_kick_features"): "of the last kick that was classified",
}
SEEN = "it has no threshold and describes the faintest sound, too"
PERIODIC = "how periodic the window is, whatever its level: see get_confidence()"
# (class or case, output or getter): why it isn't 0 at rest
NOT_ZERO = {
    **{(f"pitch {m}", "get_confidence"): PERIODIC for m in ("yinfft", "yin", "yinfast", "specacf", "fcomb",
                                                                       "schmitt")},
    ("onset superflux", "get_descriptor"): SEEN,
    ("notefinder", "get_level"): "in dB", ("notefinder", "get_positions"): "-1 is no note",
    ("notefinder", "get_spectrum"): SEEN,
    ("specdesc", "output"): SEEN, ("specdesc", "get_descriptor"): SEEN,
    ("chroma", "output"): SEEN, ("mfcc", "output"): "the logarithm of the power",
}
NETWORK = "the output of a network, which is rarely 0"
# (class or case, output or getter): the largest share, from how many seconds after the music, and why it isn't less
SMALL = {
    ("onset", "get_thresholded_descriptor"): (0., 0., "below 0, as the mean of the last while is taken off"),
    # it goes on with the rhythm for 3 or 4 s
    **{(f"tempo beatnn{hold}", f"get_{name}"): (.5, 5., NETWORK) for hold in ("", " no hold")
       for name in ("activation", "downbeat_activation")},
    # the made-up one hardly hears whether there is sound
    ("livebeat", "get_activation"): (1., 0., NETWORK),
    ("notefinder nn", "get_activations"): (.2, 0., NETWORK),
    ("pitch mcomb", "get_confidence"): (.5, 0., "that of the noise, whose steady level it learns for some seconds"),
    ("pcen", "output"): (.2, 0., "its gain brings up the faintest sound, too"),
}


def play(seconds: float) -> Samples:
    """Four kicks a bar at 124 bpm, a hi-hat between them, a chord, and a melody without gaps."""
    t = np.arange(int(seconds * SR)) / SR
    beat = 60 / 124
    kick, hat, step = t % beat, (t + beat / 2) % beat, (t / beat).astype(int)
    x = .5 * np.exp(-kick / .08) * np.sin(2 * np.pi * 55 * kick)
    x += .1 * np.exp(-hat / .03) * np.random.default_rng(1).standard_normal(len(t))
    root = 220 * 2 ** (np.array([0, 5, 7, 3])[step // 4 % 4] / 12)
    x += sum(.05 * np.sin(2 * np.pi * root * r * t) for r in (1, 1.26, 1.5))
    x += .2 * np.sin(2 * np.pi * 2 * root * 2 ** (np.array([0, 3, 7, 10])[step % 4] / 12) * t)
    return x.astype(aubio.float_type)


def faint(seconds: float) -> Samples:
    """Noise at -100 dB, below the silence threshold of every class that has one."""
    x = 1e-5 * np.random.default_rng(2).standard_normal(int(seconds * SR) // HOP * HOP)
    return x.astype(aubio.float_type)


def hops(x: Samples) -> list[Samples]:
    return [x[i:i + HOP] for i in range(0, len(x) - HOP + 1, HOP)]


def as_values(v: object) -> npt.NDArray[np.float64]:
    return np.array(v, dtype=np.float64).ravel()


class Case:
    """An object, and how a hop goes into it. rest is how long it may take to come to rest, in seconds: about a window
    by default."""

    def __init__(self, name: str, make: Callable[[], Made], rest: float = .2) -> None:
        self.name, self.make, self.rest = name, make, rest
        self.cls = name.split()[0]

    def getters(self) -> list[str]:
        cls = getattr(aubio, self.cls)
        names = [n for n in dir(cls) if n.startswith(("get_", "is_")) and n not in SETTINGS]
        return [n for n in names if not hasattr(cls, "set_" + n.removeprefix("get_"))]

    def at_rest(self, key: str, value: npt.NDArray[np.float64], before: npt.NDArray[np.float64] | None,
                new: npt.NDArray[np.float64], peak: float, seconds: float) -> bool:
        """before is the value of the hop before, new that of a new object, peak the largest in the music, seconds the
        time since the music"""
        for name in (self.name, self.cls):
            if (name, key) in HELD:
                return before is None or np.array_equal(value, before)
            if (name, key) in SMALL:
                share, after, _ = SMALL[name, key]
                # with a share of 0, any value below 0 is right
                largest = np.abs(value).max() if share else value.max()
                return seconds < after or float(largest) <= share * peak
        if np.abs(value).max() <= .01 * peak:
            return True
        same = bool(np.all(np.abs(value - new) <= .01 * max(peak, np.abs(new).max())))
        return same and ((self.cls, key) in NOT_ZERO or (self.name, key) in NOT_ZERO)

    def read(self, o: object) -> Values:
        return {n: as_values([getattr(o, n)(i) for i in ARGUMENTS[self.cls, n]] if (self.cls, n) in ARGUMENTS
                             else getattr(o, n)()) for n in self.getters()}


def direct(cls: str, *args: object, **settings: object) -> Callable[[], Made]:
    def make() -> Made:
        o = getattr(aubio, cls)(*args)
        for name, value in settings.items():
            getattr(o, "set_" + name)(value)
        return o, lambda hop: {"output": as_values(o(hop))}
    return make


def of_spectra(cls: str, win: int, *args: object, **settings: object) -> Callable[[], Made]:
    """The object takes the spectra of a phase vocoder."""
    def make() -> Made:
        o, pv = getattr(aubio, cls)(*args), aubio.pvoc(win, HOP)
        for name, value in settings.items():
            getattr(o, "set_" + name)(value)
        return o, lambda hop: {"output": as_values(o(pv(hop)))}
    return make


def make_tempo(method: str, **settings: object) -> Callable[[], Made]:
    """with the tatums"""
    def make() -> Made:
        o = aubio.tempo(method, WIN, HOP, SR)
        for name, value in settings.items():
            getattr(o, "set_" + name)(value)
        return o, lambda hop: {"output": as_values(o(hop)), "was_tatum": as_values(o.was_tatum())}
    return make


def make_notes(release_drop: float) -> Callable[[], Made]:
    """with the note that is on after the hop, which no getter tells"""
    def make() -> Made:
        o, on = aubio.notes("default", 2048, HOP, SR), [0.]
        o.set_release_drop(release_drop)

        def step(hop: Samples) -> Values:
            out = o(hop)
            if out[2]:
                assert out[2] == on[0], "a note ended that wasn't on"
                on[0] = 0.
            if out[0]:
                on[0] = float(out[0])
            return {"output": as_values(out), "on": as_values(on)}
        return o, step
    return make


def make_drums() -> Made:
    o, pv = aubio.drums(1024, HOP, SR), aubio.pvoc(1024, HOP)
    return o, lambda hop: {"output": as_values(o.do_kick(pv(hop), hop))}


def make_sections() -> Made:
    o, beats = aubio.sections(1024, HOP, SR), aubio.tempo("specflux", WIN, HOP, SR)

    def step(hop: Samples) -> Values:
        beats(hop)
        return {"output": as_values(o(hop, beats))}
    return o, step


def make_livebeat() -> Made:
    o = aubio.livebeat(made_up_model(), HOP, SR)
    return o, lambda hop: {"output": as_values(o(hop))}


def make_pvoc() -> Made:
    o = aubio.pvoc(1024, HOP)

    def step(hop: Samples) -> Values:
        grain = o(hop)
        return {"norm": as_values(grain.norm), "rdo": as_values(o.rdo(grain))}
    return o, step


def make_tss() -> Made:
    o, pv = aubio.tss(1024, HOP), aubio.pvoc(1024, HOP)

    def step(hop: Samples) -> Values:
        transient, steady = o(pv(hop))
        return {"transient": as_values(transient.norm), "steady": as_values(steady.norm)}
    return o, step


def make_filterbank() -> Made:
    o, pv = aubio.filterbank(40, 1024), aubio.pvoc(1024, HOP)
    o.set_mel_coeffs(SR, 0, SR / 2)
    return o, lambda hop: {"output": as_values(o(pv(hop)))}


def make_pcen(time_constant: float) -> Callable[[], Made]:
    def make() -> Made:
        o, (_, bands) = aubio.pcen(40, HOP, SR), make_filterbank()
        o.set_time_constant(time_constant)
        return o, lambda hop: {"output": as_values(o(bands(hop)["output"].astype(aubio.float_type)))}
    return make


def make_filter(kind: str) -> Callable[[], Made]:
    def make() -> Made:
        o = aubio.digital_filter({"a": 7, "c": 5, "biquad": 3}[kind])
        if kind == "biquad":
            o.set_biquad(0.85, -1.7, 0.85, -1.68, 0.72)
        else:
            getattr(o, f"set_{kind}_weighting")(48000)
        return o, lambda hop: {"output": as_values(o(hop))}
    return make


ONSETS = ["default", "energy", "complex", "phase", "wphase", "specdiff", "kl", "mkl", "specflux", "superflux",
          "old_default"]
CASES = [
    # the beat goes on for 2 s
    Case("tempo default", make_tempo("default"), 2.1),
    Case("tempo beatnn", make_tempo("beatnn"), 2.1),
    Case("tempo complex slow advanced", make_tempo("complex", fast_response=0, phase_advance_s=.1), 2.1),
    # until a beat is silent: at 93 bpm, which this one reads after some stops, and at 124 bpm
    Case("tempo default no hold", make_tempo("default", hold_s=0), .7),
    Case("tempo beatnn no hold", make_tempo("beatnn", hold_s=0), .6),
    Case("tempo complex slow advanced no hold",
         make_tempo("complex", hold_s=0, fast_response=0, phase_advance_s=.1), .6),
    *(Case(f"onset {m}", direct("onset", m, 1024, HOP, SR)) for m in ONSETS),
    Case("onset default minioi", direct("onset", "default", 1024, HOP, SR, minioi_s=2.)),
    *(Case(f"pitch {m}", direct("pitch", m, 2048, HOP, SR))
      for m in ["yinfft", "yin", "yinfast", "pyinfft", "mcomb", "fcomb", "schmitt", "specacf"]),
    Case("notes", make_notes(10.)),
    # only silence ends its notes
    Case("notes long", make_notes(200.)),
    Case("notefinder nn", of_spectra("notefinder", WIN, WIN, SR), .3),
    Case("notefinder dsp", of_spectra("notefinder", WIN, WIN, SR, frontend="dsp"), .3),
    Case("notefinder dsp smooth", of_spectra("notefinder", WIN, WIN, SR, frontend="dsp", smoothing=.99), .3),
    # a few snares come in the first 0.8 s, see drums.h
    Case("drums", make_drums, .8),
    Case("sections", make_sections, .6),
    # it goes on for 2 s, see set_hold_s()
    Case("livebeat", make_livebeat, 2.1),
    Case("pvoc", make_pvoc),
    *(Case(f"specdesc {m}", of_spectra("specdesc", 1024, m, 1024))
      for m in [*ONSETS[:-1], "centroid", "spread", "skewness", "kurtosis", "slope", "decrease", "rolloff",
                "flatness"]),
    Case("tss", make_tss),
    Case("chroma", of_spectra("chroma", WIN, WIN, SR)),
    Case("filterbank", make_filterbank),
    Case("mfcc", of_spectra("mfcc", 1024, 1024, 40, 13, SR)),
    Case("pcen", make_pcen(.4)),
    Case("pcen slow", make_pcen(30.)),
    *(Case(f"digital_filter {k}", make_filter(k)) for k in ["a", "c", "biquad"]),
]


def test_every_class_is_here() -> None:
    classes = {n for n in dir(aubio) if isinstance(getattr(aubio, n), type) and not n.startswith("_")
               and getattr(aubio, n).__module__.startswith("aubio")}
    assert {c.cls for c in CASES} | WITHOUT_MEMORY == classes


def test_the_lists_name_what_there_is() -> None:
    names = {(c.cls, g) for c in CASES for g in c.getters()} | {(c.name, g) for c in CASES for g in c.getters()}
    listed = {*HELD, *NOT_ZERO, *SMALL}
    assert {k for k in listed if k[1].startswith(("get_", "is_"))} <= names


@pytest.mark.parametrize("case", CASES, ids=lambda c: c.name)
def test_rest_after_music(case: Case) -> None:
    music = play(16)
    o, step = case.make()
    first, tail = round(case.rest * SR / HOP), round(case.rest * SR / HOP) + 12
    # what a new object gives for each kind of silence
    silences = [np.zeros(8 * SR, dtype=aubio.float_type), faint(8)]
    new: list[list[Values]] = []
    for silence in silences:
        fresh, fresh_step = case.make()
        new.append([fresh_step(hop) | case.read(fresh) for hop in hops(silence)])
    peak: dict[str, float] = {}
    faults: dict[str, str] = {}
    at = stop = 0
    rng = np.random.default_rng(3)
    # the silences after the last two are 7 s long, as something could come back later
    lengths = [int(n) for n in rng.integers(20, 70, 18)] + [200]
    for stop, length in enumerate([*lengths, 40]):
        end = at + length * HOP
        piece = music[at:end].copy()
        # it ends at any place of a hop, at once or with a fade
        cut, fade = int(rng.integers(0, HOP)), int(rng.integers(1, 1000))
        env = np.clip((len(piece) - cut - np.arange(len(piece))) / fade, 0, 1)
        for hop in hops((piece * env).astype(aubio.float_type)):
            out = step(hop) | case.read(o)
            for key, value in out.items():
                assert np.isfinite(value).all(), (stop, key, value[:4])
                peak[key] = max(peak.get(key, 0.), float(np.abs(value).max()))
        at = end % (len(music) - 200 * HOP)
        kind = stop % 2 if stop < len(lengths) - 1 else stop - len(lengths) + 1
        last = tail if stop < len(lengths) - 1 else 7 * SR // HOP
        before: Values = {}
        for i, hop in enumerate(hops(silences[kind])[:last]):
            out = step(hop) | (case.read(o) if i >= first - 1 else {})
            if i < first:
                out = out if i == first - 1 else {}
            else:
                for key, value in out.items():
                    assert np.isfinite(value).all(), (stop, i, key, value[:4])
                    rest = new[kind][i][key]
                    if not case.at_rest(key, value, before.get(key), rest, peak[key], i * HOP / SR):
                        faults.setdefault(key, f"stop {stop}, {['zeros', 'faint noise'][kind]}, {i * HOP / SR:.2f} s: "
                                          f"{value[:4]}, a new object {rest[:4]}, largest in music {peak[key]:.3g}")
            before = out
    assert not faults, "\n".join(f"{case.name} {k}: {v}" for k, v in faults.items())


@pytest.mark.parametrize("bad", [np.nan, np.inf])
@pytest.mark.parametrize("case", CASES, ids=lambda c: c.name)
def test_broken_hop_is_silence(case: Case, bad: float) -> None:
    """A hop with a NaN or an infinity gives what a hop of zeros gives, then and later: at the start, in the music and
    in silence. Only a filter gives the broken value back, and finite ones again after it."""
    x = np.concatenate([play(2.5), np.zeros(SR, dtype=aubio.float_type)])
    (o, step), (ref, ref_step) = case.make(), case.make()
    for i, hop in enumerate(hops(x)):
        zeros = hop
        if i in (0, 60, 61, 100, 190):
            hop, zeros = hop.copy(), np.zeros(HOP, dtype=aubio.float_type)
            hop[123] = bad
        out, expected = step(hop) | case.read(o), ref_step(zeros) | case.read(ref)
        if case.cls == "digital_filter":
            assert np.isfinite(out["output"]).all() or i in (0, 60, 61, 100, 190), i
            continue
        for key in out:
            if (case.cls, key) == ("drums", "get_kick_features"):
                # it takes the other samples of such a hop
                assert np.isfinite(out[key]).all(), i
                continue
            assert np.array_equal(out[key], expected[key]), (i, key, out[key][:4], expected[key][:4])
