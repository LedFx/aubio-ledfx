"""Calls from several threads: free-threaded Python runs them at the same time.
An object shared by threads may give mixed up values, but it must not crash or
raise."""

import os
import subprocess
import sys
import sysconfig
import threading
from collections.abc import Callable

import numpy as np
import numpy.typing as npt
import pytest

import aubio

FVec = npt.NDArray[np.float32]
# float32, or float64 in a double precision build
FLOAT = aubio.float_type

SR, WIN, HOP = 44100, 1024, 512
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
    # -W error: CPython warns when a module makes it enable the GIL
    run = subprocess.run(
        [sys.executable, "-W", "error", "-c", code],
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
