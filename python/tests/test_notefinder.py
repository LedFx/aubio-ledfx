"""aubio.notefinder: the notes it finds in chords, its parameters and getters, and its "nn" front end against a
numpy forward pass of the weights it was compiled with (src/notes/notefinder_nn_weights.h)."""
import os
import re
from collections.abc import Callable, Sequence

import numpy as np
import numpy.typing as npt
import pytest
from numpy.testing import assert_allclose

import aubio

SR, HOP, WIN = 30000, 500, 4096
WEIGHTS = os.path.join(os.path.dirname(__file__), "..", "..", "src", "notes", "notefinder_nn_weights.h")


F64 = npt.NDArray[np.float64]


def tone(midis: Sequence[float], seconds: float = 3.0, sr: int = SR, amp: float = 0.15, harmonics: int = 4,
         seed: int = 0) -> npt.NDArray[np.float32]:
    """notes with a few harmonics each, and a little noise"""
    t = np.arange(int(seconds * sr)) / sr
    s = np.zeros_like(t)
    for m in midis:
        f = 440.0 * 2 ** ((m - 69) / 12.0)
        for k in range(1, harmonics + 1):
            s += amp / k * np.sin(2 * np.pi * k * f * t)
    s += 1e-3 * np.random.RandomState(seed).randn(len(t))
    return s.astype(aubio.float_type)


def run(signal: npt.NDArray[np.float32], frontend: str | None = None, sr: int = SR, hop: int = HOP,
        setup: Callable[[aubio.notefinder], None] | None = None) -> tuple[aubio.notefinder, dict[str, F64]]:
    o = aubio.notefinder(WIN, sr)
    if frontend:
        o.set_frontend(frontend)
    if setup:
        setup(o)
    pv = aubio.pvoc(WIN, hop)
    outs: list[npt.NDArray[np.float32]] = []
    acts: list[npt.NDArray[np.float32]] = []
    bands: list[npt.NDArray[np.float32]] = []
    ids: list[npt.NDArray[np.float32]] = []
    levels: list[float] = []
    counts: list[int] = []
    for i in range(len(signal) // hop):
        out = o(pv(signal[i * hop:(i + 1) * hop]))
        outs.append(np.array(out))
        acts.append(np.array(o.get_activations()))
        bands.append(np.array(o.get_spectrum()))
        levels.append(o.get_level())
        counts.append(o.get_count())
        ids.append(np.array(o.get_ids()))
    def f64(v: Sequence[npt.ArrayLike]) -> F64:
        return np.asarray(v, np.float64)
    return o, dict(out=f64(outs), act=f64(acts), bands=f64(bands), level=f64(levels), count=f64(counts),
                   ids=f64(ids))


def read_weights(path: str) -> tuple[dict[str, int], dict[str, F64]]:
    with open(path) as fh:
        text = fh.read()
    consts = {k: int(v) for k, v in re.findall(r"#define NFNN_(\w+) (\d+)", text)}
    arrays: dict[str, F64] = {}
    for name, body in re.findall(r"static const float nfnn_(\w+)\[\d+\] = \{(.*?)\};", text, re.S):
        arrays[name] = np.array([float(v.rstrip("f")) for v in re.findall(r"[-+0-9.eE]+f", body)], np.float64)
    return consts, arrays


def sigmoid(x: F64) -> F64:
    return 1.0 / (1.0 + np.exp(-x))


def reference(bands: F64, level: F64, c: dict[str, int], w: dict[str, F64]) -> F64:
    """the network of src/notes/notefinder.c, in float64, from the bands and level the note finder computed"""
    n = len(bands)
    nin, ctx, h, g = c["NIN"], c["CTX"], c["H"], c["G"]
    x = bands.reshape(n, 7, 24).mean(1) if c["FOLD"] else bands
    x = np.concatenate([x, np.clip(level, -100, 0)[:, None]], 1)
    x = (x - w["mu"]) / w["sd"]
    xp = np.concatenate([np.zeros((ctx - 1, nin)), x])
    stacked = np.concatenate([xp[k:k + n] for k in range(ctx)], 1)
    h1 = np.maximum(stacked @ w["w1"].reshape(h, ctx * nin).T + w["b1"], 0)
    if g:
        wih, whh = w["gru_wih"].reshape(3 * g, h), w["gru_whh"].reshape(3 * g, g)
        gi = h1 @ wih.T + w["gru_bih"]
        st = np.zeros(g)
        hs = np.empty((n, g))
        for i in range(n):
            gh = whh @ st + w["gru_bhh"]
            r = sigmoid(gi[i, :g] + gh[:g])
            z = sigmoid(gi[i, g:2 * g] + gh[g:2 * g])
            nn = np.tanh(gi[i, 2 * g:] + r * gh[2 * g:])
            st = (1 - z) * nn + z * st
            hs[i] = st
        last = hs
    else:
        last = np.maximum(h1 @ w["w2"].reshape(h, h).T + w["b2"], 0)
    return sigmoid(last @ w["wo"].reshape(12, -1).T + w["bo"])


@pytest.mark.skipif(not os.path.exists(WEIGHTS), reason="needs the source tree's notefinder_nn_weights.h")
@pytest.mark.parametrize("sr, hop", [(30000, 500), (44100, 512)])
def test_nn_activations_match_reference(sr: int, hop: int) -> None:
    c, w = read_weights(WEIGHTS)
    rng = np.random.RandomState(2)
    signal = np.concatenate([tone([57, 61, 64], 2.0, sr), tone([50, 53, 57, 60], 2.0, sr),
                             (0.05 * rng.randn(sr)).astype(aubio.float_type), np.zeros(sr // 2, aubio.float_type)])
    _, r = run(signal, "nn", sr, hop)
    ref = reference(r["bands"].astype(np.float64), r["level"].astype(np.float64), c, w)
    assert_allclose(r["act"], ref, atol=1e-5, rtol=0)


@pytest.mark.parametrize("frontend", ["dsp", "nn"])
@pytest.mark.parametrize("midis", [[57, 61, 64], [48, 52, 55], [50, 53, 57, 60]])
def test_chord_classes(frontend: str, midis: list[int]) -> None:
    _, r = run(tone(midis), frontend)
    late = r["out"][60:]  # after a second
    want = sorted({m % 12 for m in midis})
    found = sorted(np.argsort(late.mean(0))[-len(want):])
    assert found == want
    # nothing strong outside the chord
    others = [k for k in range(12) if k not in want]
    assert late[:, others].mean() < 0.25 * late[:, want].mean()


@pytest.mark.parametrize("frontend", ["dsp", "nn"])
def test_notes_keep_their_ids(frontend: str) -> None:
    o, r = run(tone([57, 61, 64], 3.0), frontend)
    ids = [frozenset(int(v) for v in row if v > 0) for row in r["ids"][60:]]
    assert len(set(ids)) == 1 and len(ids[0]) >= 3
    pos = np.array(o.get_positions())
    held = pos[pos >= 0]
    assert len(held) == o.get_count()
    for p in held:
        assert min(abs(p - k) for k in (9, 1, 4)) < 0.25


@pytest.mark.parametrize("frontend", ["dsp", "nn"])
def test_silence_after_notes(frontend: str) -> None:
    signal = np.concatenate([tone([57, 61, 64], 1.0), np.zeros(2 * SR, aubio.float_type)])
    o, r = run(signal, frontend)
    assert r["count"][50] > 0
    assert r["count"][-1] == 0
    assert np.all(r["out"][-1] == 0)
    assert np.all(np.array(o.get_positions()) == -1)


def test_silence_from_start() -> None:
    o, r = run(np.zeros(SR, aubio.float_type))
    assert np.all(r["out"] == 0) and np.all(r["count"] == 0)
    assert o.get_level() == -200.0


def test_do_activations_uses_given_strengths() -> None:
    o = aubio.notefinder(WIN, SR)
    pv = aubio.pvoc(WIN, HOP)
    signal = tone([57, 61, 64], 1.0)
    act = np.zeros(12, aubio.float_type)
    act[2] = act[7] = 0.9
    out = np.zeros(12, aubio.float_type)
    for i in range(len(signal) // HOP):
        out = o.do_activations(pv(signal[i * HOP:(i + 1) * HOP]), act)
    assert set(np.nonzero(out)[0]) == {2, 7}
    assert_allclose(o.get_activations(), act)
    with pytest.raises(ValueError):
        o.do_activations(pv(signal[:HOP]), np.zeros(11, aubio.float_type))


def test_reset() -> None:
    o, _ = run(tone([57, 61, 64], 1.0))
    assert o.get_count() > 0
    o.reset()
    assert o.get_count() == 0 and o.get_level() == -200.0
    assert np.all(np.array(o.get_amplitudes()) == 0)


def test_getters_shapes() -> None:
    o, _ = run(tone([57], 0.5))
    assert o.get_positions().shape == (aubio.notefinder.MAXNOTES,)
    assert o.get_amplitudes().shape == (aubio.notefinder.MAXNOTES,)
    assert o.get_slow_amplitudes().shape == (aubio.notefinder.MAXNOTES,)
    assert o.get_ids().shape == (aubio.notefinder.MAXNOTES,)
    assert o.get_activations().shape == (12,)
    assert o.get_spectrum().shape == (aubio.notefinder.NBANDS,)
    assert o.get_folded().shape == (aubio.notefinder.BPO,)
    assert isinstance(o.get_count(), int) and isinstance(o.get_level(), float)
    assert o.buf_size == WIN and o.samplerate == SR


def test_frontends_and_their_defaults() -> None:
    o = aubio.notefinder(WIN, SR)
    assert o.get_frontend() == "nn"
    nn_threshold = o.get_threshold()
    o.set_frontend("dsp")
    assert o.get_frontend() == "dsp"
    assert o.get_threshold() != nn_threshold
    o.set_threshold(0.5)
    assert o.get_threshold() == 0.5
    o.set_frontend("nn")
    assert o.get_threshold() == nn_threshold
    with pytest.raises(ValueError):
        o.set_frontend("cnn")


@pytest.mark.parametrize("name, good, bad", [
    ("threshold", 0.4, 1.5), ("release", 0.2, -0.1), ("attack", 0.9, 0.0), ("smoothing", 0.3, 1.0),
    ("blur", 0.5, 2.0), ("contrast", 4.0, 0.5), ("exponent", 1.5, 3.0), ("jump", 1.5, 5.0),
    ("silence", -60.0, 10.0), ("tuning", 442.0, 100.0)])
def test_parameters(name: str, good: float, bad: float) -> None:
    o = aubio.notefinder(WIN, SR)
    getattr(o, "set_" + name)(good)
    assert getattr(o, "get_" + name)() == pytest.approx(good)
    with pytest.raises(ValueError):
        getattr(o, "set_" + name)(bad)
    assert getattr(o, "get_" + name)() == pytest.approx(good)


def test_range() -> None:
    o = aubio.notefinder(WIN, SR)
    o.set_range(80.0, 1000.0)
    assert (o.get_fmin(), o.get_fmax()) == (80.0, 1000.0)
    for fmin, fmax in [(20.0, 1000.0), (500.0, 400.0), (80.0, 20000.0)]:
        with pytest.raises(ValueError):
            o.set_range(fmin, fmax)
    assert (o.get_fmin(), o.get_fmax()) == (80.0, 1000.0)


def test_tuning_moves_positions() -> None:
    # a chord a quarter tone sharp sits between the classes until the tuning follows it
    sharp = 440.0 * 2 ** (0.5 / 12)
    signal = tone([57.5, 61.5, 64.5])

    def at(tuning: float) -> npt.NDArray[np.float32]:
        o, _ = run(signal, "dsp", setup=lambda o: o.set_tuning(tuning))
        pos = np.array(o.get_positions())
        return pos[pos >= 0]

    for p in at(sharp):
        assert min(abs(p - k) for k in (9, 1, 4)) < 0.25


def test_wrong_sizes() -> None:
    o = aubio.notefinder(WIN, SR)
    with pytest.raises(ValueError):
        o(aubio.cvec(1024))
    with pytest.raises(ValueError):
        aubio.notefinder(-1, SR)
