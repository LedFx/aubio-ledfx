"""The garbage collector calls gc.callbacks, and on Python 3.11 it can start wherever a
tuple, list or dict is made, also in the middle of a call. If one of them resizes an array
that aubio has a pointer into, aubio reads or writes freed memory. Later Pythons collect
between two calls only: there this is harmless.

It runs in a process of its own: a mistake crashes it, and it sets the collector's
threshold."""

from __future__ import annotations

import gc
import itertools
import os
import subprocess
import sys
import warnings
from collections.abc import Callable
from functools import partial
from typing import NamedTuple

import numpy as np
import pytest
from livebeat_model import made_up_model
from test_snapshot import overloads

import aubio

# so many values that the memory of an array goes back to the system when it shrinks
SIZE = 1 << 18
# other memory is overwritten when it is freed (by glibc)
ENVIRONMENT = {"MALLOC_MMAP_THRESHOLD_": "65536", "MALLOC_PERTURB_": "165"}


def samples() -> np.ndarray:
    return np.ones(SIZE, aubio.float_type)


def swapped() -> np.ndarray:
    """what aubio has to copy"""
    values = samples()
    return values.astype(values.dtype.newbyteorder())


def bins() -> np.ndarray:
    return np.ones(SIZE // 2 + 1, aubio.float_type)


def spectrum() -> aubio.cvec:
    made = aubio.cvec(SIZE)
    made.norm, made.phas = bins(), bins()
    return made


def matrix() -> np.ndarray:
    return np.ones((2, SIZE // 2 + 1), aubio.float_type)


def swapped_matrix() -> np.ndarray:
    values = matrix()
    return values.astype(values.dtype.newbyteorder())


def frequencies() -> np.ndarray:
    return np.linspace(0, 1000, SIZE, dtype=aubio.float_type)


def swapped_frequencies() -> np.ndarray:
    values = frequencies()
    return values.astype(values.dtype.newbyteorder())


def features() -> np.ndarray:
    return np.ones(aubio.sections.NFEAT, aubio.float_type)


def kick_features() -> np.ndarray:
    return np.ones(aubio.drums.KICK_NFEAT, aubio.float_type)


def spectrum_and_samples() -> tuple[aubio.cvec, np.ndarray]:
    return spectrum(), samples()


def spectrum_and_swapped() -> tuple[aubio.cvec, np.ndarray]:
    return spectrum(), swapped()


def spectrum_and_activations() -> tuple[aubio.cvec, np.ndarray]:
    return spectrum(), np.ones(12, aubio.float_type)


def spectrum_and_strided_activations() -> tuple[aubio.cvec, np.ndarray]:
    return spectrum(), np.ones(24, aubio.float_type)[::2]


def filterbank() -> aubio.filterbank:
    """that reads every bin"""
    made = aubio.filterbank(2, SIZE)
    made.set_coeffs(matrix())
    return made


def set_triangle_bands(freqs: np.ndarray) -> None:
    aubio.filterbank(2, 16).set_triangle_bands(freqs, 44100)


def digital_filter() -> Callable[[np.ndarray], np.ndarray]:
    """whose array for the results has another length, so that it makes a new one"""
    made = aubio.digital_filter(1)

    def call(hop: np.ndarray) -> np.ndarray:
        made(aubio.fvec(1))
        return made(hop)

    return call


def sections() -> Callable[[np.ndarray], np.ndarray]:
    """with a tempo that only the call holds: it can go once that is over"""
    made = aubio.sections(SIZE, SIZE, 44100)
    return lambda hop: made(hop, aubio.tempo("default", SIZE, SIZE, 44100))


def copied(function: Callable[[np.ndarray], np.ndarray]) -> Callable[..., np.ndarray]:
    """one that writes into its argument, and returns a view of it"""

    def call(array: np.ndarray) -> np.ndarray:
        return function(array).copy()

    return call


def with_level(
    function: Callable[[np.ndarray, float], object], level: float
) -> Callable[..., object]:
    """a function that takes a number too"""

    def call(array: np.ndarray) -> object:
        return function(array, level)

    return call


def starred(method: Callable[..., object]) -> Callable[..., object]:
    """a method that takes more than one argument, as one that takes a tuple"""

    def call(arguments: tuple[object, ...]) -> object:
        return method(*arguments)

    return call


class Case(NamedTuple):
    """something new to call, and the arguments for it"""

    make: Callable[[], Callable[..., object]]
    arguments: list[Callable[[], object]]


def with_bins(
    function: Callable[[np.ndarray, float, float], object],
) -> Callable[..., object]:
    """a function that takes a sampling rate and a size too"""

    def call(array: np.ndarray) -> object:
        return function(array, 44100, SIZE)

    return call


CASES = {
    "alpha_norm": Case(lambda: with_level(aubio.alpha_norm, 2), [samples, swapped]),
    "bintofreq": Case(
        lambda: with_bins(aubio.bintofreq), [frequencies, swapped_frequencies]
    ),
    "bintomidi": Case(
        lambda: with_bins(aubio.bintomidi), [frequencies, swapped_frequencies]
    ),
    "chroma()": Case(lambda: aubio.chroma(SIZE), [spectrum]),
    "cvec().norm": Case(lambda: partial(setattr, spectrum(), "norm"), [bins]),
    "cvec().phas": Case(lambda: partial(setattr, spectrum(), "phas"), [bins]),
    "db_spl": Case(lambda: aubio.db_spl, [samples, swapped]),
    "dct()": Case(lambda: aubio.dct(SIZE), [samples, swapped]),
    "dct().rdo": Case(lambda: aubio.dct(SIZE).rdo, [samples, swapped]),
    "digital_filter()": Case(digital_filter, [samples, swapped]),
    "drums()": Case(lambda: aubio.drums(SIZE, SIZE, 44100), [spectrum]),
    "drums().do_kick": Case(
        lambda: starred(aubio.drums(SIZE, SIZE, 44100).do_kick),
        [spectrum_and_samples, spectrum_and_swapped],
    ),
    "drums().kick_probability": Case(
        lambda: aubio.drums().kick_probability, [kick_features]
    ),
    "fft()": Case(lambda: aubio.fft(SIZE), [samples, swapped]),
    "fft().rdo": Case(lambda: aubio.fft(SIZE).rdo, [spectrum]),
    "filterbank()": Case(filterbank, [spectrum]),
    "filterbank().set_coeffs": Case(
        lambda: aubio.filterbank(2, SIZE).set_coeffs, [matrix, swapped_matrix]
    ),
    "filterbank().set_triangle_bands": Case(
        lambda: set_triangle_bands, [frequencies, swapped_frequencies]
    ),
    "freqtobin": Case(
        lambda: with_bins(aubio.freqtobin), [frequencies, swapped_frequencies]
    ),
    "hztomel": Case(lambda: aubio.hztomel, [frequencies, swapped_frequencies]),
    "hztomel_htk": Case(
        lambda: aubio.hztomel_htk, [frequencies, swapped_frequencies]
    ),
    "ishift": Case(lambda: copied(aubio.ishift), [samples]),
    "level_detection": Case(
        lambda: with_level(aubio.level_detection, -10), [samples, swapped]
    ),
    "level_lin": Case(lambda: aubio.level_lin, [samples, swapped]),
    "meltohz": Case(lambda: aubio.meltohz, [frequencies, swapped_frequencies]),
    "meltohz_htk": Case(
        lambda: aubio.meltohz_htk, [frequencies, swapped_frequencies]
    ),
    "mfcc()": Case(lambda: aubio.mfcc(SIZE), [spectrum]),
    "miditobin": Case(
        lambda: with_bins(aubio.miditobin), [frequencies, swapped_frequencies]
    ),
    "min_removal": Case(lambda: copied(aubio.min_removal), [samples]),
    "notefinder()": Case(lambda: aubio.notefinder(SIZE, 44100), [spectrum]),
    "notefinder().do_activations": Case(
        lambda: starred(aubio.notefinder(SIZE, 44100).do_activations),
        [spectrum_and_activations, spectrum_and_strided_activations],
    ),
    "notes()": Case(
        lambda: aubio.notes("energy", SIZE, SIZE, 44100), [samples, swapped]
    ),
    "onset()": Case(
        lambda: aubio.onset("energy", SIZE, SIZE, 44100), [samples, swapped]
    ),
    "pcen()": Case(lambda: aubio.pcen(SIZE), [samples, swapped]),
    "pitch()": Case(
        lambda: aubio.pitch("schmitt", SIZE, SIZE, 44100), [samples, swapped]
    ),
    "livebeat()": Case(
        lambda: aubio.livebeat(made_up_model(), SIZE, 44100), [samples, swapped]
    ),
    "pvoc()": Case(lambda: aubio.pvoc(SIZE, SIZE), [samples, swapped]),
    "pvoc().rdo": Case(lambda: aubio.pvoc(SIZE, SIZE).rdo, [spectrum]),
    "sections()": Case(sections, [samples, swapped]),
    "sections().do_features": Case(lambda: aubio.sections().do_features, [features]),
    "shift": Case(lambda: copied(aubio.shift), [samples]),
    "silence_detection": Case(
        lambda: with_level(aubio.silence_detection, 10), [samples, swapped]
    ),
    "specdesc()": Case(lambda: aubio.specdesc("energy", SIZE), [spectrum]),
    "tempo()": Case(
        lambda: aubio.tempo("default", SIZE, SIZE, 44100), [samples, swapped]
    ),
    "tss()": Case(lambda: aubio.tss(SIZE, SIZE), [spectrum]),
    "zero_crossing_rate": Case(lambda: aubio.zero_crossing_rate, [samples, swapped]),
}


def arrays(value: object) -> list[np.ndarray]:
    if isinstance(value, np.ndarray):
        return [value]
    if isinstance(value, aubio.cvec):
        return [value.norm, value.phas]
    if isinstance(value, tuple):
        return [array for part in value for array in arrays(part)]
    return []


def values(result: object) -> list[np.ndarray]:
    """a copy of what a call gave"""
    if isinstance(result, float | int):
        return [np.array(result)]
    return [array.copy() for array in arrays(result)]


def resized_during(
    call: Callable[..., object],
    argument: object,
    which: int,
    collection: int,
    threshold: int,
    before: int,
    expected: list[np.ndarray],
) -> bool:
    """Resize an array, of those that the call reads or writes, at the start of this
    collection. False if there are fewer collections during the call. One comes when
    there are more new objects than the threshold, of which some are made before.

    If the call takes no notice, it has to give what is expected."""
    victim = [*arrays(argument), *arrays(call(argument))][which]
    left, done = -1, False

    def resize(phase: str, _: dict[str, int]) -> None:
        nonlocal left, done
        if phase == "start":
            if left == 0:
                victim.resize(min(16, victim.size // 2), refcheck=False)
                done = True
            left -= 1

    # Python keeps freed tuples and lists for new ones, which then start no collection
    kept: list[object] = [tuple(range(n)) for n in range(1, 5) for _ in range(2500)]
    kept += [[] for _ in range(100)]
    gc.callbacks.append(resize)
    gc.collect(0)
    left = collection
    results: list[np.ndarray] = []
    try:
        gc.set_threshold(threshold)
        for i in range(before):
            kept[i] = []
        results = values(call(argument))
    except (RuntimeError, ValueError):
        pass  # it saw that the array was resized
    finally:
        gc.set_threshold(700)
        gc.callbacks.remove(resize)
    if [result.shape for result in results] == [right.shape for right in expected]:
        for result, right in zip(results, expected, strict=True):
            np.testing.assert_array_equal(result, right)
    return done


def try_every_collection(name: str) -> None:
    case, resized = CASES[name], 0
    for make in case.arguments:
        call = case.make()
        count = len(arrays(make())) + len(arrays(call(make())))
        expected = values(call(make()))
        for which, threshold, before in itertools.product(
            range(count), range(1, 4), range(4)
        ):
            for collection in range(20):
                if not resized_during(
                    case.make(), make(), which, collection, threshold, before, expected
                ):
                    break
                resized += 1
    assert resized or sys.version_info >= (3, 12), "no collection came"


def test_cases_are_complete() -> None:
    """Every method and function that takes an array has one."""
    takes_an_array = {
        form
        for form, every in overloads().items()
        for parameters in every
        if any(p.kind in ("cvec", "_FMat", "_FVec", "_Numbers") for p in parameters)
    }
    assert takes_an_array == {*CASES} - {"cvec().norm", "cvec().phas"}


@pytest.mark.parametrize("name", CASES)
def test_array_is_resized_during_a_call(name: str) -> None:
    run = subprocess.run(
        [sys.executable, __file__, name],
        env=os.environ | ENVIRONMENT,
        capture_output=True,
        text=True,
        timeout=300,
    )
    assert run.returncode == 0, run.stderr[-2000:]


if __name__ == "__main__":
    # of resize(), and that a filterbank has fewer filters than there are frequencies
    warnings.simplefilter("ignore")
    try_every_collection(sys.argv[1])
