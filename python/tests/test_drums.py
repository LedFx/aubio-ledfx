"""The aubio.drums binding: construction, sizes, accessors and errors.
The C test (tests/src/onset/test-drums.c) checks the detection."""

import numpy as np
import pytest

import aubio

SR, HOP, WIN = 30000, 500, 1024


def test_defaults():
    d = aubio.drums()
    assert (d.buf_size, d.hop_size, d.samplerate) == (1024, 512, 44100)
    assert d.get_threshold() == pytest.approx(1.0)


def test_output():
    d = aubio.drums(WIN, HOP, SR)
    out = d(aubio.cvec(WIN))
    assert out.shape == (6,)
    assert out.dtype == aubio.float_type
    assert np.all(out[:3] == 0)


def test_a_kick_after_silence():
    """a 60 Hz burst after 1 s of silence reads as a kick hit"""
    pv, d = aubio.pvoc(WIN, HOP), aubio.drums(WIN, HOP, SR)
    t = np.arange(SR * 2) / SR
    x = np.where(t >= 1, 0.8 * np.exp(-(t - 1) / 0.06) * np.sin(2 * np.pi * 60 * t), 0)
    x = x.astype(aubio.float_type)
    kicks = []
    for i in range(0, len(x) - HOP + 1, HOP):
        out = d(pv(x[i : i + HOP]))
        if out[0] > 0:
            kicks.append((i + HOP) / SR)
            assert out[0] >= 1
    assert len(kicks) == 1 and 1.0 <= kicks[0] < 1.05, kicks


def test_threshold():
    d = aubio.drums(WIN, HOP, SR)
    d.set_threshold(2.0)
    assert d.get_threshold() == pytest.approx(2.0)


@pytest.mark.parametrize("bad", [0.1, 5.0])
def test_bad_threshold(bad):
    d = aubio.drums(WIN, HOP, SR)
    with pytest.raises(ValueError):
        d.set_threshold(bad)
    assert d.get_threshold() == pytest.approx(1.0)


def test_wrong_input_size():
    with pytest.raises(ValueError):
        aubio.drums(WIN, HOP, SR)(aubio.cvec(2048))


@pytest.mark.parametrize("args", [(1, HOP, SR), (-1, HOP, SR), (WIN, -1, SR), (WIN, HOP, -1)])
def test_bad_construction(args):
    with pytest.raises((ValueError, RuntimeError)):
        aubio.drums(*args)
