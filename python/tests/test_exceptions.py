"""Warnings turned into errors, and aubio's own reason in what gets raised."""

import sysconfig
import warnings
from collections.abc import Callable

import numpy as np
import pytest

import aubio

CONVERSIONS = ["hztomel", "meltohz", "hztomel_htk", "meltohz_htk"]


# without the GIL a call gives its warnings once it is over, so an __init__
# that they make fail has replaced the object already
needs_gil = pytest.mark.skipif(
    bool(sysconfig.get_config_var("Py_GIL_DISABLED")),
    reason="warnings are given after the call",
)


def raises_when_strict(
    call: Callable[[], object], error: type[Exception], match: str
) -> None:
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        with pytest.raises(error, match=match):
            call()


def cvec_bytes(spectrum: aubio.cvec) -> bytes:
    return spectrum.norm.tobytes() + spectrum.phas.tobytes()


@pytest.mark.parametrize("name", ["hztomel", "meltohz"])
def test_htk_without_a_truth_value_is_refused(name: str) -> None:
    with pytest.raises(ValueError, match="truth value"):
        getattr(aubio, name)(100.0, htk=np.array([1, 2]))


@pytest.mark.parametrize("name", ["hztomel", "meltohz"])
@pytest.mark.parametrize(
    ("htk", "expected"),
    [(1, True), ("yes", True), (np.bool_(True), True), (None, False)],
)
def test_htk_takes_any_truth_value(name: str, htk: object, expected: bool) -> None:
    convert = getattr(aubio, name)
    assert convert(100.0, htk=htk) == convert(100.0, htk=expected)
    assert convert(100.0, htk) == convert(100.0, htk=expected)


@pytest.mark.parametrize(
    ("name", "kwargs"),
    [(name, {}) for name in CONVERSIONS]
    + [("hztomel", {"htk": True}), ("meltohz", {"htk": True})],
)
def test_conversion_warning_as_error(name: str, kwargs: dict[str, bool]) -> None:
    def call() -> object:
        return getattr(aubio, name)(-1.0, **kwargs)

    raises_when_strict(call, UserWarning, "should be >= 0")
    with pytest.warns(UserWarning, match="should be >= 0"):
        assert call() == 0


@pytest.mark.parametrize(
    ("make", "match"),
    [
        (lambda: aubio.sections(4096, 512, 44100), "classifier was trained"),
        (lambda: aubio.mfcc(1024, 40, 13, 8000), "samplerate / 2"),
    ],
    ids=["sections", "mfcc"],
)
def test_constructor_warning_as_error(make: Callable[[], object], match: str) -> None:
    raises_when_strict(make, UserWarning, match)
    with pytest.warns(UserWarning, match=match):
        assert make() is not None


@needs_gil
def test_second_init_of_mfcc_failing_keeps_the_object() -> None:
    with pytest.warns(UserWarning):
        mfcc = aubio.mfcc(1024, 40, 13, 8000)
    mfcc.set_scale(3.0)
    spectrum = aubio.cvec(1024)
    spectrum.norm[:] = np.linspace(0, 1, len(spectrum.norm))
    before = mfcc(spectrum).tobytes()
    raises_when_strict(
        lambda: mfcc.__init__(1024, 40, 13, 8000), UserWarning, "samplerate / 2"
    )
    assert mfcc.get_scale() == 3.0
    assert mfcc(spectrum).tobytes() == before


@needs_gil
def test_second_init_of_sections_failing_keeps_the_object() -> None:
    with pytest.warns(UserWarning):
        sections = aubio.sections(4096, 512, 44100)
    sections.set_silence(-50.0)
    raises_when_strict(
        lambda: sections.__init__(4096, 512, 44100),
        UserWarning,
        "classifier was trained",
    )
    assert sections.get_silence() == -50.0
    features = aubio.fvec(aubio.sections.NFEAT)
    assert len(sections.do_features(features)) == aubio.sections.NOUT


def test_two_warnings_in_one_call_as_errors() -> None:
    freqs = aubio.fvec([0, 40, 80, 200, 40000, 50000, 60000])
    bank = aubio.filterbank(2, 512)

    def call() -> None:
        bank.set_triangle_bands(freqs, 44100)

    raises_when_strict(call, ValueError, "not enough filters")
    with pytest.warns(UserWarning) as caught:
        call()
    assert len(caught) > 1


def test_refused_pvoc_window_says_why_and_keeps_the_window() -> None:
    pvoc = aubio.pvoc(512, 256)
    twin = aubio.pvoc(512, 256)
    for vocoder in (pvoc, twin):
        vocoder.set_window("hamming")
    for strict in (False, True):
        with warnings.catch_warnings():
            if strict:
                warnings.simplefilter("error")
            with pytest.raises(ValueError, match="unknown window type .nope"):
                pvoc.set_window("nope")
    signal = aubio.fvec(np.linspace(-1, 1, 256))
    assert cvec_bytes(pvoc(signal)) == cvec_bytes(twin(signal))


def test_refused_window_says_why() -> None:
    def call() -> None:
        aubio.window("nope", 8)

    with pytest.raises(ValueError, match="unknown window type .nope"):
        call()
    raises_when_strict(call, ValueError, "unknown window type .nope")
    assert len(aubio.window("hanning", 8)) == 8


@pytest.mark.parametrize(
    ("value", "match"),
    [
        (1.0, "got a silence threshold of 1[.]0"),
        (float("nan"), "got a silence threshold of .*nan"),
        (float("inf"), "got a silence threshold of .*inf"),
    ],
)
def test_refused_silence_says_why_and_keeps_the_old(value: float, match: str) -> None:
    sections = aubio.sections()
    sections.set_silence(-50.0)
    with pytest.raises(ValueError, match=match):
        sections.set_silence(value)
    raises_when_strict(lambda: sections.set_silence(value), ValueError, match)
    assert sections.get_silence() == -50.0
