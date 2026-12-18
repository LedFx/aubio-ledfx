"""The aubio.chroma binding: construction, sizes, accessors and errors.
The C test (tests/src/spectral/test-chroma.c) checks the values."""

import numpy as np
import pytest

import aubio

SR, WIN = 30000, 4096


def one_bin(freq):
    s = aubio.cvec(WIN)
    a = np.zeros(WIN // 2 + 1, dtype=aubio.float_type)
    a[int(freq * WIN / SR + 0.5)] = 1.0
    s.norm = a
    return s


def test_defaults():
    c = aubio.chroma()
    assert (c.buf_size, c.samplerate) == (1024, 44100)
    c = aubio.chroma(WIN, SR)
    assert (c.buf_size, c.samplerate) == (WIN, SR)
    assert c.get_fmin() == pytest.approx(80.0)
    assert c.get_fmax() == pytest.approx(1000.0)
    assert c.get_tuning() == pytest.approx(440.0)


def test_output():
    c = aubio.chroma(WIN, SR)
    out = c(aubio.cvec(WIN))
    assert out.shape == (12,)
    assert out.dtype == aubio.float_type
    assert np.all(out == 0)
    out = c(one_bin(220.0))
    assert int(np.argmax(out)) == 9
    assert out.max() == pytest.approx(1.0)


def test_set_range_and_tuning():
    c = aubio.chroma(WIN, SR)
    c.set_range(100.0, 3000.0)
    assert (c.get_fmin(), c.get_fmax()) == pytest.approx((100.0, 3000.0))
    c.set_tuning(432.0)
    assert c.get_tuning() == pytest.approx(432.0)


@pytest.mark.parametrize("fmin, fmax", [(0.0, 100.0), (500.0, 400.0), (100.0, SR)])
def test_bad_range(fmin, fmax):
    c = aubio.chroma(WIN, SR)
    with pytest.raises(ValueError):
        c.set_range(fmin, fmax)


@pytest.mark.parametrize("a4", [300.0, 500.0])
def test_bad_tuning(a4):
    with pytest.raises(ValueError):
        aubio.chroma(WIN, SR).set_tuning(a4)


def test_wrong_input_size():
    with pytest.raises(ValueError):
        aubio.chroma(WIN, SR)(aubio.cvec(1024))


@pytest.mark.parametrize("args", [(1, SR), (WIN, -1), (-1, SR)])
def test_bad_construction(args):
    with pytest.raises((ValueError, RuntimeError)):
        aubio.chroma(*args)
