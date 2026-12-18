"""aubio.chroma: a magnitude spectrum folded onto the 12 pitch classes."""

import numpy as np
import pytest

import aubio

SR, WIN = 30000, 4096


def tone_spectrum(freq, win=WIN, sr=SR, hop=500):
    """the spectrum of a steady sine, from aubio's own phase vocoder"""
    pv = aubio.pvoc(win, hop)
    t = np.arange(win * 2) / sr
    x = (0.5 * np.sin(2 * np.pi * freq * t)).astype(aubio.float_type)
    for i in range(0, len(x) - hop + 1, hop):
        s = pv(x[i : i + hop])
    return s


def reference(norm, win=WIN, sr=SR, fmin=80.0, fmax=1000.0, a4=440.0):
    """the same weights, in float64"""
    out = np.zeros(13)
    df = sr / win
    for j in range(len(norm)):
        f = j * df
        if j < max(1, np.ceil(fmin / df)) or j > np.floor(fmax / df) or norm[j] <= 0:
            continue
        s = 57 + 12 * np.log2(f / a4)
        c = int(np.floor(s)) % 12
        w = 1 - (s - np.floor(s))
        out[c] += w * norm[j] ** 2
        out[c + 1] += (1 - w) * norm[j] ** 2
    out[0] += out[12]
    out = out[:12]
    return out / out.max() if out.max() > 0 else out


def test_defaults():
    c = aubio.chroma()
    assert (c.buf_size, c.samplerate) == (1024, 44100)
    c = aubio.chroma(WIN, SR)
    assert c.get_fmin() == pytest.approx(80.0)
    assert c.get_fmax() == pytest.approx(1000.0)
    assert c.get_tuning() == pytest.approx(440.0)


def test_silence():
    c = aubio.chroma(WIN, SR)
    assert np.all(c(aubio.cvec(WIN)) == 0)


@pytest.mark.parametrize("midi", range(48, 72))
def test_pitch_classes(midi):
    c = aubio.chroma(WIN, SR)
    freq = 440.0 * 2 ** ((midi - 69) / 12)
    out = c(tone_spectrum(freq))
    assert int(np.argmax(out)) == midi % 12
    assert out.max() == pytest.approx(1.0)


def test_matches_reference():
    rng = np.random.default_rng(3)
    s = aubio.cvec(WIN)
    s.norm = rng.random(WIN // 2 + 1).astype(aubio.float_type)
    out = aubio.chroma(WIN, SR)(s)
    assert np.allclose(out, reference(s.norm.astype(np.float64)), rtol=1e-4, atol=1e-6)


def test_tuning():
    c = aubio.chroma(WIN, SR)
    c.set_tuning(415.3)  # A4 a semitone low: a 440 Hz tone reads as A#
    assert int(np.argmax(c(tone_spectrum(440.0)))) == 10


def test_range():
    c = aubio.chroma(WIN, SR)
    c.set_range(500.0, 2000.0)
    s = aubio.cvec(WIN)
    a = np.zeros(WIN // 2 + 1, dtype=aubio.float_type)
    a[int(220.0 * WIN / SR + 0.5)] = 1.0  # one bin at 220 Hz: out of range
    s.norm = a
    assert np.all(c(s) == 0)
    for fmin, fmax in [(0.0, 100.0), (500.0, 400.0), (100.0, SR)]:
        with pytest.raises(ValueError):
            c.set_range(fmin, fmax)
    with pytest.raises(ValueError):
        c.set_tuning(300.0)


def test_wrong_input_size():
    c = aubio.chroma(WIN, SR)
    with pytest.raises(ValueError):
        c(aubio.cvec(1024))
