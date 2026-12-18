"""aubio.drums: kick, snare and hi-hat onsets from three bands."""

import numpy as np
import pytest

import aubio

SR, HOP, WIN = 30000, 500, 1024


def run(x, win=WIN, hop=HOP, sr=SR):
    pv, d = aubio.pvoc(win, hop), aubio.drums(win, hop, sr)
    out = []
    for i in range(0, len(x) - hop + 1, hop):
        out.append(d(pv(x[i : i + hop].astype(aubio.float_type))).copy())
    return np.array(out)


def kicks_and_hats(seconds=8, start=2.0, beat=0.5, seed=1):
    """a 60 Hz kick on each beat, high-passed noise half way between"""
    rng = np.random.default_rng(seed)
    t = np.arange(int(seconds * SR)) / SR
    tb = np.mod(t - start, beat)
    on = t >= start
    x = on * 0.8 * np.exp(-tb / 0.06) * np.sin(2 * np.pi * 60 * tb)
    burst = on & (tb >= beat / 2) & (tb < beat / 2 + 0.03)
    noise = np.diff(rng.uniform(-1, 1, len(t) + 1))
    x = x + burst * 0.3 * noise * np.exp(-(tb - beat / 2) / 0.01)
    return x


def test_defaults():
    d = aubio.drums()
    assert (d.buf_size, d.hop_size, d.samplerate) == (1024, 512, 44100)
    assert d.get_threshold() == pytest.approx(1.0)


def test_silence():
    out = run(np.zeros(SR * 2))
    assert out.shape[1] == 6
    assert np.all(out[:, :3] == 0)


def test_kicks_and_hats():
    out = run(kicks_and_hats())
    times = (np.arange(len(out)) + 1) * HOP / SR
    kick = times[out[:, 0] > 0]
    hat = times[out[:, 2] > 0]
    beats = 2.0 + 0.5 * np.arange(12)
    assert len(kick) == pytest.approx(12, abs=1)
    assert len(hat) == pytest.approx(12, abs=1)
    # each kick within 40 ms after its beat, each hat after its off-beat
    for b in beats:
        assert np.any((kick >= b) & (kick < b + 0.04))
        assert np.any((hat >= b + 0.25) & (hat < b + 0.29))
    assert np.all(out[out[:, 0] > 0, 0] >= 1)
    assert np.all(out[:, 3:] >= 0)


def test_threshold():
    d = aubio.drums(WIN, HOP, SR)
    d.set_threshold(2.0)
    assert d.get_threshold() == pytest.approx(2.0)
    for bad in (0.1, 5.0):
        with pytest.raises(ValueError):
            d.set_threshold(bad)


def test_higher_threshold_fewer_hits():
    rng = np.random.default_rng(0)
    x = rng.uniform(-0.5, 0.5, SR * 5)
    counts = []
    for thr in (0.5, 1.0, 2.0):
        pv, d = aubio.pvoc(WIN, HOP), aubio.drums(WIN, HOP, SR)
        d.set_threshold(thr)
        n = 0
        for i in range(0, len(x) - HOP + 1, HOP):
            n += int(
                np.count_nonzero(d(pv(x[i : i + HOP].astype(aubio.float_type)))[:3])
            )
        counts.append(n)
    assert counts[0] >= counts[1] >= counts[2]


def test_wrong_input_size():
    d = aubio.drums(WIN, HOP, SR)
    with pytest.raises(ValueError):
        d(aubio.cvec(2048))
