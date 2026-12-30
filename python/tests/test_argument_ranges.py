"""Integer arguments: sizes out of range are refused, large results stay positive."""

import re
from collections.abc import Callable
from typing import NamedTuple

import numpy as np
import pytest

import aubio


class Argument(NamedTuple):
    make: Callable[..., object]
    name: str
    valid: int
    others: dict[str, object]


def arguments(
    make: Callable[..., object],
    sizes: dict[str, int],
    method: str | None = None,
) -> list[Argument]:
    """One case for each integer argument, the others keeping valid values."""
    cases: list[Argument] = []
    for name, valid in sizes.items():
        others: dict[str, object] = {k: v for k, v in sizes.items() if k != name}
        if method is not None:
            others["method"] = method
        cases.append(Argument(make, name, valid, others))
    return cases


AUDIO = {"buf_size": 1024, "hop_size": 512, "samplerate": 44100}

ARGUMENTS = [
    *arguments(aubio.cvec, {"length": 1024}),
    *arguments(aubio.fft, {"win_s": 1024}),
    *arguments(aubio.pvoc, {"win_s": 1024, "hop_s": 512}),
    *arguments(aubio.filterbank, {"n_filters": 40, "win_s": 1024}),
    *arguments(aubio.digital_filter, {"order": 7}),
    *arguments(aubio.dct, {"size": 1024}),
    *arguments(
        aubio.mfcc,
        {"buf_size": 1024, "n_filters": 40, "n_coeffs": 13, "samplerate": 44100},
    ),
    *arguments(aubio.pcen, {"n_channels": 40, "hop_size": 512, "samplerate": 44100}),
    *arguments(aubio.chroma, {"buf_size": 1024, "samplerate": 44100}),
    *arguments(aubio.tss, {"buf_size": 1024, "hop_size": 512}),
    *arguments(aubio.specdesc, {"buf_size": 1024}, "default"),
    *arguments(aubio.onset, AUDIO, "default"),
    *arguments(aubio.pitch, AUDIO, "default"),
    *arguments(aubio.tempo, AUDIO, "default"),
    *arguments(aubio.notes, AUDIO, "default"),
    *arguments(aubio.drums, AUDIO),
    *arguments(aubio.notefinder, {"buf_size": 1024, "samplerate": 44100}),
    *arguments(aubio.sections, AUDIO),
]


def argument_id(argument: Argument) -> str:
    return f"{getattr(argument.make, '__name__', 'object')}-{argument.name}"


@pytest.fixture(params=ARGUMENTS, ids=argument_id)
def argument(request: pytest.FixtureRequest) -> Argument:
    return request.param


def build(argument: Argument, value: int) -> object:
    return argument.make(**argument.others, **{argument.name: value})


def test_valid_arguments_are_accepted(argument: Argument) -> None:
    build(argument, argument.valid)


def test_size_over_32_bits_overflows(argument: Argument) -> None:
    with pytest.raises(OverflowError):
        build(argument, 2**32 + argument.valid)


def test_size_over_a_c_int_overflows(argument: Argument) -> None:
    with pytest.raises(OverflowError):
        build(argument, 2**31)


def test_negative_size_is_refused(argument: Argument) -> None:
    with pytest.raises(ValueError, match="negative"):
        build(argument, -1)


def test_negative_size_does_not_wrap_around(argument: Argument) -> None:
    with pytest.raises((OverflowError, ValueError)):
        build(argument, -(2**32) + argument.valid)


@pytest.mark.parametrize(
    ("size", "errors"),
    [
        (2**32 + 1024, OverflowError),
        (2**31, OverflowError),
        (-1, ValueError),
        (-(2**32) + 1024, (OverflowError, ValueError)),
    ],
)
def test_window_size_out_of_range(
    size: int, errors: type[Exception] | tuple[type[Exception], ...]
) -> None:
    with pytest.raises(errors):
        aubio.window("hanning", size)


def test_negative_window_size_says_why() -> None:
    with pytest.raises(ValueError, match="negative"):
        aubio.window("hanning", -1)


def test_zero_size_means_the_default() -> None:
    assert aubio.fft(0).win_s == 1024
    pvoc = aubio.pvoc(0, 0)
    assert (pvoc.win_s, pvoc.hop_s) == (1024, 512)


@pytest.mark.parametrize(("name", "order"), [("a", 7), ("c", 5)])
@pytest.mark.parametrize(
    ("samplerate", "error", "reason"),
    [
        # Python words an overflow by the value and the platform
        (2**32 + 44100, OverflowError, None),
        (2**31, OverflowError, None),
        (-(2**32) + 44100, (OverflowError, ValueError), None),
        (-1, ValueError, "samplerate"),
        (0, ValueError, "samplerate"),
    ],
)
def test_refused_weighting_keeps_the_filter(
    name: str,
    order: int,
    samplerate: int,
    error: type[Exception] | tuple[type[Exception], ...],
    reason: str | None,
) -> None:
    refused = aubio.digital_filter(order)
    twin = aubio.digital_filter(order)
    for digital_filter in (refused, twin):
        getattr(digital_filter, f"set_{name}_weighting")(16000)
    with pytest.raises(error, match=reason):
        getattr(refused, f"set_{name}_weighting")(samplerate)
    impulse = np.zeros(64, dtype=aubio.float_type)
    impulse[0] = 0.5
    np.testing.assert_array_equal(refused(impulse), twin(impulse))


@pytest.mark.parametrize("name", ["minioi", "delay"])
def test_onset_sample_count_over_a_c_int_is_positive(name: str) -> None:
    onset = aubio.onset("default", 1024, 512, 44100)
    getattr(onset, f"set_{name}_s")(60000.0)
    # the time is rounded to a float before it is counted in samples
    assert getattr(onset, f"get_{name}")() == pytest.approx(60000 * 44100, rel=1e-6)


@pytest.mark.parametrize("name", ["onset", "tempo"])
def test_a_time_before_the_start_is_0(name: str) -> None:
    obj = getattr(aubio, name)()
    if name == "tempo":
        obj.set_delay(-100)
    assert (obj.get_last(), obj.get_last_s(), obj.get_last_ms()) == (0, 0.0, 0.0)


@pytest.mark.parametrize(
    ("hop_size", "samplerate"),
    # a limit at 11025 and at 8000 Hz is a number that rounds to outside of it
    [(500, 30000), (512, 44100), (64, 8000), (7, 192000), (1000, 11025), (3125, 8000)],
)
def test_tempo_takes_the_priors_that_its_error_names(
    hop_size: int, samplerate: int
) -> None:
    tempo = aubio.tempo("default", 4096, hop_size, samplerate)
    with pytest.raises(ValueError, match="bpm") as refused:
        tempo.set_prior(1e6, 1)
    limits = re.findall(r"from (\S+) to (\S+) bpm", str(refused.value))[0]
    for bpm in map(float, limits):
        tempo.set_prior(bpm, 1)
        assert tempo.get_prior() == pytest.approx(bpm)


def test_tempo_with_a_long_hop_says_why_the_prior_stays() -> None:
    tempo = aubio.tempo("default", 16384, 16384, 30000)
    with pytest.raises(ValueError, match="a hop of 16384 samples is too long"):
        tempo.set_prior(100, 1)


def test_tempo_delay_stays_signed() -> None:
    tempo = aubio.tempo()
    tempo.set_delay(-100)
    assert tempo.get_delay() == -100
