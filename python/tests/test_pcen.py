"""aubio.pcen: per-channel energy normalisation, frame by frame."""

import numpy as np
import pytest

import aubio

FLOAT = aubio.float_type
SR, HOP = 30000, 500


def smoothing(time_constant, sr=SR, hop=HOP):
    t = time_constant * sr / hop
    return (np.sqrt(1 + 4 * t**2) - 1) / (2 * t**2)


def reference(S, b, gain=0.98, bias=2.0, power=0.5, eps=1e-6):
    """librosa.pcen in float64, with the smoother seeded from frame 0"""
    S = np.asarray(S, dtype=np.float64)
    M = np.empty_like(S)
    M[:, 0] = S[:, 0]
    for t in range(1, S.shape[1]):
        M[:, t] = b * S[:, t] + (1 - b) * M[:, t - 1]
    smooth = np.exp(-gain * (np.log(eps) + np.log1p(M / eps)))
    if power == 0:
        return np.log1p(S * smooth)
    if bias == 0:
        return np.exp(power * (np.log(S) + np.log(smooth)))
    return bias**power * np.expm1(power * np.log1p(S * smooth / bias))


def run(p, S):
    return np.array([p(np.ascontiguousarray(S[:, t])).copy()
                     for t in range(S.shape[1])]).T


def make_input(n=24, frames=400, seed=1):
    rng = np.random.default_rng(seed)
    S = np.abs(rng.standard_normal((n, frames))) * 1e9 + 1e3
    S[:, 150:250] *= 1e-3      # a 30 dB drop
    return S.astype(FLOAT)


def test_defaults():
    p = aubio.pcen()
    assert (p.n_channels, p.hop_size, p.samplerate) == (40, 512, 44100)
    assert p.get_gain() == pytest.approx(0.98)
    assert p.get_bias() == pytest.approx(2.0)
    assert p.get_power() == pytest.approx(0.5)
    assert p.get_eps() == pytest.approx(1e-6)
    assert p.get_time_constant() == pytest.approx(0.4)
    assert p.get_smoothing() == pytest.approx(smoothing(0.4, 44100, 512))


@pytest.mark.parametrize("name", ["n_channels", "hop_size", "samplerate"])
def test_read_only_members(name):
    p = aubio.pcen(24, HOP, SR)
    with pytest.raises((TypeError, AttributeError)):
        setattr(p, name, 1)


@pytest.mark.parametrize("args", [(-1, HOP, SR), (24, -1, SR), (24, HOP, -1)])
def test_wrong_params(args):
    with pytest.raises(ValueError):
        aubio.pcen(*args)


@pytest.mark.parametrize("params", [
    dict(),
    dict(gain=0.8, bias=10.0, power=0.25),
    dict(power=0.0),
    dict(bias=0.0, eps=1e-3),
])
def test_matches_reference(params):
    S = make_input()
    p = aubio.pcen(24, HOP, SR)
    for k, v in params.items():
        getattr(p, "set_" + k)(v)
    out = run(p, S)
    ref = reference(S, float(p.get_smoothing()), **params)
    rtol = 1e-4 if FLOAT == "float32" else 1e-10
    np.testing.assert_allclose(out, ref, rtol=rtol, atol=1e-6)


def test_matches_librosa():
    librosa = pytest.importorskip("librosa")
    S = make_input()
    out = run(aubio.pcen(24, HOP, SR), S)
    b = smoothing(0.4)
    # librosa's own initial state is a constant input of 1; seeding from
    # the first frame is zi = (1 - b) * S[:, :1]
    ref = librosa.pcen(S.astype(np.float64), sr=SR, hop_length=HOP,
                       zi=(1 - b) * S[:, :1].astype(np.float64))
    rtol = 1e-4 if FLOAT == "float32" else 1e-6
    np.testing.assert_allclose(out, ref, rtol=rtol, atol=1e-6)


def test_no_startup_transient():
    S = np.tile(np.linspace(1e6, 1e9, 24, dtype=FLOAT)[:, None], (1, 50))
    out = run(aubio.pcen(24, HOP, SR), S)
    np.testing.assert_allclose(out, out[:, :1] * np.ones((1, 50)), rtol=1e-5)


def test_recovers_after_a_drop():
    # 24 magnitude channels, 30 dB quieter from frame 300 (10 s at 30 Hz):
    # the output level is back within a few time constants (0.4 s)
    rng = np.random.default_rng(2)
    S = np.abs(1 + 0.2 * rng.standard_normal((24, 600))) * 1e9
    S[:, 300:] *= 10 ** (-30 / 20)
    m = run(aubio.pcen(24, HOP, SR), S.astype(FLOAT)).mean(0)
    before = m[200:300].mean()
    assert m[302] < 0.5 * before                   # the drop shows at first
    after = m[300 + 180:]                          # 3 s later it is back
    assert after.mean() == pytest.approx(before, rel=0.1)


@pytest.mark.parametrize("call", [
    "set_time_constant(0)", "set_time_constant(-1)",
    "set_time_constant(float('nan'))", "set_smoothing(0)",
    "set_smoothing(1.5)", "set_gain(-0.1)", "set_bias(-1)",
    "set_power(-0.5)", "set_eps(0)", "set_eps(float('inf'))",
])
def test_setters_refuse_bad_values(call):
    p = aubio.pcen(24, HOP, SR)
    getters = ("get_time_constant", "get_smoothing", "get_gain",
               "get_bias", "get_power", "get_eps")
    before = [getattr(p, g)() for g in getters]
    with pytest.raises(ValueError):
        eval("p." + call)
    assert [getattr(p, g)() for g in getters] == before


def test_set_smoothing_updates_time_constant():
    p = aubio.pcen(24, HOP, SR)
    p.set_smoothing(smoothing(0.1))
    assert p.get_time_constant() == pytest.approx(0.1, rel=1e-5)
    p.set_time_constant(0.25)
    assert p.get_smoothing() == pytest.approx(smoothing(0.25), rel=1e-6)


@pytest.mark.parametrize("n", [23, 25])
def test_wrong_input_size(n):
    p = aubio.pcen(24, HOP, SR)
    with pytest.raises(ValueError):
        p(np.ones(n, dtype=FLOAT))


def test_bad_values_do_not_stay():
    p = aubio.pcen(4, HOP, SR)
    p(np.full(4, 1e6, dtype=FLOAT))
    p(np.array([np.nan, np.inf, -np.inf, -5], dtype=FLOAT))
    for _ in range(5):
        y = p(np.full(4, 1e6, dtype=FLOAT))
        assert np.isfinite(y).all() and (y > 0).all()


def test_on_filterbank_output():
    win, hop, sr = 2048, 512, 44100
    fb = aubio.filterbank(24, win)
    fb.set_mel_coeffs(sr, 20, 16000)
    pv = aubio.pvoc(win, hop)
    p = aubio.pcen(24, hop, sr)
    t = np.arange(hop * 40) / sr
    x = (0.5 * np.sin(2 * np.pi * 440 * t) * 2**31).astype(FLOAT)
    for k in range(40):
        y = p(fb(pv(x[k * hop:(k + 1) * hop])))
    assert y.shape == (24,) and np.isfinite(y).all()


def test_uninitialised_object_raises():
    p = aubio.pcen.__new__(aubio.pcen)
    with pytest.raises(RuntimeError, match="not initialised"):
        p(np.ones(24, dtype=FLOAT))
    with pytest.raises(RuntimeError, match="not initialised"):
        p.get_gain()
    with pytest.raises(RuntimeError, match="not initialised"):
        p.set_gain(0.5)
