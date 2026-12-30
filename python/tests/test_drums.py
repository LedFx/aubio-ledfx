"""The aubio.drums binding: construction, sizes, accessors and errors.
The C tests (tests/src/onset/test-drums.c, test-drums-kick.c) check the
detection and the kick classifier against its exported model."""

import itertools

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


def kick_and_bass(f0=55.0, drop=True, notes=(55.0, 65.4, 73.4, 49.0), note=0.375, saw=False, sr=SR, dur=10.0):
    """a kick on every beat at 120 bpm and a bassline of sustained notes, its
    onsets a quarter of a beat off the kicks; returns the signal, the kick
    times and the bass-note times"""
    t = np.arange(int(sr * dur)) / sr
    tb = np.mod(t, 0.5)
    ph = f0 * tb + (1.5 * f0 * 0.02 * (1 - np.exp(-tb / 0.02)) if drop else 0)
    x = 0.7 * np.exp(-tb / 0.1) * np.sin(2 * np.pi * ph)
    tt = t + 0.25
    k = np.floor(tt / note).astype(int)
    tn = tt - k * note
    ph = np.array(notes)[k % 4] * tn
    w = 2 * (ph - np.floor(ph + 0.5)) if saw else np.sin(2 * np.pi * ph)
    x = x + 0.3 * np.minimum(1, tn / 0.005) * w
    return x.astype(aubio.float_type), np.arange(0, dur + 0.5, 0.5), np.arange(0, dur + 1, note) - 0.25


def run_kick(d, x, hop=HOP, win=WIN):
    pv = aubio.pvoc(win, hop)
    return np.array([d.do_kick(pv(x[i:i + hop]), x[i:i + hop]).copy() for i in range(0, len(x) - hop + 1, hop)])


def test_do_kick_output():
    d = aubio.drums(WIN, HOP, SR)
    out = d.do_kick(aubio.cvec(WIN), np.zeros(HOP, aubio.float_type))
    assert out.shape == (8,)
    assert out.dtype == aubio.float_type
    assert np.all(out == 0)
    assert d.get_kick_delay() == 2


def test_do_kick_keeps_the_onsets():
    """the first 6 values of do_kick are a call's, bit for bit"""
    x, _, _ = kick_and_bass()
    x = (x + 0.05 * np.random.default_rng(1).standard_normal(len(x))).astype(aubio.float_type)
    pv1, pv2 = aubio.pvoc(WIN, HOP), aubio.pvoc(WIN, HOP)
    d1, d2 = aubio.drums(WIN, HOP, SR), aubio.drums(WIN, HOP, SR)
    for i in range(0, len(x) - HOP + 1, HOP):
        fr = x[i:i + HOP]
        a = d1(pv1(fr)).copy()
        b = d2.do_kick(pv2(fr), fr)
        assert np.array_equal(a, b[:6])


def test_kick_delay_and_range():
    """a probability on exactly the hops 2 after a kick hit, in 0..1; the
    filtered kick is that hit's strength when it passes the threshold"""
    x, _, _ = kick_and_bass()
    d = aubio.drums(WIN, HOP, SR)
    O = run_kick(d, x)
    L = d.get_kick_delay()
    hit = np.concatenate([np.zeros(L), O[:-L, 0]])
    assert np.all((O[:, 6] > 0) == (hit > 0))
    assert np.all((O[:, 6] >= 0) & (O[:, 6] <= 1))
    assert np.array_equal(O[:, 7], np.where((hit > 0) & (O[:, 6] >= 0.3), hit, 0))
    assert (hit > 0).sum() > 20


@pytest.mark.parametrize("sr, hop, win", [(SR, HOP, WIN), (44100, 512, 2048)])
def test_kick_or_bass(sr, hop, win):
    """over 16 kicks and basslines, the kick hits pass the default threshold
    and most bass-note hits do not (the grid of test-drums-kick.c; measured
    at 30, 44.1, 48 and 22.05 kHz: 0.97 to 0.99 of the kicks passed, 0.59 to
    0.83 of the bass notes did not, 0.32 to 0.44 between the means)"""
    pk, pb = [], []
    for f0, drop, notes, saw in itertools.product((45.0, 60.0), (False, True),
                                                  ((55.0, 65.4, 73.4, 49.0), (41.0, 49.0, 82.0, 98.0)), (False, True)):
        x, tk, tbn = kick_and_bass(f0, drop, notes, 0.375, saw, sr=sr)
        d = aubio.drums(win, hop, sr)
        O = run_kick(d, x, hop, win)
        L = d.get_kick_delay()
        for j in np.flatnonzero(O[:, 6] > 0):
            t = (j - L + 1) * hop / sr
            dk, db = np.min(np.abs(t - tk)), np.min(np.abs(t - tbn))
            if t < 1:
                continue
            if dk < 0.05:
                pk.append(O[j, 6])
            elif db < 0.05 and dk > 0.08:
                pb.append(O[j, 6])
    pk, pb = np.array(pk), np.array(pb)
    assert len(pk) > 200 and len(pb) > 30
    assert np.mean(pk >= 0.3) >= 0.9
    assert np.mean(pb < 0.3) >= 0.55
    assert pk.mean() - pb.mean() >= 0.25


def test_kick_features():
    """the features of the last hit classified give its probability"""
    x, _, _ = kick_and_bass(dur=3.0)
    d = aubio.drums(WIN, HOP, SR)
    f = d.get_kick_features()
    assert f.shape == (183,) and np.all(f == 0)
    pv = aubio.pvoc(WIN, HOP)
    n = 0
    for i in range(0, len(x) - HOP + 1, HOP):
        out = d.do_kick(pv(x[i:i + HOP]), x[i:i + HOP])
        if out[6] > 0:
            assert d.kick_probability(d.get_kick_features()) == pytest.approx(out[6], abs=1e-6)
            n += 1
    assert n > 3


def test_kick_threshold():
    d = aubio.drums(WIN, HOP, SR)
    assert d.get_kick_threshold() == pytest.approx(0.3)
    d.set_kick_threshold(0.5)
    assert d.get_kick_threshold() == pytest.approx(0.5)
    d.set_kick_threshold(0)
    assert d.get_kick_threshold() == 0


@pytest.mark.parametrize("bad", [-0.1, 1.5, float("nan")])
def test_bad_kick_threshold(bad):
    d = aubio.drums(WIN, HOP, SR)
    with pytest.raises(ValueError):
        d.set_kick_threshold(bad)
    assert d.get_kick_threshold() == pytest.approx(0.3)


def test_reset():
    """after a reset, the outputs of a new object"""
    x, _, _ = kick_and_bass(dur=4.0)
    d = aubio.drums(WIN, HOP, SR)
    a = run_kick(d, x)
    d.reset()
    b = run_kick(d, x)
    c = run_kick(aubio.drums(WIN, HOP, SR), x)
    assert np.array_equal(a, b) and np.array_equal(a, c)


def test_do_kick_wrong_sizes():
    d = aubio.drums(WIN, HOP, SR)
    with pytest.raises(ValueError):
        d.do_kick(aubio.cvec(WIN), np.zeros(HOP + 1, aubio.float_type))
    with pytest.raises(ValueError):
        d.do_kick(aubio.cvec(2048), np.zeros(HOP, aubio.float_type))
    with pytest.raises(ValueError):
        d.kick_probability(np.zeros(10, aubio.float_type))
    with pytest.raises(TypeError):
        d.do_kick(aubio.cvec(WIN))


def test_shrunk_spectrum():
    """a cvec whose arrays were resized in place is refused, not read past"""
    c = aubio.cvec(WIN)
    c.norm.resize(1, refcheck=False)
    d = aubio.drums(WIN, HOP, SR)
    with pytest.raises(ValueError):
        d(c)
    with pytest.raises(ValueError):
        d.do_kick(c, np.zeros(HOP, aubio.float_type))


# The named getters and index constants (aubio-ledfx 0.6): each getter reads
# one value of the array the last call or do_kick() returned.
GETTERS = [
    ("get_kick", "KICK"),
    ("get_snare", "SNARE"),
    ("get_hat", "HAT"),
    ("get_kick_flux", "KICK_FLUX"),
    ("get_snare_flux", "SNARE_FLUX"),
    ("get_hat_flux", "HAT_FLUX"),
]
KICK_GETTERS = GETTERS + [
    ("get_kick_probability", "KICK_PROBABILITY"),
    ("get_filtered_kick", "FILTERED_KICK"),
]


def drum_kit(seconds=8.0):
    """kick_and_bass with a noise burst between the kicks, for the snare and
    hi-hat bands"""
    x, _, _ = kick_and_bass(dur=seconds)
    t = np.arange(len(x)) / SR
    tb = np.mod(t + 0.25, 0.5)
    noise = np.random.default_rng(2).uniform(-1, 1, len(x))
    return (x + 0.3 * noise * np.exp(-tb / 0.02)).astype(aubio.float_type)


def test_constants():
    D = aubio.drums
    assert [getattr(D, c) for _, c in KICK_GETTERS] == list(range(8))
    assert (D.NOUT, D.KICK_NOUT, D.KICK_NFEAT) == (6, 8, 183)
    d = D(WIN, HOP, SR)
    assert d.KICK == 0 and d(aubio.cvec(WIN)).shape == (D.NOUT,)
    assert d.get_kick_features().shape == (D.KICK_NFEAT,)


def test_getters_before_any_call():
    d = aubio.drums(WIN, HOP, SR)
    for getter, _ in KICK_GETTERS:
        value = getattr(d, getter)()
        assert type(value) is float and value == 0.0


def test_getters_follow_a_call():
    """hop by hop, each getter is the call's output at its index, and the
    do_kick getters stay 0 while only calls run"""
    x = drum_kit()
    pv, d = aubio.pvoc(WIN, HOP), aubio.drums(WIN, HOP, SR)
    seen = np.zeros(6, bool)
    for i in range(0, len(x) - HOP + 1, HOP):
        out = d(pv(x[i:i + HOP]))
        for getter, index in GETTERS:
            assert getattr(d, getter)() == out[getattr(aubio.drums, index)], getter
        assert d.get_kick_probability() == 0 and d.get_filtered_kick() == 0
        seen |= out != 0
    assert seen.all(), seen


def test_getters_follow_do_kick():
    """hop by hop, each getter is do_kick's output at its index"""
    x = drum_kit()
    pv, d = aubio.pvoc(WIN, HOP), aubio.drums(WIN, HOP, SR)
    seen = np.zeros(8, bool)
    for i in range(0, len(x) - HOP + 1, HOP):
        hop = x[i:i + HOP]
        out = d.do_kick(pv(hop), hop)
        for getter, index in KICK_GETTERS:
            assert getattr(d, getter)() == out[getattr(aubio.drums, index)], getter
        seen |= out != 0
    assert seen.all(), seen


def test_getters_read_the_last_array():
    """after do_kick, a call: the first six getters follow the call, the
    last two keep do_kick's values"""
    x = drum_kit(2.0)
    pv, d = aubio.pvoc(WIN, HOP), aubio.drums(WIN, HOP, SR)
    for i in range(0, len(x) - HOP + 1, HOP):
        kick = d.do_kick(pv(x[i:i + HOP]), x[i:i + HOP]).copy()
    out = d(pv(x[:HOP]))
    assert [getattr(d, g)() for g, _ in GETTERS] == list(out)
    assert d.get_kick_probability() == kick[6] and d.get_filtered_kick() == kick[7]


@pytest.mark.parametrize("last", ["call", "do_kick"])
def test_reset_clears_what_the_getters_read(last: str) -> None:
    """whichever ran last, also when both are used in turn, and in the arrays
    that the caller has"""
    x = drum_kit()
    pv, d = aubio.pvoc(WIN, HOP), aubio.drums(WIN, HOP, SR)
    seen: set[str] = set()
    outputs: dict[str, np.ndarray] = {}
    for n, i in enumerate(range(0, len(x) - HOP + 1, HOP)):
        hop = x[i:i + HOP]
        kind = last if n % 2 else "do_kick"
        outputs[kind] = d(pv(hop)) if kind == "call" else d.do_kick(pv(hop), hop)
        if kind != last:
            continue
        found = {getter for getter, _ in KICK_GETTERS if getattr(d, getter)() != 0}
        if found - seen:
            seen |= found
            d.reset()
            assert [getattr(d, getter)() for getter, _ in KICK_GETTERS] == [0] * 8
            assert not any(out.any() for out in outputs.values())
    assert seen == {getter for getter, _ in KICK_GETTERS}


def test_getters_refuse_a_resized_output():
    """the caller holds the output array: a getter raises, never reads past
    it, once that array was shrunk or retyped"""
    d = aubio.drums(WIN, HOP, SR)
    out = d.do_kick(aubio.cvec(WIN), np.zeros(HOP, aubio.float_type))
    out.resize(0, refcheck=False)
    with pytest.raises(ValueError):
        d.get_filtered_kick()
    with pytest.raises(ValueError):
        d.get_kick()
