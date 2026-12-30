"""The functions and ufuncs of the module: that each calls the right function of the C
library, as many of those have the same type, and which arrays they take."""

from __future__ import annotations

import array
import math
import subprocess
import sys
import warnings
from collections.abc import Callable
from concurrent.futures import ThreadPoolExecutor

import numpy as np
import pytest

import aubio

FLOAT = np.dtype(aubio.float_type)
SR, SIZE = 44100.0, 1024.0


# -------------------------------------------------- against what they should compute


def midi_to_hz(midi: float) -> float:
    return 440 * 2 ** ((midi - 69) / 12)


def hz_to_midi(hz: float) -> float:
    return 69 + 12 * math.log2(hz / 440)


def slaney(hz: float) -> float:
    return hz * 3 / 200 if hz < 1000 else 15 + 27 * math.log(hz / 1000) / math.log(6.4)


def from_slaney(mel: float) -> float:
    return mel * 200 / 3 if mel < 15 else 1000 * 6.4 ** ((mel - 15) / 27)


def htk(hz: float) -> float:
    return 1127 * math.log(1 + hz / 700)


def from_htk(mel: float) -> float:
    return 700 * (math.exp(mel / 1127) - 1)


Conversion = Callable[[float], float]

CONVERSIONS: dict[str, tuple[Conversion, Conversion]] = {
    "hztomel": (aubio.hztomel, slaney),
    "hztomel, htk": (lambda x: aubio.hztomel(x, htk=True), htk),
    "hztomel_htk": (aubio.hztomel_htk, htk),
    "meltohz": (aubio.meltohz, from_slaney),
    "meltohz, htk": (lambda x: aubio.meltohz(x, htk=True), from_htk),
    "meltohz_htk": (aubio.meltohz_htk, from_htk),
    "bintofreq": (lambda x: aubio.bintofreq(x, SR, SIZE), lambda x: x * SR / SIZE),
    "freqtobin": (lambda x: aubio.freqtobin(x, SR, SIZE), lambda x: x * SIZE / SR),
    "bintomidi": (
        lambda x: aubio.bintomidi(x, SR, SIZE),
        lambda x: hz_to_midi(x * SR / SIZE),
    ),
    "miditobin": (
        lambda x: aubio.miditobin(x, SR, SIZE),
        lambda x: midi_to_hz(x) * SIZE / SR,
    ),
    "freqtomidi": (aubio.freqtomidi, hz_to_midi),
    "miditofreq": (aubio.miditofreq, midi_to_hz),
    "unwrap2pi": (aubio.unwrap2pi, lambda x: math.remainder(x, 2 * math.pi)),
}


@pytest.mark.parametrize("name", CONVERSIONS)
def test_conversion(name: str) -> None:
    convert, expected = CONVERSIONS[name]
    for x in (2.0, 13.5, 69.0, 120.0):
        # the rounding of an angle is that of the number of turns
        near = pytest.approx(expected(x), rel=1e-5, abs=1e-4)
        assert convert(x) == near


SIGNAL = np.array([3, -1, 2, -4, 5], FLOAT)
LEVEL = float(np.mean(SIGNAL.astype(float) ** 2))


@pytest.mark.parametrize(
    ("measure", "level", "expected"),
    [
        (aubio.level_lin, [], LEVEL),
        (aubio.db_spl, [], 10 * math.log10(LEVEL)),
        (aubio.level_detection, [10], 10 * math.log10(LEVEL)),
        (aubio.level_detection, [11], 1),
        (aubio.silence_detection, [10], 0),
        (aubio.silence_detection, [11], 1),
        (aubio.alpha_norm, [1], 3),
        (aubio.alpha_norm, [2], math.sqrt(LEVEL)),
        (aubio.zero_crossing_rate, [], 4 / 5),
    ],
)
def test_measure(
    measure: Callable[..., float], level: list[float], expected: float
) -> None:
    before = SIGNAL.copy()
    assert measure(SIGNAL, *level) == pytest.approx(expected, rel=1e-6)
    np.testing.assert_array_equal(SIGNAL, before)


# ------------------------------------------------------ arrays that are written into

IN_PLACE = {
    "min_removal": (aubio.min_removal, [2, 0, 1, 4, 3]),
    "shift": (aubio.shift, [5, 4, 3, 1, 2]),
    "ishift": (aubio.ishift, [2, 5, 4, 3, 1]),
}
in_place = pytest.mark.parametrize("name", IN_PLACE)


@in_place
def test_in_place(name: str) -> None:
    function, expected = IN_PLACE[name]
    values = np.array([3, 1, 2, 5, 4], FLOAT)
    result = function(values)
    np.testing.assert_array_equal(values, expected)
    assert result is not values and result.base is values
    assert function(np.array([7], FLOAT)).tolist() == [0 if name == "min_removal" else 7]


@in_place
def test_in_place_on_memory_of_others(name: str) -> None:
    """The result keeps it alive, and only the part that was given is written."""
    function, expected = IN_PLACE[name]
    memory = array.array(FLOAT.char, [9, 3, 1, 2, 5, 4, 9])
    result = function(np.frombuffer(memory, FLOAT)[1:6])
    assert memory.tolist() == [9, *expected, 9]
    del memory
    np.testing.assert_array_equal(result, expected)


@in_place
def test_in_place_refuses_values_that_overlap(name: str) -> None:
    function, _ = IN_PLACE[name]
    one = np.array([3], FLOAT)
    everywhere = np.lib.stride_tricks.as_strided(one, (5,), (0,))
    with pytest.raises(ValueError, match="C-contiguous"):
        function(everywhere)
    assert one.tolist() == [3]


# ---------------------------------------------------------------------------- ufuncs

UFUNCS = {
    "unwrap2pi": aubio.unwrap2pi,
    "freqtomidi": aubio.freqtomidi,
    "miditofreq": aubio.miditofreq,
}
each_ufunc = pytest.mark.parametrize("name", UFUNCS)
VALUES = np.array([[3, 60, 69], [100, 7, 440]], float)


def one_by_one(ufunc: np.ufunc, values: np.ndarray) -> np.ndarray:
    return np.array([ufunc(x) for x in values.flat]).reshape(values.shape)


@each_ufunc
@pytest.mark.parametrize(
    ("given", "gives"),
    [
        ("float32", "float32"),
        ("float64", "float64"),
        ("float16", "float32"),
        ("int16", "float32"),
        ("int64", "float64"),
        (">f4", "float32"),
        (">f8", "float64"),
    ],
)
def test_ufunc_types(name: str, given: str, gives: str) -> None:
    ufunc = UFUNCS[name]
    result = ufunc(VALUES.astype(given))
    assert result.dtype == gives
    np.testing.assert_allclose(result, one_by_one(ufunc, VALUES), rtol=1e-6)


@each_ufunc
@pytest.mark.parametrize("dtype", ["float32", "float64"])
def test_ufunc_shapes_and_steps(name: str, dtype: str) -> None:
    ufunc = UFUNCS[name]
    values = VALUES.astype(dtype)
    expected = ufunc(values)
    np.testing.assert_array_equal(ufunc(values[:, ::-2]), expected[:, ::-2])
    np.testing.assert_array_equal(ufunc(values.T), expected.T)
    np.testing.assert_array_equal(ufunc(np.asfortranarray(values)), expected)
    same = np.broadcast_to(values[0, 1], (4,))
    np.testing.assert_array_equal(ufunc(same), [expected[0, 1]] * 4)
    unaligned = np.frombuffer(b"-" + values.tobytes(), dtype, offset=1)
    np.testing.assert_array_equal(ufunc(unaligned), expected.ravel())
    assert ufunc(values[:0]).shape == (0, 3)
    assert ufunc(values[0, 0]) == expected[0, 0]
    assert ufunc(np.array(values[0, 0])) == expected[0, 0]


@each_ufunc
@pytest.mark.parametrize("dtype", ["float32", "float64"])
def test_ufunc_writes_into_its_input(name: str, dtype: str) -> None:
    ufunc = UFUNCS[name]
    values = np.linspace(20, 120, 50).astype(dtype)
    expected = ufunc(values)
    assert ufunc(values, out=values) is values
    np.testing.assert_array_equal(values, expected)
    # to where it still has to read
    values = np.linspace(20, 120, 50).astype(dtype)
    ufunc(values[:-1], out=values[1:])
    np.testing.assert_array_equal(values[1:], expected[:-1])


# --------------------------------------------------------------- integers of numpy


@pytest.mark.parametrize("dtype", ["i1", "u1", "i8", "u8"])
def test_integers_of_numpy(dtype: str) -> None:
    number = np.dtype(dtype).type(60)
    assert aubio.midi2note(number) == "C4"
    assert aubio.fvec(number).shape == (60,)


def test_time_is_no_integer() -> None:
    """numpy's timedelta64 is a subclass of its integers"""
    midi2note: Callable[..., object] = aubio.midi2note
    fvec: Callable[..., object] = aubio.fvec
    for call in midi2note, fvec:
        with pytest.raises(TypeError):
            call(np.timedelta64(60, "s"))


# -------------------------------------------------------------------------- messages


def test_warning_stays_in_its_call() -> None:
    """The other functions give none, also after one that raised."""
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        with pytest.raises(UserWarning, match="input frequency should be >= 0"):
            aubio.hztomel(-1)
        aubio.hztomel(1)
        aubio.fft()(aubio.fvec(1024))
        aubio.window("hanning", 16)


def test_threads_get_their_own_warnings() -> None:
    # one filter for all threads, as warnings has only one before Python 3.14
    messages: dict[Conversion, str] = {
        aubio.hztomel: "AUBIO WARNING: hztomel: input frequency should be >= 0",
        aubio.meltohz: "AUBIO WARNING: meltohz: input mel should be >= 0",
    }

    def work(convert: Conversion) -> None:
        for _ in range(500):
            with pytest.raises(UserWarning) as told:
                convert(-1)
            assert str(told.value) == messages[convert]
            assert convert(0) == 0

    with warnings.catch_warnings():
        warnings.simplefilter("error")
        with ThreadPoolExecutor(8) as pool:
            # list: it raises what a thread raised
            list(pool.map(work, [aubio.hztomel, aubio.meltohz] * 4))


def test_unwanted_messages_are_dropped() -> None:
    """Nothing is written to the terminal, whoever calls."""
    code = "import aubio, warnings; warnings.simplefilter('ignore'); aubio.hztomel(-1)"
    run = subprocess.run([sys.executable, "-c", code], capture_output=True, text=True)
    assert (run.returncode, run.stdout, run.stderr) == (0, "", "")
