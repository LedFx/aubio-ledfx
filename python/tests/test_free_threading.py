"""Calls from several threads: free-threaded Python runs them at the same time.
An object shared by threads may give mixed up values, but it must not crash or
raise."""

import os
import subprocess
import sys
import sysconfig
import threading
import time
import warnings
from collections.abc import Callable
from typing import NamedTuple, TextIO

import numpy as np
import numpy.typing as npt
import pytest

import aubio

FVec = npt.NDArray[np.float32]
# float32, or float64 in a double precision build
FLOAT = aubio.float_type

SR, WIN, HOP = 44100, 1024, 512
BINS = WIN // 2 + 1
THREADS = 8


def noise(n: int, seed: int = 0) -> FVec:
    rng = np.random.default_rng(seed)
    return (0.3 * rng.uniform(-1, 1, n)).astype(FLOAT)


def strided(n: int) -> FVec:
    """n samples that aubio has to copy, as every other one of 2 n"""
    return noise(2 * n, 1)[::2]


def in_threads(work: Callable[[int], None], count: int = THREADS) -> None:
    """work(i) in count threads that start together; fails if one raises"""
    barrier = threading.Barrier(count)
    errors: list[Exception] = []

    def run(index: int) -> None:
        barrier.wait()
        try:
            work(index)
        except Exception as error:
            errors.append(error)

    threads = [threading.Thread(target=run, args=(i,)) for i in range(count)]
    for thread in threads:
        thread.start()
    for thread in threads:
        thread.join()
    assert not errors, errors[:3]


def test_import_leaves_the_gil_as_it_was_built() -> None:
    env = {k: v for k, v in os.environ.items() if k != "PYTHON_GIL"}
    code = (
        "import sys, aubio\n"
        "print(getattr(sys, '_is_gil_enabled', lambda: True)())"
    )
    # CPython gives a RuntimeWarning when a module makes it enable the GIL
    run = subprocess.run(
        [sys.executable, "-W", "error::RuntimeWarning", "-c", code],
        env=env,
        capture_output=True,
        text=True,
    )
    assert run.returncode == 0, run.stderr
    expected = not sysconfig.get_config_var("Py_GIL_DISABLED")
    assert run.stdout.strip() == str(expected)


def results_of_every_class(hops: list[FVec]) -> list[FVec]:
    """what one object of every class gives for these hops"""
    pvoc = aubio.pvoc(WIN, HOP)
    fft = aubio.fft(WIN)
    tempo = aubio.tempo("default", WIN, HOP, SR)
    onsets = [aubio.onset(m, WIN, HOP, SR) for m in ("default", "hfc", "mkl")]
    pitch = aubio.pitch("yinfft", WIN, HOP, SR)
    notes = aubio.notes("default", WIN, HOP, SR)
    mfcc = aubio.mfcc(WIN, 40, 13, SR)
    specdesc = aubio.specdesc("specflux", WIN)
    filterbank = aubio.filterbank(40, WIN)
    filterbank.set_mel_coeffs_slaney(SR)
    dct = aubio.dct(HOP)
    tss = aubio.tss(WIN, HOP)
    pcen = aubio.pcen(40, HOP, SR)
    chroma = aubio.chroma(WIN, SR)
    weighting = aubio.digital_filter(7)
    weighting.set_a_weighting(SR)
    drums = aubio.drums(WIN, HOP, SR)
    notefinder = aubio.notefinder(WIN, SR)
    sections = aubio.sections(WIN, HOP, SR)
    sections_tempo = aubio.tempo("default", WIN, HOP, SR)

    results: list[FVec] = []
    for hop in hops:
        spectrum = pvoc(hop)
        window = np.concatenate((hop, hop))
        frame = fft(window)
        bands = filterbank(spectrum)
        transient, steady = tss(spectrum)
        sections_tempo(hop)
        outputs = [
            spectrum.norm,
            spectrum.phas,
            frame.norm,
            frame.phas,
            fft.rdo(frame),
            tempo(hop),
            *(onset(hop) for onset in onsets),
            pitch(hop),
            notes(hop),
            mfcc(spectrum),
            specdesc(spectrum),
            bands,
            dct(hop),
            transient.norm,
            steady.norm,
            pcen(bands),
            chroma(spectrum),
            weighting(hop),
            drums(spectrum),
            drums.do_kick(spectrum, hop),
            notefinder(spectrum),
            sections(hop, sections_tempo),
        ]
        # the objects write into the same arrays on every hop
        results.extend(np.copy(output) for output in outputs)
    return results


def test_objects_of_their_own_give_the_same_results() -> None:
    signal = noise(20 * HOP)
    hops = [signal[i : i + HOP] for i in range(0, len(signal), HOP)]
    expected = results_of_every_class(hops)

    def work(_: int) -> None:
        results = results_of_every_class(hops)
        assert len(results) == len(expected)
        for index, (got, want) in enumerate(zip(results, expected)):
            assert np.array_equal(got, want, equal_nan=True), index

    in_threads(work)


def test_cvec_arrays_can_be_replaced_during_calls() -> None:
    # arrays this large go back to the system when freed: a call still writing
    # into one crashes
    size = 1 << 16
    fft = aubio.fft(size)
    x = noise(size)
    spectrum = fft(x)
    bins = spectrum.length
    calling = threading.Semaphore(0)
    done = threading.Event()

    def work(index: int) -> None:
        if index < 2:
            try:
                for _ in range(30):
                    fft(x)
            finally:
                calling.release()
        elif index == 2:
            calling.acquire()
            calling.acquire()
            done.set()
        else:
            while not done.is_set():
                spectrum.norm = np.zeros(bins, dtype=FLOAT)
                spectrum.phas = np.zeros(bins, dtype=FLOAT)

    in_threads(work, 5)
    assert fft(x).norm.shape == (bins,)


class Shared(NamedTuple):
    """one object: what threads do with it, and a use of it afterwards"""

    calls: list[Callable[[], object]]
    check: Callable[[], None]


def replace_arrays(spectrum: aubio.cvec) -> None:
    spectrum.norm = np.abs(noise(spectrum.length, 2))
    spectrum.phas = noise(spectrum.length, 3)


def a_spectrum() -> aubio.cvec:
    spectrum = aubio.cvec(WIN)
    replace_arrays(spectrum)
    return spectrum


def shared_pvoc() -> Shared:
    obj = aubio.pvoc(WIN, HOP)
    hop, copied, spectrum = noise(HOP), strided(HOP), a_spectrum()
    out = obj(hop)

    def check() -> None:
        assert obj(hop).norm.shape == (BINS,)
        assert obj.rdo(spectrum).shape == (HOP,)

    return Shared(
        [
            lambda: obj(hop),
            lambda: obj(copied),
            lambda: obj.rdo(spectrum),
            lambda: obj.rdo(out),
            lambda: replace_arrays(out),
            lambda: replace_arrays(spectrum),
            lambda: obj.set_window("hanning"),
            lambda: obj.__init__(),
        ],
        check,
    )


def shared_fft() -> Shared:
    obj = aubio.fft(WIN)
    x, copied, spectrum = noise(WIN), strided(WIN), a_spectrum()
    out = obj(x)

    def check() -> None:
        assert obj(x).norm.shape == (BINS,)
        assert obj.rdo(spectrum).shape == (WIN,)

    return Shared(
        [
            lambda: obj(x),
            lambda: obj(copied),
            lambda: obj.rdo(spectrum),
            lambda: obj.rdo(out),
            lambda: replace_arrays(out),
            lambda: replace_arrays(spectrum),
            lambda: obj.__init__(),
        ],
        check,
    )


def shared_tempo() -> Shared:
    obj = aubio.tempo("default", WIN, HOP, SR)
    hop, copied = noise(HOP), strided(HOP)

    def check() -> None:
        assert obj(hop).shape == (1,)

    return Shared(
        [
            lambda: obj(hop),
            lambda: obj(copied),
            obj.is_beat,
            obj.get_bpm,
            lambda: obj.set_threshold(0.3),
            lambda: obj.__init__(),
        ],
        check,
    )


def shared_onset() -> Shared:
    obj = aubio.onset("default", WIN, HOP, SR)
    hop, copied = noise(HOP), strided(HOP)

    def check() -> None:
        assert obj(hop).shape == (1,)

    return Shared(
        [
            lambda: obj(hop),
            lambda: obj(copied),
            obj.is_onset,
            obj.get_last,
            lambda: obj.set_threshold(0.3),
            lambda: obj.set_default_parameters("hfc"),
            lambda: obj.__init__(),
        ],
        check,
    )


def shared_pitch() -> Shared:
    obj = aubio.pitch("yinfft", WIN, HOP, SR)
    hop, copied = noise(HOP), strided(HOP)

    def check() -> None:
        assert obj(hop).shape == (1,)

    return Shared(
        [
            lambda: obj(hop),
            lambda: obj(copied),
            obj.get_pitch,
            obj.get_confidence,
            lambda: obj.set_unit("midi"),
            lambda: obj.set_silence(-60),
            lambda: obj.__init__(),
        ],
        check,
    )


def shared_notes() -> Shared:
    obj = aubio.notes("default", WIN, HOP, SR)
    hop, copied = noise(HOP), strided(HOP)

    def check() -> None:
        assert obj(hop).shape == (3,)

    return Shared(
        [
            lambda: obj(hop),
            lambda: obj(copied),
            obj.get_note_on,
            obj.get_silence,
            lambda: obj.set_silence(-60),
            lambda: obj.__init__(),
        ],
        check,
    )


def shared_mfcc() -> Shared:
    obj = aubio.mfcc(WIN, 40, 13, SR)
    spectrum = a_spectrum()

    def check() -> None:
        assert obj(spectrum).shape == (13,)

    return Shared(
        [
            lambda: obj(spectrum),
            lambda: replace_arrays(spectrum),
            obj.get_power,
            lambda: obj.set_scale(1),
            obj.set_mel_coeffs_slaney,
            lambda: obj.__init__(),
        ],
        check,
    )


def shared_specdesc() -> Shared:
    obj = aubio.specdesc("specflux", WIN)
    spectrum = a_spectrum()

    def check() -> None:
        assert obj(spectrum).shape == (1,)

    return Shared(
        [
            lambda: obj(spectrum),
            lambda: replace_arrays(spectrum),
            obj.get_descriptor,
            lambda: obj.set_samplerate(SR),
            lambda: obj.__init__(),
        ],
        check,
    )


def shared_filterbank() -> Shared:
    obj = aubio.filterbank(40, WIN)
    spectrum = a_spectrum()
    coeffs = np.ones((40, BINS), dtype=FLOAT)
    freqs = np.linspace(0, 8000, 42).astype(FLOAT)

    def check() -> None:
        assert obj(spectrum).shape == (40,)

    return Shared(
        [
            lambda: obj(spectrum),
            lambda: replace_arrays(spectrum),
            obj.get_coeffs,
            lambda: obj.set_coeffs(coeffs),
            lambda: obj.set_coeffs(coeffs[:, ::-1]),
            lambda: obj.set_triangle_bands(freqs, SR),
            lambda: obj.set_mel_coeffs_slaney(SR),
            lambda: obj.set_power(2),
            obj.get_norm,
            lambda: obj.__init__(),
        ],
        check,
    )


def shared_dct() -> Shared:
    obj = aubio.dct(WIN)
    x, copied = noise(WIN), strided(WIN)

    def check() -> None:
        assert obj(x).shape == (WIN,)

    return Shared(
        [
            lambda: obj(x),
            lambda: obj(copied),
            lambda: obj.rdo(x),
            lambda: obj.rdo(copied),
            lambda: obj.__init__(),
        ],
        check,
    )


def shared_tss() -> Shared:
    obj = aubio.tss(WIN, HOP)
    spectrum = a_spectrum()
    transient, steady = obj(spectrum)

    def check() -> None:
        assert [part.norm.shape for part in obj(spectrum)] == [(BINS,)] * 2

    return Shared(
        [
            lambda: obj(spectrum),
            lambda: obj(transient),
            lambda: replace_arrays(spectrum),
            lambda: replace_arrays(transient),
            lambda: replace_arrays(steady),
            lambda: obj.set_threshold(0.5),
            lambda: obj.__init__(),
        ],
        check,
    )


def shared_pcen() -> Shared:
    obj = aubio.pcen(1024, HOP, SR)
    x, copied = np.abs(noise(1024)), np.abs(strided(1024))

    def check() -> None:
        assert obj(x).shape == (1024,)

    return Shared(
        [
            lambda: obj(x),
            lambda: obj(copied),
            obj.get_gain,
            lambda: obj.set_gain(0.9),
            lambda: obj.__init__(),
        ],
        check,
    )


def shared_chroma() -> Shared:
    obj = aubio.chroma(WIN, SR)
    spectrum = a_spectrum()

    def check() -> None:
        assert obj(spectrum).shape == (12,)

    return Shared(
        [
            lambda: obj(spectrum),
            lambda: replace_arrays(spectrum),
            obj.get_tuning,
            lambda: obj.set_tuning(442),
            lambda: obj.__init__(),
        ],
        check,
    )


def shared_digital_filter() -> Shared:
    obj = aubio.digital_filter(3)
    # the output array is made again when the length changes
    x, longer, copied = noise(HOP), noise(600), strided(600)

    def check() -> None:
        assert obj(x).shape == (HOP,)

    return Shared(
        [
            lambda: obj(x),
            lambda: obj(longer),
            lambda: obj(copied),
            obj.reset,
            lambda: obj.set_biquad(1, 0, 0, 0, 0),
            lambda: obj.__init__(),
        ],
        check,
    )


def shared_drums() -> Shared:
    obj = aubio.drums(WIN, HOP, SR)
    spectrum, hop, copied = a_spectrum(), noise(HOP), strided(HOP)
    features = obj.get_kick_features()

    def check() -> None:
        assert obj(spectrum).shape == (aubio.drums.NOUT,)

    return Shared(
        [
            lambda: obj(spectrum),
            lambda: obj.do_kick(spectrum, hop),
            lambda: obj.do_kick(spectrum, copied),
            lambda: replace_arrays(spectrum),
            obj.get_kick,
            obj.get_filtered_kick,
            obj.get_kick_features,
            lambda: obj.kick_probability(features),
            lambda: obj.set_threshold(1),
            obj.reset,
            lambda: obj.__init__(),
        ],
        check,
    )


def shared_notefinder() -> Shared:
    obj = aubio.notefinder(WIN, SR)
    spectrum = a_spectrum()
    activations = np.abs(noise(12))

    def check() -> None:
        assert obj(spectrum).shape == (12,)

    return Shared(
        [
            lambda: obj(spectrum),
            lambda: obj.do_activations(spectrum, activations),
            lambda: replace_arrays(spectrum),
            obj.get_positions,
            obj.get_spectrum,
            obj.get_count,
            lambda: obj.set_range(100, 1000),
            lambda: obj.set_blur(0.5),
            obj.reset,
            lambda: obj.__init__(),
        ],
        check,
    )


def shared_sections() -> Shared:
    """sections reads the tempo that other threads call"""
    obj = aubio.sections(WIN, HOP, SR)
    tempo = aubio.tempo("default", WIN, HOP, SR)
    hop, copied = noise(HOP), strided(HOP)
    features = np.zeros(aubio.sections.NFEAT, dtype=FLOAT)

    def check() -> None:
        assert obj(hop, tempo).shape == (aubio.sections.NOUT,)

    return Shared(
        [
            lambda: obj(hop, tempo),
            lambda: tempo(hop),
            lambda: obj(copied, tempo),
            lambda: tempo(copied),
            lambda: obj.do_features(features),
            obj.get_features,
            obj.get_drop_start,
            lambda: obj.get_probability(0),
            lambda: obj.set_silence(-60),
            obj.reset,
            lambda: obj.__init__(),
            lambda: tempo.__init__(),
        ],
        check,
    )


SHARED = [
    shared_pvoc,
    shared_fft,
    shared_tempo,
    shared_onset,
    shared_pitch,
    shared_notes,
    shared_mfcc,
    shared_specdesc,
    shared_filterbank,
    shared_dct,
    shared_tss,
    shared_pcen,
    shared_chroma,
    shared_digital_filter,
    shared_drums,
    shared_notefinder,
    shared_sections,
]


@pytest.mark.parametrize("make", SHARED, ids=lambda make: make.__name__[7:])
def test_one_object_shared_by_threads(make: Callable[[], Shared]) -> None:
    shared = make()

    def work(index: int) -> None:
        for turn in range(100):
            shared.calls[(index + turn) % len(shared.calls)]()

    in_threads(work)
    shared.check()


class Fresh(NamedTuple):
    """an object made without __init__: calls on it, and its __init__"""

    calls: list[Callable[[], object]]
    init: Callable[[], None]


def fresh_objects() -> list[Fresh]:
    hop, window, spectrum = noise(HOP), noise(WIN), a_spectrum()
    tempo = aubio.tempo()
    fft = aubio.fft.__new__(aubio.fft)
    pvoc = aubio.pvoc.__new__(aubio.pvoc)
    filterbank = aubio.filterbank.__new__(aubio.filterbank)
    digital_filter = aubio.digital_filter.__new__(aubio.digital_filter)
    onset = aubio.onset.__new__(aubio.onset)
    mfcc = aubio.mfcc.__new__(aubio.mfcc)
    tss = aubio.tss.__new__(aubio.tss)
    drums = aubio.drums.__new__(aubio.drums)
    notefinder = aubio.notefinder.__new__(aubio.notefinder)
    sections = aubio.sections.__new__(aubio.sections)
    return [
        Fresh(
            [lambda: fft(window), lambda: fft.rdo(spectrum)],
            lambda: fft.__init__(),
        ),
        Fresh(
            [lambda: pvoc(hop), lambda: pvoc.rdo(aubio.cvec(1024))],
            lambda: pvoc.__init__(),
        ),
        Fresh(
            [lambda: filterbank(spectrum), filterbank.get_coeffs],
            lambda: filterbank.__init__(),
        ),
        Fresh(
            [lambda: digital_filter(hop), digital_filter.reset],
            lambda: digital_filter.__init__(),
        ),
        Fresh([lambda: onset(hop), onset.is_onset], lambda: onset.__init__()),
        Fresh([lambda: mfcc(spectrum)], lambda: mfcc.__init__()),
        Fresh([lambda: tss(spectrum)], lambda: tss.__init__()),
        Fresh([lambda: drums(spectrum), drums.get_kick], lambda: drums.__init__()),
        Fresh(
            [lambda: notefinder(spectrum), notefinder.get_count],
            lambda: notefinder.__init__(),
        ),
        Fresh(
            [lambda: sections(hop, tempo), sections.get_drop_start],
            lambda: sections.__init__(),
        ),
    ]


def test_new_without_init_from_another_thread() -> None:
    for _ in range(20):
        for fresh in fresh_objects():
            done = threading.Event()

            def work(index: int) -> None:
                if index == 0:
                    try:
                        fresh.init()
                    finally:
                        done.set()
                    return
                # one more round after __init__ has returned
                last = False
                while not last:
                    # without this, one core spends its time in this loop
                    time.sleep(0)
                    last = done.is_set()
                    for call in fresh.calls:
                        try:
                            call()
                        except RuntimeError as error:
                            assert "not initialised" in str(error)
                            assert not last

            in_threads(work, 2)


# more triangles than the 28 these define: aubio warns, and computes them
FEW_BANDS = np.linspace(0, 8000, 30).astype(FLOAT)


@pytest.mark.skipif(
    not sysconfig.get_config_var("Py_GIL_DISABLED"),
    reason="with the GIL, the warning comes while aubio is still working",
)
def test_warning_comes_after_the_call() -> None:
    expected_bank = aubio.filterbank(40, WIN)
    with warnings.catch_warnings():
        warnings.simplefilter("ignore")
        expected_bank.set_triangle_bands(FEW_BANDS, SR)
    expected = expected_bank.get_coeffs()
    filterbank = aubio.filterbank(40, WIN)
    seen: list[FVec] = []

    def show(
        message: Warning | str,
        category: type[Warning],
        filename: str,
        lineno: int,
        file: TextIO | None = None,
        line: str | None = None,
    ) -> None:
        seen.append(filterbank.get_coeffs())
        other = threading.Thread(
            target=lambda: seen.append(filterbank.get_coeffs())
        )
        other.start()
        other.join()

    with warnings.catch_warnings():
        warnings.simplefilter("always")
        warnings.showwarning = show
        filterbank.set_triangle_bands(FEW_BANDS, SR)
    assert len(seen) == 2
    for coeffs in seen:
        assert np.array_equal(coeffs, expected)


def test_warning_as_error() -> None:
    filterbank = aubio.filterbank(40, WIN)
    with warnings.catch_warnings():
        warnings.simplefilter("error", UserWarning)
        with pytest.raises(ValueError, match="too many filters"):
            filterbank.set_triangle_bands(FEW_BANDS, SR)
    filterbank.set_mel_coeffs_slaney(SR)
    assert filterbank(a_spectrum()).shape == (40,)


def test_coeffs_are_copied_while_no_other_call_writes_them() -> None:
    filterbank = aubio.filterbank(40, 4096)
    shape = (filterbank.n_filters, filterbank.win_s // 2 + 1)
    matrices = [np.full(shape, k, dtype=FLOAT) for k in range(4)]

    def work(index: int) -> None:
        for turn in range(100):
            if index % 2:
                filterbank.set_coeffs(matrices[turn % len(matrices)])
            else:
                coeffs = filterbank.get_coeffs()
                assert coeffs.min() == coeffs.max()

    in_threads(work)
