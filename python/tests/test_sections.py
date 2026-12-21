"""The aubio.sections binding: construction, outputs, reset, errors, and that
it leaves the tempo object alone. tests/src/tempo/test-sections.c checks the
classifier against the model it was exported from."""

import numpy as np
import numpy.typing as npt
import pytest

import aubio

SR, HOP, WIN = 30000, 500, 1024
Samples = npt.NDArray[np.floating]


def kicks(seconds=12, bpm=126, seed=0):
    """a 55 Hz kick on every beat and hats between, over a little noise"""
    rng = np.random.default_rng(seed)
    t = np.arange(SR * seconds) / SR
    beat = 60 / bpm
    tb, th = np.mod(t, beat), np.mod(t + beat / 2, beat)
    x = 0.5 * np.exp(-tb / 0.05) * np.sin(2 * np.pi * 55 * tb)
    x += 0.08 * rng.uniform(-1, 1, len(t)) * np.exp(-th / 0.015)
    return x.astype(aubio.float_type)


def run(x, s, t=None):
    t = t or aubio.tempo("default", 4096, HOP, SR)
    outs = []
    for i in range(0, len(x) - HOP + 1, HOP):
        t(x[i:i + HOP])
        outs.append(np.array(s(x[i:i + HOP], t)))
    return np.array(outs)


def test_defaults():
    s = aubio.sections()
    assert (s.buf_size, s.hop_size, s.samplerate) == (1024, 512, 44100)


def test_before_any_beat():
    s = aubio.sections(WIN, HOP, SR)
    t = aubio.tempo("default", 4096, HOP, SR)
    out = s(np.zeros(HOP, aubio.float_type), t)
    assert out.shape == (8,) and out.dtype == aubio.float_type
    np.testing.assert_allclose(out, [1, 0, 0, 0, 0.4, 0, 0, 0], atol=1e-6)
    assert s.get_section() == 0 and s.get_beats() == 0 and s.get_breakdown() == 0
    assert s.get_intensity() == pytest.approx(0.4)
    assert s.get_features().shape == (144,) and not s.get_features().any()


def test_outputs_on_beats():
    s = aubio.sections(WIN, HOP, SR)
    outs = run(kicks(), s)
    assert s.get_beats() > 15
    np.testing.assert_allclose(outs[:, :4].sum(1), 1, atol=1e-5)
    assert np.all((outs[:, 4] >= 0) & (outs[:, 4] <= 1))
    assert set(np.unique(outs[:, 5:7])) <= {0, 1}
    assert np.all((outs[:, 7] >= 0) & (outs[:, 7] <= 1))
    assert np.isfinite(s.get_features()).all()
    assert s.get_section() == int(np.argmax(outs[-1, :4]))


def test_silence_is_finite():
    s = aubio.sections(WIN, HOP, SR)
    outs = run(np.zeros(SR * 5, aubio.float_type), s)
    assert np.isfinite(outs).all() and s.get_beats() == 0


def test_reset():
    x = kicks()
    a, b = aubio.sections(WIN, HOP, SR), aubio.sections(WIN, HOP, SR)
    run(x, a)
    a.reset()
    assert a.get_beats() == 0
    np.testing.assert_array_equal(run(x, a), run(x, b))


def test_tempo_untouched():
    x = kicks()
    alone, read = aubio.tempo("default", 4096, HOP, SR), aubio.tempo("default", 4096, HOP, SR)
    s = aubio.sections(WIN, HOP, SR)
    for i in range(0, len(x) - HOP + 1, HOP):
        fr = x[i:i + HOP]
        a, b = alone(fr)[0], read(fr)[0]
        s(fr, read)
        assert a == b
        assert alone.get_bpm() == read.get_bpm() and alone.get_phase() == read.get_phase()
        assert alone.get_last() == read.get_last()


def test_phase_advance():
    """a tempo that reports its beats early: every beat but the first (only
    part of a beat) is still analysed, on the hop of the beat itself (26 ms
    is 2 hops here)"""
    x = kicks()
    t = aubio.tempo("default", 4096, HOP, SR)
    t.set_phase_advance_ms(26)
    s = aubio.sections(WIN, HOP, SR)
    reported, analysed = [], []
    for n, i in enumerate(range(0, len(x) - HOP + 1, HOP)):
        if t(x[i:i + HOP])[0]:
            reported.append(n)
        nb = s.get_beats()
        s(x[i:i + HOP], t)
        if s.get_beats() != nb:
            analysed.append(n)
    assert len(reported) > 15
    assert analysed == [n + 2 for n in reported[1:] if n + 2 < len(x) // HOP]


def test_do_features():
    s = aubio.sections(WIN, HOP, SR)
    out = s.do_features(np.zeros(144, aubio.float_type))
    assert out.shape == (8,) and s.get_beats() == 1
    assert out[:4].sum() == pytest.approx(1, abs=1e-5)
    with pytest.raises(ValueError):
        s.do_features(np.zeros(10, aubio.float_type))


def test_wrong_input():
    s = aubio.sections(WIN, HOP, SR)
    t = aubio.tempo("default", 4096, HOP, SR)
    with pytest.raises(ValueError):
        s(np.zeros(HOP + 1, aubio.float_type), t)
    with pytest.raises(TypeError):
        s(np.zeros(HOP, aubio.float_type), aubio.onset("default", 1024, HOP, SR))


@pytest.mark.parametrize("args", [(1000, HOP, SR), (-1, HOP, SR), (WIN, 2048, SR), (WIN, -1, SR), (WIN, HOP, 4000)])
def test_bad_construction(args):
    with pytest.raises((ValueError, RuntimeError)):
        aubio.sections(*args)


# The named getters and index constants (aubio-ledfx 0.6): each getter reads
# one value of the array the last call or do_features() returned.
CLASSES = ["OTHER", "BUILDUP", "DROP", "BREAKDOWN"]


def test_constants():
    S = aubio.sections
    assert [getattr(S, c) for c in CLASSES] == [0, 1, 2, 3]
    assert (S.INTENSITY, S.BREAKDOWN_FLAG, S.DROP_START, S.RISER, S.NOUT) == (4, 5, 6, 7, 8)
    s = S(WIN, HOP, SR)
    assert s.get_features().shape == (S.NFEAT,)


def check_getters(s, out):
    for c in CLASSES:
        index = getattr(aubio.sections, c)
        assert s.get_probability(index) == out[index], c
    assert s.get_intensity() == pytest.approx(out[aubio.sections.INTENSITY], abs=1e-6)
    assert s.get_breakdown() == out[aubio.sections.BREAKDOWN_FLAG]
    assert s.get_drop_start() is bool(out[aubio.sections.DROP_START])
    assert s.get_riser() == pytest.approx(out[aubio.sections.RISER], abs=1e-6)


def test_getters_before_any_call():
    s = aubio.sections(WIN, HOP, SR)
    assert [s.get_probability(i) for i in range(4)] == [0.0] * 4
    assert s.get_drop_start() is False


def test_getters_follow_each_hop():
    """hop by hop, each getter is the call's output at its index"""
    x = kicks()
    s, t = aubio.sections(WIN, HOP, SR), aubio.tempo("default", 4096, HOP, SR)
    changed = 0
    for i in range(0, len(x) - HOP + 1, HOP):
        t(x[i:i + HOP])
        out = s(x[i:i + HOP], t)
        check_getters(s, out)
        changed += out[0] != 1
    assert changed > 0


def test_getters_follow_do_features():
    s = aubio.sections(WIN, HOP, SR)
    run(kicks(), s)
    features = s.get_features().copy()
    rng = np.random.default_rng(3)
    for _ in range(20):
        out = s.do_features(features + rng.normal(0, 1, features.shape).astype(aubio.float_type))
        check_getters(s, out)


@pytest.mark.parametrize("bad", [-1, 4, 7])
def test_bad_probability_index(bad):
    with pytest.raises(ValueError):
        aubio.sections(WIN, HOP, SR).get_probability(bad)


def test_getters_refuse_a_resized_output():
    s = aubio.sections(WIN, HOP, SR)
    out = s(np.zeros(HOP, aubio.float_type), aubio.tempo("default", 4096, HOP, SR))
    out.resize(2, refcheck=False)
    assert s.get_probability(aubio.sections.BUILDUP) == out[1]
    with pytest.raises(ValueError):
        s.get_probability(aubio.sections.DROP)
    with pytest.raises(ValueError):
        s.get_drop_start()


def music(seconds: int = 16, bpm: float = 126, seed: int = 0) -> Samples:
    """kick and hats, then a pad over them from half way, then a bass"""
    x = kicks(seconds, bpm, seed)
    t = np.arange(len(x)) / SR
    pad = 0.1 * (np.sin(2 * np.pi * 220 * t) + np.sin(2 * np.pi * 277.2 * t) + np.sin(2 * np.pi * 329.6 * t))
    x = x + np.where(t >= seconds / 2, pad, 0) + np.where(t >= 3 * seconds / 4, 0.2 * np.sin(2 * np.pi * 55 * t), 0)
    return x.astype(aubio.float_type)


def hops(x: Samples | None) -> list[Samples]:
    """x in hops (none for None)"""
    return [] if x is None else [x[i:i + HOP] for i in range(0, len(x) - HOP + 1, HOP)]


def heard(x: Samples, lead: Samples | None = None, gaps: dict[int, Samples] | None = None
          ) -> tuple[Samples, aubio.sections]:
    """sections' outputs at each hop of x, by a tempo object that hears only x;
    the sections object first hears lead, and gaps[i] after hop i"""
    t, s = aubio.tempo("default", 4096, HOP, SR), aubio.sections(WIN, HOP, SR)
    for h in hops(lead):
        s(h, t)
    outs = []
    for k, i in enumerate(range(0, len(x) - HOP + 1, HOP)):
        t(x[i:i + HOP])
        outs.append(np.array(s(x[i:i + HOP], t)))
        for h in hops((gaps or {}).get(k)):
            s(h, t)
    return np.array(outs), s


@pytest.mark.parametrize("level", [0.0, 1e-4])
def test_a_quiet_lead_in_changes_nothing(level: float) -> None:
    """0.1 s of silence or -80 dB noise before the music leaves every output
    as it is without it (a stream that starts in the middle of a track)"""
    x = music()
    lead = (level * np.random.default_rng(1).standard_normal(SR // 10)).astype(aubio.float_type)
    a, sa = heard(x)
    b, sb = heard(x, lead)
    assert sa.get_beats() > 20
    np.testing.assert_array_equal(a, b)


def features(x: Samples, gaps: dict[int, Samples] | None = None) -> dict[int, Samples]:
    """the features of each beat, by the hop it was analysed on, as heard()"""
    t, s = aubio.tempo("default", 4096, HOP, SR), aubio.sections(WIN, HOP, SR)
    out: dict[int, Samples] = {}
    nb = 0
    for k, i in enumerate(range(0, len(x) - HOP + 1, HOP)):
        t(x[i:i + HOP])
        s(x[i:i + HOP], t)
        if s.get_beats() != nb:
            nb = s.get_beats()
            out[k] = np.array(s.get_features())
        for h in hops((gaps or {}).get(k)):
            s(h, t)
    return out


def test_silence_between_tracks():
    """3 s of silence between two tracks changes nothing while it lasts, and
    from 4 s into the second track its beats read as they do when the two
    play back to back"""
    x = np.concatenate([music(seed=0), music(bpm=128, seed=1)])
    cut = len(music()) // HOP - 1
    a, _ = heard(x)
    b, s = heard(x, gaps={cut: np.zeros(3 * SR, aubio.float_type)})
    np.testing.assert_array_equal(a[:cut + 1], b[:cut + 1])
    fa, fb = features(x), features(x, gaps={cut: np.zeros(3 * SR, aubio.float_type)})
    scale = np.std(list(fa.values()), axis=0) + 1e-3
    after = [k for k in fa if k in fb and k > cut + 4 * SR // HOP]
    assert len(after) > 20
    d = np.array([np.abs(fa[k] - fb[k]) / scale for k in after])
    assert d.mean() < 0.05 and np.percentile(d, 99) < 0.5


def test_silence_holds_the_outputs():
    """after the last beat of the music, silence leaves the outputs as the
    music left them, for as long as it lasts"""
    t, s = aubio.tempo("default", 4096, HOP, SR), aubio.sections(WIN, HOP, SR)
    x = music()
    for i in range(0, len(x) - HOP + 1, HOP):
        t(x[i:i + HOP])
        s(x[i:i + HOP], t)
    z = np.zeros(HOP, aubio.float_type)
    outs: list[Samples] = []
    beats: list[int] = []
    for _ in range(6 * SR // HOP):
        t(z)
        outs.append(np.array(s(z, t)))
        beats.append(s.get_beats())
    # the beats the music had already made are analysed in its first second
    one = SR // HOP
    assert len(set(beats[one:])) == 1
    np.testing.assert_array_equal(np.array(outs[one:])[:, [0, 1, 2, 3, 4, 5, 7]],
                                  np.repeat(outs[one][None, [0, 1, 2, 3, 4, 5, 7]], len(outs) - one, 0))
    assert not np.array(outs[one:])[:, 6].any()


def test_silence_threshold():
    s = aubio.sections(WIN, HOP, SR)
    assert s.get_silence() == pytest.approx(-70)
    s.set_silence(-40)
    assert s.get_silence() == pytest.approx(-40)
    with pytest.raises(ValueError):
        s.set_silence(1)
    # -50 dB noise is silence at -40 dB
    x = music()
    lead = (10 ** (-50 / 20) * np.random.default_rng(2).standard_normal(SR // 2)).astype(aubio.float_type)
    t1, t2 = aubio.tempo("default", 4096, HOP, SR), aubio.tempo("default", 4096, HOP, SR)
    a, b = aubio.sections(WIN, HOP, SR), aubio.sections(WIN, HOP, SR)
    a.set_silence(-40)
    b.set_silence(-40)
    for i in range(0, len(lead) - HOP + 1, HOP):
        b(lead[i:i + HOP], t2)
    for i in range(0, len(x) - HOP + 1, HOP):
        t1(x[i:i + HOP])
        np.testing.assert_array_equal(a(x[i:i + HOP], t1), b(x[i:i + HOP], t1))


@pytest.mark.parametrize("nhops", [1, 2])
@pytest.mark.parametrize("bad", [np.nan, np.inf, -np.inf, 1e30, 3e38])
def test_recovers_from_broken_hops(bad: float, nhops: int) -> None:
    """one or two hops of samples that are not finite, or so large that their
    spectrum overflows, are left out: the outputs stay valid and come back to
    those of the same music without them (the tempo object hears the music)"""
    x = music(seconds=24)
    first = 12 * SR // HOP
    t, a, b = aubio.tempo("default", 4096, HOP, SR), aubio.sections(WIN, HOP, SR), aubio.sections(WIN, HOP, SR)
    diff: list[float] = []
    for n, h in enumerate(hops(x)):
        t(h)
        clean = np.array(a(h, t))
        out = np.array(b(np.full(HOP, bad, aubio.float_type) if first <= n < first + nhops else h, t))
        assert np.isfinite(out).all() and out[:4].sum() == pytest.approx(1, abs=1e-5)
        diff.append(float(np.abs(out - clean)[:4].max()))
    assert np.isfinite(b.get_features()).all()
    assert max(diff[first + 5 * SR // HOP:]) < 0.05


def test_large_samples_are_heard() -> None:
    """integer-sized samples are music, not broken hops"""
    x = music()
    a, _ = heard(x)
    b, _ = heard((x * 32768).astype(aubio.float_type))
    assert len(np.unique(b[:, 0])) > 20
    assert np.isfinite(b).all() and a.shape == b.shape
