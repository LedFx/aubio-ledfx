#!/usr/bin/env python3
"""Do two builds of aubio's Python module give the same results, to the bit?

    python tools/compare_bindings.py BASE_PYTHON HEAD_PYTHON

Each interpreter has its own build of aubio, for the same processor, and both
have the same numpy. The results of the functions are compared, then every class
analyzes a few sounds: after each call the array it returned and the values of
all its getters are compared. The exit code is 1 if a value differs, and the
first one that does is printed.
"""

from __future__ import annotations

import argparse
import hashlib
import subprocess
import sys
import warnings
from collections.abc import Callable, Iterator, Sequence
from itertools import chain, zip_longest
from typing import IO, TYPE_CHECKING, NamedTuple

# numpy and aubio are imported where they are used, so that comparing runs
# under a Python that has neither.
if TYPE_CHECKING:
    import numpy as np
    from numpy.typing import NDArray

    import aubio

    Array = NDArray[np.float32]

SECONDS = 3
# samplerate, hop, window
SETTINGS = ((44100, 512, 1024), (30000, 500, 4096))


class Feed(NamedTuple):
    """What the objects get for one hop, each as contiguous or as strided
    arrays."""

    hop: Array
    window: Array
    spectrum: aubio.cvec
    bands: Array


class Subject(NamedTuple):
    name: str
    of: object
    # what each hop is given to, in this order
    calls: Sequence[Callable[[Feed], object]]


def sounds(samplerate: int) -> dict[str, Array]:
    import aubio
    import numpy as np

    length = SECONDS * samplerate
    time = np.arange(length) / samplerate
    noise = np.random.default_rng(239).uniform(-0.5, 0.5, length)
    impulse = np.zeros(length)
    impulse[length // 4] = 1
    beats = np.exp(-(time % 0.5) / 0.05)
    found = {
        "silence": np.zeros(length),
        "impulse": impulse,
        "sine": 0.5 * np.sin(2 * np.pi * 440 * time),
        "noise": noise,
        "bursts": beats * (noise + 0.4 * np.sin(2 * np.pi * 110 * time)),
    }
    return {name: sound.astype(aubio.float_type) for name, sound in found.items()}


def strided(array: Array) -> Array:
    return array.repeat(2)[::2]


def feeds(sound: Array, setting: tuple[int, int, int], stride: bool) -> Iterator[Feed]:
    import aubio
    import numpy as np

    samplerate, hop, window = setting
    vocoder = aubio.pvoc(window, hop)
    bank = aubio.filterbank(40, window)
    bank.set_mel_coeffs_slaney(samplerate)
    padded = np.concatenate([np.zeros(window, sound.dtype), sound])
    for end in range(window + hop, len(padded) + 1, hop):
        block = padded[end - hop : end]
        spectrum = vocoder(block)
        arrays = (block, padded[end - window : end], bank(spectrum))
        if stride:
            arrays = (strided(arrays[0]), strided(arrays[1]), strided(arrays[2]))
        yield Feed(arrays[0], arrays[1], spectrum, arrays[2])


def subjects(setting: tuple[int, int, int], tuned: bool) -> list[Subject]:
    """Every class, with its defaults or with other settings."""
    import aubio
    import numpy as np

    samplerate, hop, window = setting
    framing = (window, hop, samplerate)
    found: list[Subject] = []

    def add(of: object, *calls: Callable[[Feed], object]) -> None:
        kind = "other settings" if tuned else "default"
        found.append(Subject(f"{type(of).__name__} ({kind})", of, calls))

    cvec = aubio.cvec(window)

    def assign(feed: Feed) -> object:
        cvec.norm, cvec.phas = strided(feed.spectrum.norm), feed.spectrum.phas
        return cvec

    add(cvec, assign)

    fft = aubio.fft(window)
    add(fft, lambda feed: fft(feed.window), lambda feed: fft.rdo(feed.spectrum))

    pvoc = aubio.pvoc(window, hop)
    if tuned:
        pvoc.set_window("hamming")
    add(pvoc, lambda feed: pvoc(feed.hop), lambda feed: pvoc.rdo(feed.spectrum))

    filterbank = aubio.filterbank(40, window)
    filterbank.set_mel_coeffs(samplerate, 50, 8000)
    if tuned:
        filterbank.set_norm(0)
        filterbank.set_power(2)
        filterbank.set_mel_coeffs_htk(samplerate, 100, 9000)
    add(filterbank, lambda feed: filterbank(feed.spectrum))

    mfcc = aubio.mfcc(window, 40, 13, samplerate)
    if tuned:
        mfcc.set_power(2)
        mfcc.set_scale(0.5)
        mfcc.set_mel_coeffs(50, 8000)
    add(mfcc, lambda feed: mfcc(feed.spectrum))

    dct = aubio.dct(40 if tuned else 32)
    add(
        dct,
        lambda feed: dct(feed.bands[: dct.size]),
        lambda feed: dct.rdo(feed.bands[: dct.size]),
    )

    specdesc = aubio.specdesc("complex" if tuned else "default", window)
    if tuned:
        specdesc.set_samplerate(samplerate)
    add(specdesc, lambda feed: specdesc(feed.spectrum))

    pcen = aubio.pcen(40, hop, samplerate)
    if tuned:
        pcen.set_time_constant(0.3)
        pcen.set_smoothing(0.05)
        pcen.set_gain(0.9)
        pcen.set_bias(1.5)
        pcen.set_power(0.4)
        pcen.set_eps(1e-5)
    add(pcen, lambda feed: pcen(feed.bands))

    chroma = aubio.chroma(window, samplerate)
    if tuned:
        chroma.set_range(100, 2000)
        chroma.set_tuning(442)
    add(chroma, lambda feed: chroma(feed.spectrum))

    tss = aubio.tss(window, hop)
    if tuned:
        tss.set_threshold(0.2)
        tss.set_alpha(4)
        tss.set_beta(3)
    add(tss, lambda feed: tss(feed.spectrum))

    pitch = aubio.pitch("yin" if tuned else "default", *framing)
    if tuned:
        pitch.set_unit("midi")
        pitch.set_tolerance(0.3)
        pitch.set_silence(-60)
    add(pitch, lambda feed: pitch(feed.hop))

    onset = aubio.onset("hfc" if tuned else "default", *framing)
    if tuned:
        onset.set_default_parameters("energy")
        onset.set_awhitening(1)
        onset.set_compression(2)
        onset.set_silence(-60)
        onset.set_threshold(0.2)
        onset.set_minioi_ms(30)
        onset.set_delay_s(0.004)
        onset.set_low_latency(0)
    add(onset, lambda feed: onset(feed.hop))

    tempo = aubio.tempo("beatnn" if tuned else "default", *framing)
    if tuned:
        tempo.set_silence(-60)
        tempo.set_threshold(0.2)
        tempo.set_phase_advance_ms(20)
        tempo.set_bar_length(3)
        tempo.set_prior(100, 0.8)
        tempo.set_fast_response(0)
        tempo.set_tatum_signature(4)
        tempo.set_delay_ms(5)
    add(tempo, lambda feed: tempo(feed.hop))

    notes = aubio.notes("default", *framing)
    if tuned:
        notes.set_silence(-60)
        notes.set_minioi_ms(40)
        notes.set_release_drop(5)
    add(notes, lambda feed: notes(feed.hop))

    finder = aubio.notefinder(window, samplerate)
    if tuned:
        finder.set_frontend("dsp")
        finder.set_range(120, 1400)
        finder.set_tuning(442)
        finder.set_threshold(0.2)
        finder.set_release(0.5)
        finder.set_attack(0.4)
        finder.set_smoothing(0.4)
        finder.set_blur(0.2)
        finder.set_contrast(1.5)
        finder.set_exponent(0.7)
        finder.set_jump(1)
        finder.set_silence(-80)
    add(
        finder,
        lambda feed: finder(feed.spectrum),
        lambda feed: finder.do_activations(feed.spectrum, feed.bands[:12]),
    )

    drums = aubio.drums(*framing)
    if tuned:
        drums.set_threshold(1.5)
        drums.set_kick_threshold(0.2)
    kick_features = np.linspace(-1, 1, drums.KICK_NFEAT, dtype=aubio.float_type)
    add(
        drums,
        lambda feed: drums(feed.spectrum),
        lambda feed: drums.do_kick(feed.spectrum, feed.hop),
        lambda feed: drums.kick_probability(kick_features),
    )

    sections = aubio.sections(*framing)
    if tuned:
        sections.set_silence(-60)
        sections.set_provisional(True)
    beats = aubio.tempo("default", *framing)
    features = np.linspace(-1, 1, sections.NFEAT, dtype=aubio.float_type)

    def listen(feed: Feed) -> object:
        beats(feed.hop)
        return sections(feed.hop, beats)

    add(
        sections,
        listen,
        lambda feed: tuple(sections.get_probability(i) for i in range(4)),
        lambda feed: sections.do_features(features),
    )

    weighting = aubio.digital_filter(3 if tuned else 7)
    if tuned:
        weighting.set_biquad(0.8268, -1.6536, 0.8268, -1.6536, 0.6536)
    else:
        weighting.set_a_weighting(samplerate)
    add(weighting, lambda feed: weighting(feed.hop))
    return found


def written(value: object) -> str:
    """A value in full; of an array its type, shape and a hash."""
    import aubio
    import numpy as np

    if isinstance(value, tuple):
        return " ".join(written(item) for item in value)
    if isinstance(value, aubio.cvec):
        return f"{written(value.norm)} {written(value.phas)}"
    if isinstance(value, np.ndarray):
        digest = hashlib.sha256(value.tobytes()).hexdigest()[:16]
        return f"{value.dtype}{value.shape}:{digest}"
    if isinstance(value, float):
        return f"{type(value).__name__}:{value.hex()}"
    return f"{type(value).__name__}:{value}"


def getters(of: object) -> dict[str, Callable[[], object]]:
    # get_probability takes an argument
    names = [
        name
        for name in dir(of)
        if name.startswith(("get_", "is_")) and name != "get_probability"
    ]
    return {name: getattr(of, name) for name in names}


def class_results() -> Iterator[str]:
    for setting in SETTINGS:
        for name, sound in sounds(setting[0]).items():
            yield f"input {name}, {setting[0]} Hz\t={written(sound)}"
            for stride in (False, True):
                about = f"{setting}, {name}{', strided' if stride else ''}"
                every = [
                    (subject, getters(subject.of))
                    for tuned in (False, True)
                    for subject in subjects(setting, tuned)
                ]
                for number, feed in enumerate(feeds(sound, setting, stride)):
                    for subject, gets in every:
                        fields: list[str] = []
                        # each at once: the next call can write into the same array
                        for i, call in enumerate(subject.calls):
                            fields.append(f"call {i}={written(call(feed))}")
                            fields += [f"{get}={written(gets[get]())}" for get in gets]
                        yield "\t".join(
                            [f"{subject.name}, {about}, hop {number}", *fields]
                        )


def function_results() -> Iterator[str]:
    import aubio
    import numpy as np

    values = np.linspace(-200, 20000, 1000)
    ufuncs = (aubio.unwrap2pi, aubio.freqtomidi, aubio.miditofreq)
    scalars: dict[str, Callable[[float], object]] = {
        "hztomel": aubio.hztomel,
        "hztomel, htk": lambda x: aubio.hztomel(x, htk=True),
        "meltohz": aubio.meltohz,
        "meltohz, htk": lambda x: aubio.meltohz(x, htk=True),
        "hztomel_htk": aubio.hztomel_htk,
        "meltohz_htk": aubio.meltohz_htk,
        "bintomidi": lambda x: aubio.bintomidi(x, 44100, 1024),
        "miditobin": lambda x: aubio.miditobin(x / 100, 44100, 1024),
        "bintofreq": lambda x: aubio.bintofreq(x, 44100, 1024),
        "freqtobin": lambda x: aubio.freqtobin(x, 44100, 1024),
    }
    for dtype in ("float32", "float64"):
        given = values.astype(dtype)
        for ufunc in ufuncs:
            # of the angles and notes, the small values are the usual ones
            for divisor in (1, 100):
                angles = given / divisor
                result = f"{written(ufunc(angles))} {written(ufunc(angles[::2]))}"
                yield f"{ufunc.__name__}, {dtype}, / {divisor}\t={result}"
        for name, function in scalars.items():
            results = [f"{x:.6g}: {written(function(x))}" for x in given]
            yield "\t".join([f"{name}, {dtype}", *results])

    vectors: dict[str, Callable[[Array], object]] = {
        "level_lin": aubio.level_lin,
        "db_spl": aubio.db_spl,
        "silence_detection": lambda x: aubio.silence_detection(x, -30),
        "level_detection": lambda x: aubio.level_detection(x, -30),
        "alpha_norm": lambda x: aubio.alpha_norm(x, 2),
        "zero_crossing_rate": aubio.zero_crossing_rate,
        "shift": aubio.shift,
        "ishift": aubio.ishift,
        "min_removal": aubio.min_removal,
    }
    for name, vector_function in vectors.items():
        for length in (999, 1000):
            # a copy: some write into it
            vector = np.sin(values[:length]).astype(aubio.float_type)
            yield f"{name}, {length} values\t={written(vector_function(vector))}"
    for window in ("hanning", "hanningz", "blackman", "ones"):
        yield f"window {window}\t={written(aubio.window(window, 1000))}"


def run() -> None:
    # a frequency below 0, and windows that sections wasn't trained on
    warnings.simplefilter("ignore")
    for line in chain(function_results(), class_results()):
        print(line)


def start(python: str) -> subprocess.Popen[str]:
    # -I: it imports the aubio installed for it, not one from PYTHONPATH or the
    # current directory
    command = [python, "-I", __file__, "--run"]
    return subprocess.Popen(command, stdout=subprocess.PIPE, text=True)


def lines(process: subprocess.Popen[str]) -> IO[str]:
    assert process.stdout is not None
    return process.stdout


def difference(base: str, head: str) -> str:
    """The first field in which two lines differ."""
    pairs = zip_longest(base.split("\t"), head.split("\t"), fillvalue="nothing")
    before, after = next((b, h) for b, h in pairs if b != h)
    return f"{base.partition(chr(9))[0]}\n  base: {before}\n  head: {after}"


def no_end(process: subprocess.Popen[str], python: str, line: str = "") -> str:
    """What to say of a run that gave no more lines because it failed."""
    if not line and process.wait():
        return f"{python} failed: see its error above."
    return ""


def compare(base_python: str, head_python: str) -> str | None:
    """The first difference, or None."""
    count = 0
    with start(base_python) as base, start(head_python) as head:
        for before, after in zip_longest(lines(base), lines(head), fillvalue=""):
            if before != after:
                failed = no_end(base, base_python, before) or no_end(
                    head, head_python, after
                )
                base.kill()
                head.kill()
                if failed:
                    raise SystemExit(failed)
                return difference(before.rstrip("\n"), after.rstrip("\n"))
            count += before.count("\t")
    failed = no_end(base, base_python) or no_end(head, head_python)
    if failed:
        raise SystemExit(failed)
    print(f"The same: {count} results.")
    return None


class Arguments(argparse.Namespace):
    base_python: str = ""
    head_python: str = ""


def main(argv: Sequence[str]) -> int:
    if list(argv) == ["--run"]:
        run()
        return 0
    parser = argparse.ArgumentParser(description="Compare the results of two builds.")
    parser.add_argument("base_python", help="Python with the build to compare to")
    parser.add_argument("head_python", help="Python with the changed build")
    arguments = parser.parse_args(argv, namespace=Arguments())
    found = compare(arguments.base_python, arguments.head_python)
    if found is not None:
        print(f"They differ, first here:\n{found}")
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
