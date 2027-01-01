"""After reset() an object gives what a new one with the same settings gives, bit by
bit. tests/src/test-reset.c does the same for the C library, with every method."""

from __future__ import annotations

from collections.abc import Callable
from typing import NamedTuple

import numpy as np
import pytest
from livebeat_model import made_up_model
from numpy.typing import NDArray

import aubio

Array = NDArray[np.floating]
SAMPLERATE, HOP, WINDOW = 44100, 512, 1024
AUDIO = (WINDOW, HOP, SAMPLERATE)


def sound(seed: int) -> Array:
    """4 s of a tone with a burst of noise at every half second"""
    time = np.arange(4 * SAMPLERATE // HOP * HOP) / SAMPLERATE
    noise = np.random.default_rng(seed).uniform(-0.5, 0.5, len(time))
    tone = 0.2 * np.sin(2 * np.pi * 110 * (seed + 1) * time)
    return (tone + noise * np.exp(-(time % 0.5) / 0.05)).astype(aubio.float_type)


class Case(NamedTuple):
    make: Callable[[], object]
    # what is set, to another value than the default
    settings: dict[str, tuple[object, ...]]


CASES = {
    "pvoc": Case(lambda: aubio.pvoc(WINDOW, HOP), {"set_window": ("hamming",)}),
    "onset": Case(
        lambda: aubio.onset("specflux", *AUDIO),
        {
            "set_threshold": (0.2,),
            "set_delay": (100,),
            "set_awhitening": (1,),
            "set_silence": (-60,),
            "set_compression": (5,),
            "set_minioi_ms": (30,),
        },
    ),
    "onset low latency": Case(
        lambda: aubio.onset("specflux", *AUDIO), {"set_low_latency": (1,)}
    ),
    "tempo": Case(
        lambda: aubio.tempo("default", *AUDIO),
        {
            "set_threshold": (0.2,),
            "set_bar_length": (3,),
            "set_fast_response": (0,),
            "set_tatum_signature": (6,),
            "set_delay": (100,),
            "set_silence": (-80,),
            "set_hold_s": (1,),
            "set_prior": (100, 0.8),
        },
    ),
    "tempo beatnn": Case(
        lambda: aubio.tempo("beatnn", *AUDIO), {"set_phase_advance_ms": (20,)}
    ),
    "pitch": Case(
        lambda: aubio.pitch("yinfft", *AUDIO),
        {"set_unit": ("midi",), "set_tolerance": (0.7,), "set_silence": (-60,)},
    ),
    "pitch pyinfft": Case(
        lambda: aubio.pitch("pyinfft", *AUDIO), {"set_unit": ("cent",)}
    ),
    "notes": Case(
        lambda: aubio.notes("default", *AUDIO),
        {"set_silence": (-60,), "set_release_drop": (5,), "set_minioi_ms": (50,)},
    ),
    "pcen": Case(
        lambda: aubio.pcen(HOP),
        {"set_gain": (0.8,), "set_bias": (1,), "set_time_constant": (0.2,)},
    ),
    "sections": Case(
        lambda: aubio.sections(*AUDIO),
        {"set_silence": (-60,), "set_provisional": (1,)},
    ),
    "livebeat": Case(
        lambda: aubio.livebeat(made_up_model(), HOP, SAMPLERATE), {"set_hold_s": (1,)}
    ),
    "digital_filter": Case(
        lambda: aubio.digital_filter(7), {"set_a_weighting": (SAMPLERATE,)}
    ),
    "drums": Case(
        lambda: aubio.drums(*AUDIO),
        {"set_threshold": (0.5,), "set_kick_threshold": (0.2,)},
    ),
    "notefinder": Case(
        lambda: aubio.notefinder(WINDOW, SAMPLERATE),
        {"set_range": (100, 2000), "set_threshold": (0.3,), "set_silence": (-60,)},
    ),
    "notefinder dsp": Case(
        lambda: aubio.notefinder(WINDOW, SAMPLERATE),
        {"set_frontend": ("dsp",), "set_smoothing": (0.9,), "set_contrast": (1.5,)},
    ),
}


def values(of: object) -> list[object]:
    """what its getters give"""
    names = [n for n in dir(of) if n.startswith(("get_", "is_", "was_"))]
    found: list[object] = []
    for name in sorted(set(names) - {"get_probability"}):
        value = getattr(of, name)()
        found.append((name, value.tolist() if isinstance(value, np.ndarray) else value))
    return found


def results(of: object, samples: Array) -> list[object]:
    """what each hop gives"""
    found: list[object] = [values(of)]
    beats = aubio.tempo("default", *AUDIO)
    pvoc = aubio.pvoc(WINDOW, HOP)
    for hop in samples.reshape(-1, HOP):
        if isinstance(of, aubio.sections):
            beats(hop)
            given = of(hop, beats)
        elif isinstance(of, aubio.pvoc):
            spectrum = of(hop)
            found.append([spectrum.norm.tolist(), spectrum.phas.tolist()])
            given = of.rdo(spectrum)
        elif isinstance(of, aubio.drums):
            spectrum = pvoc(hop)
            found.append(of(spectrum).tolist())
            given = of.do_kick(spectrum, hop)
        elif isinstance(of, aubio.notefinder):
            given = of(pvoc(hop))
        else:
            assert callable(of)
            given = of(np.abs(hop) if isinstance(of, aubio.pcen) else hop)
        found += [given if isinstance(given, bool) else given.tolist(), values(of)]
    return found


@pytest.mark.parametrize("name", CASES)
def test_reset_gives_a_new_object_with_the_same_settings(name: str) -> None:
    used, new = CASES[name].make(), CASES[name].make()
    for of in (used, new):
        for setter, arguments in CASES[name].settings.items():
            getattr(of, setter)(*arguments)
    first = results(used, sound(0))
    assert first != results(new, sound(1))  # the sounds tell objects apart
    new = CASES[name].make()
    for setter, arguments in CASES[name].settings.items():
        getattr(new, setter)(*arguments)
    getattr(used, "reset")()
    assert results(used, sound(1)) == results(new, sound(1))


def test_quiet_song_after_a_loud_one() -> None:
    """has its onsets from the start only after a reset: the whitening keeps the level
    of the loud one"""
    quiet = (sound(1) / 100).astype(aubio.float_type)
    found = {}
    for reset in (False, True):
        onset = aubio.onset("specflux", *AUDIO)
        for hop in sound(0).reshape(-1, HOP):
            onset(hop)
        if reset:
            onset.reset()
        found[reset] = sum(onset(h)[0] > 0 for h in quiet.reshape(-1, HOP))
    assert found[False] == 0 and found[True] >= 5


def test_every_class_with_a_reset_is_here() -> None:
    with_reset = {n for n, of in vars(aubio).items() if hasattr(of, "reset")}
    assert with_reset == {name.split()[0] for name in CASES}


def test_the_array_of_the_last_call() -> None:
    """is 0 where getters read it, and stays where none does"""
    tempo, hop = aubio.tempo(), sound(0)[:HOP]
    out = tempo(hop)
    out[0] = 0.5
    assert tempo.is_beat()
    tempo.reset()
    assert out[0] == 0 and not tempo.is_beat() and tempo(hop) is out
    pvoc = aubio.pvoc(WINDOW, HOP)
    before = pvoc(hop).norm.copy()
    spectrum = pvoc(hop)
    assert spectrum.norm.any()
    held = spectrum.norm.copy()
    pvoc.reset()
    np.testing.assert_array_equal(spectrum.norm, held)
    np.testing.assert_array_equal(pvoc(hop).norm, before)


def test_refused_reset_changes_nothing() -> None:
    tempo = aubio.tempo()
    out = tempo(aubio.fvec(512))
    out.resize(2, refcheck=False)
    with pytest.raises(ValueError, match="resized"):
        tempo.reset()
    with pytest.raises(ValueError, match="before the first block"):
        tempo.set_fast_response(0)
    out.resize(1, refcheck=False)
    tempo.reset()
    tempo.set_fast_response(0)
