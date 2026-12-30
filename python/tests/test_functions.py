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
from functools import partial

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


# ------------------------------------------------- arrays in the conversions of numbers



def with_rate(convert: Callable[..., object]) -> Callable[..., object]:
    def call(x: object) -> object:
        return convert(x, SR, SIZE)

    return call


TAKE_ARRAYS: dict[str, Callable[..., object]] = {
    "hztomel": aubio.hztomel,
    "hztomel, htk": partial(aubio.hztomel, htk=True),
    "hztomel_htk": aubio.hztomel_htk,
    "meltohz": aubio.meltohz,
    "meltohz, htk": partial(aubio.meltohz, htk=True),
    "meltohz_htk": aubio.meltohz_htk,
    "bintofreq": with_rate(aubio.bintofreq),
    "freqtobin": with_rate(aubio.freqtobin),
    "bintomidi": with_rate(aubio.bintomidi),
    "miditobin": with_rate(aubio.miditobin),
}
takes_arrays = pytest.mark.parametrize("name", TAKE_ARRAYS)


def assert_as_numbers(name: str, given: np.ndarray) -> None:
    """The result has the shape of what was given, and the bits that each number gives."""
    convert, before = TAKE_ARRAYS[name], given.copy()
    result = convert(given)
    assert isinstance(result, np.ndarray) and type(result) is np.ndarray
    assert result.dtype == FLOAT and result.shape == given.shape and result.flags.c_contiguous
    assert not np.shares_memory(result, given)
    expected = [convert(x) for x in given.ravel().tolist()]
    assert result.ravel().tolist() == expected
    np.testing.assert_array_equal(given, before)


@takes_arrays
def test_number_gives_a_float(name: str) -> None:
    convert = TAKE_ARRAYS[name]
    expected = convert(69.0)
    assert type(expected) is float
    for number in (69, np.float32(69), np.float64(69), np.int16(69), np.array(69)):
        assert type(convert(number)) is float
        assert convert(number) == expected


@takes_arrays
@pytest.mark.parametrize(
    "dtype",
    ["f2", "f4", "f8", "g", ">f4", ">f8", "i1", "i4", "i8", "u1", "u8", ">i2", "?"],
)
def test_array_types(name: str, dtype: str) -> None:
    assert_as_numbers(name, np.array([0, 0.5, 1, 69.25, 120.7]).astype(dtype))


@takes_arrays
def test_array_shapes_and_steps(name: str) -> None:
    values = np.linspace(0, 130, 24).reshape(2, 3, 4)
    readonly = values.copy()
    readonly.flags.writeable = False
    unaligned = np.frombuffer(b"-" + values.tobytes(), values.dtype, offset=1)
    for given in (
        values,
        values[0, 0],
        values[:, ::-2, 1:3],
        values.T,
        np.asfortranarray(values),
        np.broadcast_to(values[0, 0], (3, 4)),
        readonly,
        unaligned,
        values.astype("f4").view(np.recarray),
        values[:1, :1, :1],
        values[:0],
        np.zeros((2, 0, 3)),
    ):
        assert_as_numbers(name, given)


@takes_arrays
def test_array_of_odd_numbers(name: str) -> None:
    """A float64 that is out of the range of a float32 is infinite, as a number is."""
    given = np.array([math.nan, math.inf, 1e39, 1e30])
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        result = TAKE_ARRAYS[name](given)
        expected = [TAKE_ARRAYS[name](x) for x in given.tolist()]
    np.testing.assert_array_equal(np.array(result), expected)


@takes_arrays
@pytest.mark.parametrize(
    "values",
    [
        np.array([1j]),
        np.array(["1"]),
        np.array([1], object),
        np.array([1], "M8[s]"),
        np.array([1], "m8[s]"),
        np.zeros(1, "f4,f4"),
    ],
)
def test_array_of_something_else(name: str, values: np.ndarray) -> None:
    function = name.partition(",")[0]
    text = rf"{function}\(\) argument '\w+' must be a real number or an array of them, not of"
    with pytest.raises(TypeError, match=text):
        TAKE_ARRAYS[name](values)


@pytest.mark.parametrize("samplerate, fftsize", [(np.ones(2), 1), (1, np.ones(2))])
def test_only_the_first_argument_can_be_an_array(
    samplerate: object, fftsize: object
) -> None:
    bintofreq: Callable[..., object] = aubio.bintofreq
    with pytest.raises(TypeError, match="must be a real number, not numpy.ndarray"):
        bintofreq(np.ones(2), samplerate, fftsize)


@pytest.mark.parametrize(
    "function", [aubio.bintofreq, aubio.freqtobin, aubio.bintomidi, aubio.miditobin]
)
def test_the_first_wrong_argument_is_named(function: Callable[..., object]) -> None:
    for first in "x", np.array(["x"]):
        with pytest.raises(TypeError, match="argument '(fftbin|freq|midi)' must"):
            function(first, "x", "x")
    for first in 1, np.ones(2):
        with pytest.raises(TypeError, match="argument 'samplerate' must"):
            function(first, "x", "x")


@pytest.mark.parametrize("name", [n for n in TAKE_ARRAYS if "mel" in n])
def test_negative_values_warn_once(name: str) -> None:
    values = np.array([100, -1, 200, -2, -3])
    with pytest.warns(UserWarning, match="should be >= 0") as told:
        result = TAKE_ARRAYS[name](values)
    assert isinstance(result, np.ndarray)
    assert len(told) == 1
    assert result[[1, 3, 4]].tolist() == [0, 0, 0] and (result[[0, 2]] > 0).all()
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        with pytest.raises(UserWarning, match="should be >= 0"):
            TAKE_ARRAYS[name](values)


# -------------------------------------------------------------------- mel_frequencies


@pytest.mark.parametrize("use_htk", [False, True])
def test_mel_frequencies(use_htk: bool) -> None:
    freqs = aubio.mel_frequencies(50, 20, 15000, htk=use_htk)
    assert freqs.dtype == FLOAT and freqs.shape == (50,)
    to_mel, from_mel = (htk, from_htk) if use_htk else (slaney, from_slaney)
    mels = np.linspace(to_mel(20), to_mel(15000), 50)
    np.testing.assert_allclose(freqs, [from_mel(mel) for mel in mels], rtol=3e-6)
    np.testing.assert_array_equal(
        aubio.mel_frequencies(n=50, fmin=20, fmax=15000, htk=use_htk), freqs
    )
    assert aubio.mel_frequencies(1, 440, 880, use_htk) == pytest.approx([440])


@pytest.mark.parametrize("fmax, tolerance", [(15000, 0), (22050, 2e-7)])
@pytest.mark.parametrize("use_htk", [False, True])
def test_mel_frequencies_are_those_of_the_filterbank(
    use_htk: bool, fmax: float, tolerance: float
) -> None:
    """The last one can be above half the sampling rate, where the filterbank cuts it."""
    by_name, by_edges = aubio.filterbank(40, 4096), aubio.filterbank(40, 4096)
    if use_htk:
        by_name.set_mel_coeffs_htk(44100, 100, fmax)
    else:
        by_name.set_mel_coeffs(44100, 100, fmax)
    freqs = aubio.mel_frequencies(42, 100, fmax, use_htk)
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        by_edges.set_triangle_bands(freqs, 44100)
    np.testing.assert_allclose(
        by_edges.get_coeffs(), by_name.get_coeffs(), rtol=0, atol=tolerance
    )


@pytest.mark.parametrize(
    ("n", "fmin", "fmax", "text"),
    [
        (0, 0, 1, "mel_frequencies() argument 'n' must be at least 1, got 0"),
        (-1, 0, 1, "mel_frequencies() argument 'n' must not be negative, got -1"),
        (
            3,
            math.nan,
            1,
            "AUBIO ERROR: mel_frequencies: fmin should be >= 0 and finite, got nan",
        ),
        (
            3,
            5,
            5,
            "AUBIO ERROR: mel_frequencies: fmin (5) should be lower than fmax (5)",
        ),
    ],
)
def test_mel_frequencies_refuses(n: int, fmin: float, fmax: float, text: str) -> None:
    with pytest.raises(ValueError) as told:
        aubio.mel_frequencies(n, fmin, fmax)
    assert str(told.value) == text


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
