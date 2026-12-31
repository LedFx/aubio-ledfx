"""The "beatnn" tempo method: the beat activation network (src/tempo/beatnn.c) against a numpy forward pass of
the weights it was compiled with (src/tempo/beatnn_weights.h), the beats it gives on a click track, and the
other methods left as they were."""
import os
import re

import numpy as np
import numpy.typing as npt
import pytest
from numpy.testing import assert_allclose

import aubio

SR, HOP = 30000, 500
Samples = npt.NDArray[np.floating]
WEIGHTS = os.path.join(os.path.dirname(__file__), "..", "..", "src", "tempo", "beatnn_weights.h")


def read_weights(path: str) -> tuple[dict[str, float], dict[str, npt.NDArray[np.float64]],
                                      list[tuple[int, int, int, int]]]:
    with open(path) as f:
        text = f.read()
    consts = {name: float(eval(val))  # numbers and (a. / b.)
              for name, val in re.findall(r"#define BEATNN_(\w+) (.+)", text)}
    arrays = {name: np.array([float(v.rstrip("f")) for v in re.findall(r"[-+0-9.eE]+f", body)], np.float64)
              for name, body in re.findall(r"static const float beatnn_(\w+)\[\d+\] = \{(.*?)\};", text, re.S)}
    table = re.search(r"beatnn_conv\[\d+\] = \{(.*?)\n\};", text, re.S)
    assert table is not None
    # nin, nout, ksize, dilation of each convolution
    convs = [(int(i), int(o), int(k), int(d))
             for i, o, k, d in re.findall(r"\{ (\d+), (\d+), (\d+), (\d+),", table.group(1))]
    return consts, arrays, convs


def sigmoid(x: npt.NDArray[np.float64]) -> npt.NDArray[np.float64]:
    return 1.0 / (1.0 + np.exp(-x))


def reference(signal: Samples, consts: dict[str, float], w: dict[str, npt.NDArray[np.float64]],
              convs: list[tuple[int, int, int, int]]) -> npt.NDArray[np.float64]:
    """the network of src/tempo/beatnn.c, from aubio's own pvoc and mel filterbank, in float64"""
    nb, c, h = int(consts["NB"]), int(consts["C"]), int(consts["H"])
    assert len(convs) == consts["NCONV"]
    win = 2
    while win * np.sqrt(2) < consts["WIN_S"] * SR:
        win *= 2
    pv = aubio.pvoc(win, HOP)
    fb = aubio.filterbank(nb, win)
    fb.set_mel_coeffs(SR, consts["FMIN"], min(consts["FMAX"], SR / 2))
    n = len(signal) // HOP
    # the filterbank returns the same buffer at each call: copy each frame
    mel = np.array([np.array(fb(pv(signal[i * HOP:(i + 1) * HOP])), np.float64) for i in range(n)])
    x = np.log(np.maximum(mel, 0) + consts["EPS"])
    a = np.exp(-HOP / (consts["TAU"] * SR))
    ema = np.empty_like(x)
    m = x[0]
    for i in range(n):
        m = a * m + (1 - a) * x[i]
        ema[i] = m
    d = np.zeros_like(x)
    d[1:] = np.maximum(x[1:] - x[:-1], 0)
    h2 = (np.concatenate([x - ema, d], 1) - w["mu"]) * w["isd"]
    for li, (nin, nout, ksize, dl) in enumerate(convs):
        wl = w[f"conv{li}_w"].reshape(nout, ksize, nin)
        hp = np.concatenate([np.zeros(((ksize - 1) * dl, nin)), h2])
        h2 = np.maximum(sum(hp[dl * k:dl * k + n] @ wl[:, k].T for k in range(ksize)) + w[f"conv{li}_b"], 0)
    wih, whh = w["gru_wih"].reshape(3 * h, c), w["gru_whh"].reshape(3 * h, h)
    gi = h2 @ wih.T + w["gru_bih"]
    st = np.zeros(h)
    out = np.empty((n, 2))
    fc = w["out_w"].reshape(2, h)
    for i in range(n):
        gh = whh @ st + w["gru_bhh"]
        r = sigmoid(gi[i, :h] + gh[:h])
        z = sigmoid(gi[i, h:2 * h] + gh[h:2 * h])
        nn = np.tanh(gi[i, 2 * h:] + r * gh[2 * h:])
        st = (1 - z) * nn + z * st
        out[i] = sigmoid(fc @ st + w["out_b"])
    return out


def clicks(bpm: float = 120.0, seconds: float = 20.0, offset: float = 0.25, seed: int = 0) -> Samples:
    rng = np.random.RandomState(seed)
    s = np.zeros(int(seconds * SR), np.float64)
    n = int(0.01 * SR)
    burst = rng.randn(n) * np.exp(-np.arange(n) / (0.002 * SR))
    for t in np.arange(offset, seconds, 60.0 / bpm):
        i = int(round(t * SR))
        s[i:i + n] += 0.5 * burst[: len(s) - i]
    s += 0.001 * rng.randn(len(s))
    return s.astype(aubio.float_type)


def run(signal: Samples, method: str = "beatnn", buf: int = 2048) -> tuple[aubio.tempo, Samples, Samples]:
    o = aubio.tempo(method, buf, HOP, SR)
    acts: list[tuple[float, float]] = []
    beats: list[float] = []
    for i in range(len(signal) // HOP):
        b = o(signal[i * HOP:(i + 1) * HOP])
        acts.append((o.get_activation(), o.get_downbeat_activation()))
        if b[0]:
            beats.append(o.get_last_s())
    return o, np.array(acts), np.array(beats)


@pytest.mark.skipif(not os.path.exists(WEIGHTS), reason="needs the source tree's beatnn_weights.h")
def test_activation_matches_reference() -> None:
    consts, w, convs = read_weights(WEIGHTS)
    rng = np.random.RandomState(1)
    signal = clicks(bpm=128.0, seconds=12.0) + (0.05 * rng.randn(12 * SR)).astype(aubio.float_type)
    _, acts, _ = run(signal)
    ref = reference(signal, consts, w, convs)
    assert acts.shape == ref.shape
    assert_allclose(acts, ref, atol=1e-5, rtol=0)


def test_activation_range() -> None:
    _, acts, _ = run(clicks(seconds=6.0))
    assert np.all((acts >= 0) & (acts <= 1))


def test_other_methods_have_no_downbeat_activation() -> None:
    o, acts, _ = run(clicks(seconds=3.0), method="default")
    assert np.all(acts[:, 1] == 0)


def test_same_with_any_buf_size() -> None:
    # the network has its own phase vocoder: the tempo object's window does not change it
    s = clicks(seconds=4.0)
    _, a1, _ = run(s, buf=1024)
    _, a2, _ = run(s, buf=4096)
    assert_allclose(a1, a2, atol=0, rtol=0)


def test_clicks_at_120_bpm() -> None:
    o, acts, beats = run(clicks(bpm=120.0, seconds=20.0, offset=0.25))
    assert abs(o.get_bpm() - 120.0) < 2.0
    # beats after the first 8 s fall on the clicks
    late = beats[beats > 8.0]
    assert len(late) >= 20
    err = (late - 0.25 + 0.25) % 0.5 - 0.25
    assert np.median(np.abs(err)) < 0.02


# beats of "specflux" on a groove (a kick on each beat, a hi-hat on each off-beat, at 117 bpm), as aubio-ledfx main
# 577b83cf gave them for "default" before "beatnn" was added: neither "beatnn" nor the band tracker that "default" is
# now changes the other methods
SPECFLUX_BEATS = [1.034, 1.546, 2.0579, 2.57, 3.0855, 3.5982, 4.1143, 4.627, 5.1349, 5.6476, 6.1642, 6.6769, 7.187,
                 7.6998, 8.2148, 8.7276, 9.2383, 9.7511, 10.2667, 10.7795, 11.2903, 11.8039, 12.3168, 12.8294,
                 13.3422, 13.8547, 14.3675, 14.8809, 15.3937, 15.9082]


def groove() -> Samples:
    """16 s at 30000 Hz, the same on every platform"""
    sr, bpm, n = 30000, 117., 30000 * 16
    rng = np.random.RandomState(3)
    x = np.zeros(n)
    t = np.arange(int(.25 * sr)) / sr
    kick = np.sin(2 * np.pi * np.cumsum(55 + 100 * np.exp(-t * 30)) / sr) * np.exp(-t * 10)
    hat = rng.randn(int(.04 * sr)) * np.exp(-np.arange(int(.04 * sr)) / sr * 90) * .3
    p = 60. / bpm
    for k in range(int(16 / p)):
        b = int(k * p * sr)
        h = int((k + .5) * p * sr)
        x[b:b + len(kick)] += kick[:n - b]
        x[h:h + len(hat)] += hat[:max(0, n - h)]
    x += rng.randn(n) * 1e-3
    return (x / np.abs(x).max() * .8).astype(aubio.float_type)


def test_specflux_unchanged() -> None:
    x = groove()
    t = aubio.tempo("specflux", 4096, 500, 30000)
    beats: list[float] = []
    for i in range(len(x) // 500):
        if t(x[i * 500:(i + 1) * 500])[0]:
            beats.append(t.get_last_s())
    assert len(beats) == len(SPECFLUX_BEATS)
    assert_allclose(beats, SPECFLUX_BEATS, atol=1e-3)
    assert abs(t.get_bpm() - 116.801) < .05
