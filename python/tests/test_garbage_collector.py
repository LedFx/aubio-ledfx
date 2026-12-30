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
from test_snapshot import IN_CYTHON, signatures

import aubio

# so many values that the memory of an array goes back to the system when it shrinks
SIZE = 1 << 18
ENVIRONMENT = {"MALLOC_MMAP_THRESHOLD_": "65536"}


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


def features() -> np.ndarray:
    return np.ones(aubio.sections.NFEAT, aubio.float_type)


def sections() -> Callable[[np.ndarray], np.ndarray]:
    """with a tempo that only the call holds: it can go once that is over"""
    made = aubio.sections(SIZE, SIZE, 44100)
    return lambda hop: made(hop, aubio.tempo("default", SIZE, SIZE, 44100))


class Case(NamedTuple):
    """something new to call, and the arguments for it"""

    make: Callable[[], Callable[..., object]]
    arguments: list[Callable[[], object]]


CASES = {
    "chroma()": Case(lambda: aubio.chroma(SIZE), [spectrum]),
    "cvec().norm": Case(lambda: partial(setattr, spectrum(), "norm"), [bins]),
    "cvec().phas": Case(lambda: partial(setattr, spectrum(), "phas"), [bins]),
    "dct()": Case(lambda: aubio.dct(SIZE), [samples, swapped]),
    "dct().rdo": Case(lambda: aubio.dct(SIZE).rdo, [samples, swapped]),
    "fft()": Case(lambda: aubio.fft(SIZE), [samples, swapped]),
    "fft().rdo": Case(lambda: aubio.fft(SIZE).rdo, [spectrum]),
    "mfcc()": Case(lambda: aubio.mfcc(SIZE), [spectrum]),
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
    "pvoc()": Case(lambda: aubio.pvoc(SIZE, SIZE), [samples, swapped]),
    "pvoc().rdo": Case(lambda: aubio.pvoc(SIZE, SIZE).rdo, [spectrum]),
    "sections()": Case(sections, [samples, swapped]),
    "sections().do_features": Case(lambda: aubio.sections().do_features, [features]),
    "specdesc()": Case(lambda: aubio.specdesc("energy", SIZE), [spectrum]),
    "tempo()": Case(
        lambda: aubio.tempo("default", SIZE, SIZE, 44100), [samples, swapped]
    ),
    "tss()": Case(lambda: aubio.tss(SIZE, SIZE), [spectrum]),
}


def arrays(value: object) -> list[np.ndarray]:
    if isinstance(value, np.ndarray):
        return [value]
    if isinstance(value, aubio.cvec):
        return [value.norm, value.phas]
    if isinstance(value, tuple):
        return [array for part in value for array in arrays(part)]
    return []


def resized_during(
    call: Callable[..., object],
    argument: object,
    which: int,
    collection: int,
    threshold: int,
    before: int,
) -> bool:
    """Resize an array, of those that the call reads or writes, at the start of this
    collection. False if there are fewer collections during the call. One comes when
    there are more new objects than the threshold, of which some are made before."""
    victim = [*arrays(argument), *arrays(call(argument))][which]
    left, done = -1, False

    def resize(phase: str, _: dict[str, int]) -> None:
        nonlocal left, done
        if phase == "start":
            if left == 0:
                victim.resize(16, refcheck=False)
                done = True
            left -= 1

    # Python keeps freed tuples and lists for new ones, which then start no collection
    kept: list[object] = [tuple(range(n)) for n in range(1, 5) for _ in range(2500)]
    kept += [[] for _ in range(100)]
    gc.callbacks.append(resize)
    gc.collect(0)
    left = collection
    try:
        gc.set_threshold(threshold)
        for i in range(before):
            kept[i] = []
        call(argument)
    except (RuntimeError, ValueError):
        pass  # it saw that the array was resized
    finally:
        gc.set_threshold(700)
        gc.callbacks.remove(resize)
    return done


def try_every_collection(name: str) -> None:
    case, resized = CASES[name], 0
    for make in case.arguments:
        count = len(arrays(make())) + len(arrays(case.make()(make())))
        for which, threshold, before in itertools.product(
            range(count), range(1, 4), range(4)
        ):
            for collection in range(20):
                if not resized_during(
                    case.make(), make(), which, collection, threshold, before
                ):
                    break
                resized += 1
    assert resized or sys.version_info >= (3, 12), "no collection came"


def test_cases_are_complete() -> None:
    """A class that moves to Cython adds its methods that take an array."""
    takes_an_array = {
        form
        for form, parameters in signatures().items()
        if form.partition("(")[0] in IN_CYTHON
        and any(p.kind in ("cvec", "_FMat", "_FVec") for p in parameters)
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
    warnings.simplefilter("ignore", DeprecationWarning)  # of resize()
    try_every_collection(sys.argv[1])
