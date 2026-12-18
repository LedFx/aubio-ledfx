"""The getters that name the values of a call's output (aubio-ledfx 0.6):
tempo.is_beat(), onset.is_onset(), pitch.get_pitch(),
specdesc.get_descriptor() and notes.get_note_on(), get_velocity() and
get_note_off(). Each reads one value of the array the last call returned, so
hop by hop it equals that value. drums and sections have their own tests."""

import numpy as np
import pytest

import aubio

SR, HOP, WIN = 30000, 500, 1024


def music(seconds=6, bpm=120):
    """a 55 Hz kick on every beat and a tone that changes on each one"""
    t = np.arange(SR * seconds) / SR
    beat = 60 / bpm
    tb, n = np.mod(t, beat), np.floor(t / beat).astype(int)
    x = 0.6 * np.exp(-tb / 0.06) * np.sin(2 * np.pi * 55 * tb)
    freqs = np.array([220.0, 330.0, 262.0, 392.0])[n % 4]
    x += 0.3 * np.exp(-tb / 0.3) * np.sin(2 * np.pi * freqs * t)
    return x.astype(aubio.float_type)


def hops(x):
    return [x[i:i + HOP] for i in range(0, len(x) - HOP + 1, HOP)]


def test_tempo_is_beat():
    t = aubio.tempo("default", 4096, HOP, SR)
    assert t.is_beat() is False
    beats = 0
    for hop in hops(music()):
        out = t(hop)
        assert t.is_beat() is bool(out[0] != 0)
        beats += t.is_beat()
    assert beats > 3


def test_onset_is_onset():
    o = aubio.onset("hfc", WIN, HOP, SR)
    assert o.is_onset() is False
    onsets = 0
    for hop in hops(music()):
        out = o(hop)
        assert o.is_onset() is bool(out[0] != 0)
        onsets += o.is_onset()
    assert onsets > 3


@pytest.mark.parametrize("unit", ["Hz", "midi"])
def test_pitch_get_pitch(unit):
    p = aubio.pitch("yinfft", 2048, HOP, SR)
    p.set_unit(unit)
    assert p.get_pitch() == 0.0
    found = 0
    for hop in hops(music()):
        out = p(hop)
        assert type(p.get_pitch()) is float and p.get_pitch() == out[0]
        found += p.get_pitch() > 0
    assert found > 10


def test_specdesc_get_descriptor():
    pv, s = aubio.pvoc(WIN, HOP), aubio.specdesc("hfc", WIN)
    for hop in hops(music(1)):
        out = s(pv(hop))
        assert s.get_descriptor() == out[0]
    assert s.get_descriptor() > 0


def test_notes_getters():
    n = aubio.notes("default", 2048, HOP, SR)
    assert (n.get_note_on(), n.get_velocity(), n.get_note_off()) == (0.0, 0.0, 0.0)
    started = 0
    for hop in hops(music()):
        out = n(hop)
        assert [n.get_note_on(), n.get_velocity(), n.get_note_off()] == list(out)
        started += n.get_note_on() > 0
    assert started > 2


@pytest.mark.parametrize("cls, getter", [
    (aubio.tempo, "is_beat"),
    (aubio.onset, "is_onset"),
    (aubio.pitch, "get_pitch"),
    (aubio.notes, "get_note_on"),
    (aubio.specdesc, "get_descriptor"),
])
def test_getters_need_an_initialised_object(cls, getter):
    with pytest.raises(RuntimeError):
        getattr(cls.__new__(cls), getter)()


def test_getters_refuse_a_resized_output():
    n = aubio.notes("default", 2048, HOP, SR)
    out = n(np.zeros(HOP, aubio.float_type))
    out.resize(1, refcheck=False)
    assert n.get_note_on() == out[0]
    with pytest.raises(ValueError):
        n.get_note_off()
