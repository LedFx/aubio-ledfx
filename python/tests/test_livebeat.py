"""aubio.livebeat with a made-up model: what the class does, not how well it hears."""

import copy
import pickle
import sys
import threading
import time
import weakref

import numpy as np
import pytest
from livebeat_model import made_up_model

import aubio

HOP, SAMPLERATE = 500, 30000


def tracker() -> aubio.livebeat:
    return aubio.livebeat(made_up_model(), HOP, SAMPLERATE)


def sound(seconds: float = 20) -> np.ndarray:
    n = int(seconds * SAMPLERATE) // HOP * HOP
    t = np.arange(n) / SAMPLERATE
    noise = np.random.default_rng(0).uniform(-0.5, 0.5, n)
    return (noise * np.exp(-(t % 0.5) / 0.05)).astype(aubio.float_type).reshape(-1, HOP)


def test_beats_are_counted_and_have_a_time() -> None:
    o, found = tracker(), 0
    for i, hop in enumerate(sound()):
        beat = o(hop)
        assert type(beat) is bool
        found += beat
        assert o.get_count() == found
        if beat:
            # known about when it is due: never a tenth of a second from it
            assert abs(o.get_last_s() - (i + 1) * HOP / SAMPLERATE) < 0.1
            assert o.get_last() == pytest.approx(o.get_last_s() * SAMPLERATE, abs=1)
            assert o.get_last_ms() == pytest.approx(1000 * o.get_last_s())
        assert 0 <= o.get_activation() <= 1
    assert found > 4
    assert o.get_bpm() == pytest.approx(60 / o.get_period_s())
    assert 0 <= o.get_confidence() <= 1


def test_nothing_is_known_before_the_first_beat() -> None:
    o = tracker()
    assert (o.get_count(), o.get_last(), o.get_position(), o.get_bpm()) == (0, 0, 0, 0)
    assert (o.hop_size, o.samplerate) == (HOP, SAMPLERATE)


@pytest.mark.parametrize("bad", [np.nan, np.inf, 1e11])
def test_a_hop_with_a_bad_sample_is_silence(bad: float) -> None:
    hops = sound(10)
    silent, spoilt = hops.copy(), hops.copy()
    silent[100] = 0
    spoilt[100, 7] = bad
    a, b = tracker(), tracker()
    for x, y in zip(silent, spoilt, strict=True):
        assert a(x) == b(y)
        assert a.get_activation() == b.get_activation()


def test_it_needs_a_model() -> None:
    model = made_up_model()
    with pytest.raises(TypeError, match="missing argument 'model'"):
        aubio.livebeat()  # type: ignore[call-arg]
    with pytest.raises(TypeError, match="must be bytes, not str"):
        aubio.livebeat("model")  # type: ignore[arg-type]
    with pytest.raises(TypeError, match=r"at most 3 arguments \(4 given\)"):
        aubio.livebeat(model, HOP, SAMPLERATE, 0)  # type: ignore[call-arg]
    for wrong in (b"", model[:-2], model + b"xx", b"x" + model[1:]):
        with pytest.raises(RuntimeError, match="not a model"):
            aubio.livebeat(wrong)
    infinite = model[:-101] + b"\x7c" + model[-100:]
    with pytest.raises(RuntimeError, match="damaged"):
        aubio.livebeat(infinite)
    assert aubio.livebeat(model=model, hop_size=HOP).samplerate == 44100


@pytest.mark.parametrize("name", ["hop_size", "samplerate"])
def test_its_numbers(name: str) -> None:
    model = made_up_model()
    default = {"hop_size": 512, "samplerate": 44100}
    assert getattr(aubio.livebeat(model, **{name: 0}), name) == default[name]
    assert getattr(aubio.livebeat(model, **{name: 1000}), name) == 1000
    for wrong, error in ((-1, ValueError), ("x", TypeError), (1.5, TypeError)):
        with pytest.raises(error, match=f"argument '{name}'"):
            aubio.livebeat(model, **{name: wrong})  # type: ignore[arg-type]
    with pytest.raises(RuntimeError, match="can not be over 768000"):
        aubio.livebeat(model, samplerate=768001)


def test_the_beat_goes_on_through_silence_for_as_long_as_asked() -> None:
    found = {}
    for hold in (0, 3):
        o = tracker()
        assert o.get_hold_s() == 2
        o.set_hold_s(hold)
        for hop in sound():
            o(hop)
        assert o.get_bpm() > 0
        assert not o.is_holding()
        silence = np.zeros(HOP, aubio.float_type)
        # to rest, or into the hold
        for _ in range(100):
            o(silence)
        beats = [o(silence) for _ in range(60)]
        found[hold] = (any(beats), o.is_holding())
        for _ in range(300):
            o(silence)
        rest = o.get_position()
        assert rest == int(rest)
        assert not any(o(silence) for _ in range(300))
        assert (o.get_position(), o.is_holding(), o.get_confidence()) == (
            rest,
            False,
            0,
        )
    assert found == {0: (False, False), 3: (True, True)}
    for wrong in (-1, 10.5, np.nan):
        with pytest.raises(ValueError, match="hold should be from 0 to 10 s"):
            o.set_hold_s(wrong)
    assert o.get_hold_s() == 3


def test_beats_that_are_only_assumed_are_told_apart() -> None:
    o = tracker()
    for hop in sound():
        o(hop)
    assert not o.is_holding()
    silence = np.zeros(HOP, aubio.float_type)
    # the network still finds beats in what it heard just before
    assumed = [o.is_holding() for _ in range(130) if o(silence)]
    assert assumed[-1]
    assert assumed == sorted(assumed)


def test_its_input() -> None:
    o = tracker()
    other = np.float32 if aubio.float_type == "float64" else np.float64
    for wrong in (
        [0.0],
        None,
        np.zeros(HOP, other),
        np.zeros((1, HOP), aubio.float_type),
    ):
        with pytest.raises((TypeError, ValueError), match="input of livebeat"):
            o(wrong)  # type: ignore[arg-type]
    with pytest.raises(ValueError, match=f"must have length {HOP}, not 3"):
        o(np.zeros(3, aubio.float_type))


def test_the_object() -> None:
    o = tracker()
    for refused in (pickle.dumps, copy.copy, copy.deepcopy, weakref.ref):
        with pytest.raises(TypeError):
            refused(o)
    with pytest.raises(RuntimeError, match="can't be set up again: make a new one"):
        o.__init__(made_up_model())  # type: ignore[misc]
    with pytest.raises(TypeError):
        type("Subclass", (aubio.livebeat,), {})
    public = [name for name in dir(aubio.livebeat) if not name.startswith("_")]
    assert [n for n in public if not getattr(aubio.livebeat, n).__doc__] == []


def test_only_one_thread_at_a_time() -> None:
    """It lets go of the GIL, so others can call it meanwhile. They are refused, and
    don't harm it."""
    o, hops = tracker(), sound(2)
    done: list[int] = []
    refused: list[str] = []

    def play() -> None:
        for hop in hops:
            try:
                o(hop)
                done.append(1)
            except RuntimeError as error:
                refused.append(str(error))
            try:
                o.get_position()
            except RuntimeError as error:
                refused.append(str(error))

    before = sys.getswitchinterval()
    sys.setswitchinterval(1e-6)
    end = time.monotonic() + 30
    try:
        while not (done and refused) and time.monotonic() < end:
            threads = [threading.Thread(target=play) for _ in range(4)]
            for thread in threads:
                thread.start()
            for thread in threads:
                thread.join()
    finally:
        sys.setswitchinterval(before)
    assert done
    assert set(refused) == {"another thread is calling this aubio.livebeat"}
    assert np.isfinite(o.get_activation())
