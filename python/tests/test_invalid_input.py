"""Invalid input (NaN, infinities, huge values, random bits read as floats) must not stay in an object: once the
input is music again, tempo, onset and drums find what they find without it."""
from collections.abc import Callable

import numpy as np
import numpy.typing as npt
import pytest

import aubio

SR, HOP, SECONDS, BPM = 30000, 500, 24, 125.
BAD_HOP = 10 * SR // HOP
Samples = npt.NDArray[np.floating]
Detector = Callable[[Samples], float]

TEMPO_METHODS = ["default", "energy", "hfc", "complex", "phase", "wphase", "specdiff", "kl", "mkl", "specflux",
                 "superflux", "beatnn"]
ONSET_METHODS = [m for m in TEMPO_METHODS if m != "beatnn"]
BAD = {"nan": np.nan, "inf": np.inf, "-inf": -np.inf, "1e30": 1e30, "3e38": 3e38, "bits": None}


def groove() -> Samples:
    """a kick on every beat, a noise hat on every off-beat, quiet noise"""
    rng = np.random.RandomState(3)
    x = 0.003 * rng.randn(SECONDS * SR)
    t = np.arange(int(.12 * SR)) / SR
    kick = 0.7 * np.exp(-t * 30) * np.sin(2 * np.pi * (50 + 60 * np.exp(-t * 40)) * t)
    hat = 0.2 * np.exp(-t[:1200] * 120) * rng.randn(1200)
    for b in np.arange(0, SECONDS - .5, 60 / BPM):
        i, j = int(b * SR), int((b + 30 / BPM) * SR)
        x[i:i + len(kick)] += kick
        x[j:j + len(hat)] += hat
    return x.astype(aubio.float_type)


def bad_blocks(kind: str) -> Samples:
    value = BAD[kind]
    if value is not None:
        return np.full(2 * HOP, value, dtype=aubio.float_type)
    bits = np.random.RandomState(5).randint(0, 2**32, 2 * HOP, dtype=np.uint64).astype(np.uint32)
    with np.errstate(invalid="ignore"):  # signalling NaNs
        return bits.view(np.float32).astype(aubio.float_type)


def events(detect: Detector, x: Samples) -> npt.NDArray[np.intp]:
    """the hops where detect gives something, from 3 s after the bad blocks"""
    out = np.array([detect(x[i:i + HOP]) for i in range(0, len(x), HOP)])
    hops = np.flatnonzero(out > 0)
    return hops[hops >= BAD_HOP + 3 * SR // HOP]


def check(make: Callable[[], Detector], kind: str, minimum: int) -> None:
    x = groove()
    clean = events(make(), x)
    assert len(clean) >= minimum
    x[BAD_HOP * HOP:(BAD_HOP + 2) * HOP] = bad_blocks(kind)
    got = events(make(), x)
    # each event without the bad blocks has one with them, and the reverse
    for a, b in ((clean, got), (got, clean)):
        assert len(b) > 0
        near = np.abs(a[:, None] - b[None, :]).min(1) <= 2
        assert near.mean() >= 0.9, (len(clean), len(got))


@pytest.mark.parametrize("kind", BAD)
@pytest.mark.parametrize("method", TEMPO_METHODS)
def test_tempo(method: str, kind: str) -> None:
    def make() -> Detector:
        o = aubio.tempo(method, 4096, HOP, SR)
        return lambda x: float(o(x)[0])
    check(make, kind, 15)


@pytest.mark.parametrize("kind", BAD)
@pytest.mark.parametrize("method", ONSET_METHODS)
def test_onset(method: str, kind: str) -> None:
    def make() -> Detector:
        o = aubio.onset(method, 1024, HOP, SR)
        return lambda x: float(o(x)[0])
    check(make, kind, 5)


@pytest.mark.parametrize("kind", BAD)
@pytest.mark.parametrize("output", range(3))
def test_drums(output: int, kind: str) -> None:
    def make() -> Detector:
        pv, d = aubio.pvoc(1024, HOP), aubio.drums(1024, HOP, SR)
        return lambda x: float(d.do_kick(pv(x), x)[output])
    check(make, kind, 10)


@pytest.mark.parametrize("kind", BAD)
def test_kick_probability(kind: str) -> None:
    def make() -> Detector:
        pv, d = aubio.pvoc(1024, HOP), aubio.drums(1024, HOP, SR)
        return lambda x: float(d.do_kick(pv(x), x)[aubio.drums.FILTERED_KICK])
    check(make, kind, 10)
