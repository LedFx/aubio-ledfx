"""aubio.sections' provisional drop start through the binding: opt-in, its
states, silence and reset. tests/src/tempo/test-sections-provisional.c checks
it against its reference."""

import numpy as np
import numpy.typing as npt
import pytest

import aubio

SR, HOP, WIN = 30000, 500, 1024
BEAT = 60 / 126
QUIET, LOUD = 48, 80       # beats: a pad alone from QUIET, the loud part from LOUD
Samples = npt.NDArray[np.floating]


@pytest.fixture(scope="module")
def drop() -> Samples:
    """kick, hats and bass for 48 beats, a pad for 32, then the first part
    again, louder"""
    t = np.arange(int(110 * BEAT * SR)) / SR
    tb, th = np.mod(t, BEAT), np.mod(t + BEAT / 2, BEAT)
    noise = np.random.default_rng(0).uniform(-1, 1, len(t))
    x = 0.5 * np.exp(-tb / 0.05) * np.sin(2 * np.pi * 55 * tb) + 0.08 * noise * np.exp(-th / 0.015)
    x += 0.2 * np.sin(2 * np.pi * 55 * t) * (1 - np.exp(-tb / 0.1))
    pad = 0.1 * (np.sin(2 * np.pi * 220 * t) + np.sin(2 * np.pi * 277.2 * t) + np.sin(2 * np.pi * 329.6 * t))
    x = np.where(t < QUIET * BEAT, x, np.where(t < LOUD * BEAT, pad, 3 * x))
    return x.astype(aubio.float_type)


def run(x: Samples, s: aubio.sections, lead: Samples | None = None) -> tuple[Samples, list[int], Samples]:
    """the outputs, the provisional state and its probability on each hop of
    x, for a new tempo object; s first hears lead"""
    t = aubio.tempo("default", 4096, HOP, SR)
    if lead is not None:
        for i in range(0, len(lead) - HOP + 1, HOP):
            s(lead[i:i + HOP], t)
    outs: list[Samples] = []
    states: list[int] = []
    probs: list[float] = []
    for i in range(0, len(x) - HOP + 1, HOP):
        t(x[i:i + HOP])
        outs.append(np.array(s(x[i:i + HOP], t)))
        states.append(s.get_provisional_drop_start())
        probs.append(s.get_provisional_probability())
    return np.array(outs), states, np.array(probs)


def listening() -> aubio.sections:
    s = aubio.sections(WIN, HOP, SR)
    s.set_provisional(True)
    return s


def changes(states: list[int]) -> list[tuple[int, int]]:
    return [(n, v) for n, v in enumerate(states) if v != aubio.sections.PROVISIONAL_NONE]


def test_off_by_default(drop: Samples) -> None:
    s = aubio.sections(WIN, HOP, SR)
    assert s.get_provisional() is False
    _, states, probs = run(drop, s)
    assert not any(states) and not probs.any()


def test_constants() -> None:
    c = aubio.sections
    assert [c.PROVISIONAL_NONE, c.PROVISIONAL_STARTED, c.PROVISIONAL_CONFIRMED, c.PROVISIONAL_WITHDRAWN] == [0, 1, 2, 3]


def test_early_then_confirmed(drop: Samples) -> None:
    """it comes within 0.2 s of the drop, before the drop start, which
    confirms it; the outputs are those without it, to the bit"""
    plain, _, _ = run(drop, aubio.sections(WIN, HOP, SR))
    outs, states, probs = run(drop, listening())
    np.testing.assert_array_equal(outs, plain)
    (first, a), (second, b) = changes(states)
    assert (a, b) == (aubio.sections.PROVISIONAL_STARTED, aubio.sections.PROVISIONAL_CONFIRMED)
    assert 0 <= first * HOP / SR - LOUD * BEAT < 0.2
    assert np.flatnonzero(outs[:, aubio.sections.DROP_START]).tolist() == [second]
    assert np.all((probs >= 0) & (probs <= 1)) and probs[first] == probs[:first + 1].max()


def test_withdrawn_when_the_music_stops(drop: Samples) -> None:
    _, states, _ = run(drop, listening())
    first = changes(states)[0][0]
    x = drop.copy()
    x[(first + 1) * HOP:] = 0
    _, states, probs = run(x, listening())
    (n, a), (m, b) = changes(states)
    assert (n, a, b) == (first, aubio.sections.PROVISIONAL_STARTED, aubio.sections.PROVISIONAL_WITHDRAWN)
    assert (m - n) * HOP / SR < 2
    assert not probs[m:].any()


@pytest.mark.parametrize("level", [0.0, 1e-4])
def test_a_quiet_lead_in_changes_nothing(drop: Samples, level: float) -> None:
    lead = (level * np.random.default_rng(1).standard_normal(SR // 10)).astype(aubio.float_type)
    a = run(drop, listening())
    b = run(drop, listening(), lead)
    assert a[1] == b[1]
    np.testing.assert_array_equal(a[2], b[2])


def test_silence_reports_nothing() -> None:
    _, states, probs = run(np.zeros(10 * SR, aubio.float_type), listening())
    assert not any(states) and not probs.any()


def test_reset(drop: Samples) -> None:
    """a reset forgets one that waits, and leaves it listening"""
    s = listening()
    a = run(drop, s)
    s.reset()
    assert s.get_provisional() and s.get_provisional_drop_start() == 0
    first = changes(a[1])[0][0]
    assert changes(run(drop[:(first + 1) * HOP], s)[1]) == [(first, 1)]
    s.reset()
    b = run(drop, s)
    assert a[1] == b[1]
    np.testing.assert_array_equal(a[2], b[2])


def test_turned_off_while_it_waits(drop: Samples) -> None:
    s = listening()
    first = changes(run(drop, s)[1])[0][0]
    s.reset()
    run(drop[:(first + 1) * HOP], s)
    assert s.get_provisional_drop_start() == aubio.sections.PROVISIONAL_STARTED
    s.set_provisional(False)
    assert s.get_provisional_drop_start() == 0 and s.get_provisional_probability() == 0
    s.set_provisional(True)
    assert s.get_provisional()


def noise(level: float, seconds: float) -> Samples:
    """white noise at level dBFS"""
    n = int(seconds * SR) // HOP * HOP
    return (10 ** (level / 20) * np.random.default_rng(3).standard_normal(n)).astype(aubio.float_type)


@pytest.mark.parametrize("seconds", [2, 8])
@pytest.mark.parametrize("level", [-60, -50])
def test_music_under_way_after_noise(drop: Samples, level: float, seconds: float) -> None:
    """noise over the silence threshold (a microphone, a line in), then music
    from 8 beats before its breakdown: the breakdown and the drop start are
    still found, and the early signal is confirmed or withdrawn"""
    x = drop[int((QUIET - 8) * BEAT * SR) // HOP * HOP:]
    alone, _, _ = run(x, listening())
    lead = noise(level, seconds)
    outs, states, _ = run(np.concatenate([lead, x]), listening())
    outs = outs[len(lead) // HOP:]
    start = aubio.sections.DROP_START
    (want,), found = np.flatnonzero(alone[:, start]), np.flatnonzero(outs[:, start])
    assert len(found) == 1 and abs(found[0] - want) * HOP / SR < 1.5
    pad = slice(int(18 * BEAT * SR) // HOP, int(38 * BEAT * SR) // HOP)
    assert (outs[pad, :4].argmax(1) == aubio.sections.BREAKDOWN).mean() > 0.3
    assert [v for _, v in changes(states)] in ([], [1, 2], [1, 3])


@pytest.fixture(scope="module")
def quiet_then_drop(drop: Samples) -> Samples:
    """the same with all that comes before the drop turned down, so that the
    drop itself is a rise of more than 18 dB over everything heard"""
    n = int(LOUD * BEAT * SR)
    return np.concatenate([drop[:n] * 0.2, drop[n:]]).astype(aubio.float_type)


def test_a_drop_that_is_the_rise(quiet_then_drop: Samples) -> None:
    """the second reading that starts at such a rise leaves the decisions
    alone: the drop start is reported"""
    outs, _, _ = run(quiet_then_drop, aubio.sections(WIN, HOP, SR))
    (found,) = np.flatnonzero(outs[:, aubio.sections.DROP_START])
    assert 0 <= found * HOP / SR - LOUD * BEAT < 3


def test_early_signal_at_the_rise(quiet_then_drop: Samples) -> None:
    """a provisional drop start raised at such a rise is confirmed by the
    drop start, not forgotten or withdrawn"""
    outs, states, _ = run(quiet_then_drop, listening())
    (first, a), (second, b) = changes(states)
    assert (a, b) == (aubio.sections.PROVISIONAL_STARTED, aubio.sections.PROVISIONAL_CONFIRMED)
    assert 0 <= first * HOP / SR - LOUD * BEAT < 0.3
    assert np.flatnonzero(outs[:, aubio.sections.DROP_START]).tolist() == [second]


@pytest.mark.parametrize("gap", ["silence", "noise"])
def test_loud_music_is_remembered_for_a_minute(drop: Samples, gap: str) -> None:
    """music, then 62 s of silence or noise: the music that comes next is a
    rise, however loud the first was, so the breakdown is found"""
    x = drop[int((QUIET - 8) * BEAT * SR) // HOP * HOP:]
    quiet = np.zeros(54 * SR, aubio.float_type) if gap == "silence" else noise(-60, 54)
    before = np.concatenate([drop[:20 * SR], quiet, noise(-60, 8)])
    outs, _, _ = run(np.concatenate([before, x]), aubio.sections(WIN, HOP, SR))
    outs = outs[len(before) // HOP:]
    pad = slice(int(18 * BEAT * SR) // HOP, int(38 * BEAT * SR) // HOP)
    assert (outs[pad, :4].argmax(1) == aubio.sections.BREAKDOWN).mean() > 0.8


def test_steady_music_is_read_once(drop: Samples) -> None:
    """music that rises by less than 18 dB over what was heard is not taken
    for music after a lead-in: a level change of the whole gives the same
    sections"""
    a, _, _ = run(drop, listening())
    b, _, _ = run((drop * 0.1).astype(aubio.float_type), listening())
    assert (a[:, :4].argmax(1) == b[:, :4].argmax(1)).mean() > 0.98
