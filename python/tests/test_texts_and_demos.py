"""Note names, docstrings, the names in error texts, and the demos."""

import doctest
import runpy
import sys
import types
from pathlib import Path

import numpy as np
import pytest

import aubio

DEMOS = Path(__file__).parent.parent / "demos"


@pytest.mark.parametrize("note", ["Cb-1", "C\U0001d12b-1", "G#9"])
def test_note2midi_outside_the_range(note: str):
    with pytest.raises(ValueError, match="C-1 to G9"):
        aubio.note2midi(note)


def test_note2midi_ends_of_the_range():
    assert aubio.note2midi("C-1") == 0
    assert aubio.note2midi("G9") == 127


def test_every_midi_note_survives_its_name():
    for midi in range(128):
        assert aubio.note2midi(aubio.midi2note(midi)) == midi


def test_note2freq_below_the_range():
    with pytest.raises(ValueError, match="C-1 to G9"):
        aubio.note2freq("Cb-1")


def test_note2freq_ends_of_the_range():
    assert aubio.note2freq("C-1") == pytest.approx(8.175799, rel=1e-6)
    assert aubio.note2freq("G9") == pytest.approx(12543.854, rel=1e-6)


# what those of dct, fvec and note2freq print depends on the FFT, the machine and the
# precision, and window has a test of its own
EXAMPLES = {
    f"{name}.{method}" if method else name: text
    for name, public in vars(aubio).items()
    if callable(public) and name not in ("dct", "fvec", "note2freq", "window")
    for method, member in {
        "": public,
        **(vars(public) if isinstance(public, type) else {}),
    }.items()
    if callable(member) and ">>>" in (text := member.__doc__ or "")
}


@pytest.mark.parametrize("name", EXAMPLES)
def test_docstring_examples(name: str):
    text = EXAMPLES[name]
    if aubio.float_type == "float64":  # numpy's own, which it leaves out
        text = text.replace(", dtype=float32", "").replace("float32", "float64")
    test = doctest.DocTestParser().get_doctest(
        text, {"aubio": aubio, "np": np}, name, None, 0
    )
    assert doctest.DocTestRunner().run(test).failed == 0


def test_window_formulas_of_the_docstring() -> None:
    examples = doctest.DocTestParser().get_examples(aubio.window.__doc__ or "")
    first = next(i for i, x in enumerate(examples) if x.source.startswith("n = 1024"))
    names: dict[str, np.ndarray] = {}
    for example in examples[first:]:
        exec(example.source, {"aubio": aubio, "np": np}, names)
    kinds = names.keys() - {"n", "x"}
    assert len(kinds) == 11
    for kind in kinds:
        np.testing.assert_allclose(
            aubio.window(kind, 1024), names[kind], atol=1e-6, err_msg=kind
        )


def test_notes_first_note_ends_nothing():
    """No note is on before the first one, so no note ends with it."""
    o = aubio.notes()
    time = np.arange(40 * o.hop_size) / o.samplerate
    silence = np.zeros_like(time)
    signal = np.concatenate(
        [
            0.5 * np.sin(2 * np.pi * 440 * time),
            silence,
            0.5 * np.sin(2 * np.pi * 660 * time),
            silence,
        ]
    ).astype(aubio.float_type)
    results = [o(hop).copy() for hop in signal.reshape(-1, o.hop_size)]
    found = [r for r in results if r.any()]
    assert len(found) > 2
    assert found[0][0] == 69 and found[0][2] == 0
    ended = [r[2] for r in found if r[2]]
    assert ended == [r[0] for r in found if r[0]]


def test_tss_returns_a_transient_and_a_steady_part():
    pv = aubio.pvoc(1024, 512)
    tss = aubio.tss(1024, 512)
    noise = np.random.default_rng(0).uniform(-0.1, 0.1, (20, 512))
    first = None
    in_both = in_neither = 0
    for hop in noise.astype(aubio.float_type):
        spectrum = pv(hop)
        parts = tss(spectrum)
        if first is None:
            # nothing is steady yet on the first frame
            first = parts
            assert parts[0].norm.any() and not parts[1].norm.any()
        assert parts[0] is first[0] and parts[1] is first[1]
        transient, steady = (part.norm > 0 for part in parts)
        in_both += np.count_nonzero(transient & steady)
        in_neither += np.count_nonzero((spectrum.norm > 0) & ~transient & ~steady)
        for part in parts:
            assert part.length == spectrum.length
            assert np.all((part.norm == 0) | (part.norm == spectrum.norm))
            assert np.all((part.phas == 0) | (part.phas == spectrum.phas))
    assert in_both and in_neither


@pytest.mark.parametrize("name, default", [("threshold", 0.25), ("alpha", 3), ("beta", 4)])
def test_tss_settings_can_be_read(name: str, default: float) -> None:
    tss = aubio.tss()
    get, set_to = getattr(tss, f"get_{name}"), getattr(tss, f"set_{name}")
    assert get() == default
    set_to(0.5)
    assert get() == 0.5
    with pytest.raises(ValueError, match=f"tss: {name} should be finite, got nan"):
        set_to(float("nan"))
    assert get() == 0.5


@pytest.mark.parametrize(
    "method",
    [
        "centroid",
        "spread",
        "skewness",
        "kurtosis",
        "slope",
        "decrease",
        "rolloff",
        "flatness",
    ],
)
def test_onset_refuses_the_spectral_shape_functions(method: str):
    reason = f"'{method}' is not an onset method"
    with pytest.raises(RuntimeError, match=reason):
        aubio.onset(method)


@pytest.mark.parametrize("midi", [-1, 128])
def test_midi2note_says_what_it_expected(midi: int):
    with pytest.raises(ValueError, match="expected"):
        aubio.midi2note(midi)


def test_ishift_error_names_ishift():
    with pytest.raises(TypeError, match="ishift"):
        aubio.ishift()  # pyrefly: ignore[bad-argument-count]


def test_shift_error_names_shift():
    with pytest.raises(TypeError, match=r"\bshift\b"):
        aubio.shift()  # pyrefly: ignore[bad-argument-count]


@pytest.mark.skipif(not DEMOS.is_dir(), reason="no demos beside the tests")
@pytest.mark.skipif(
    aubio.float_type != "float32", reason="the demo asks ALSA for 32-bit floats"
)
def test_demo_alsa(monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]):
    """Run the ALSA demo on a sine, with a stand-in for alsaaudio."""

    class PCM:
        def __init__(self, **kwargs: object) -> None:
            self.size = 0
            self.rate = 0
            self.position = 0
            self.hops = 8

        def setperiodsize(self, size: int) -> None:
            self.size = size

        def setrate(self, rate: int) -> None:
            self.rate = rate

        def setformat(self, sample_format: int) -> None:
            pass

        def setchannels(self, channels: int) -> None:
            pass

        def read(self) -> tuple[int, bytes]:
            if not self.hops:
                raise KeyboardInterrupt
            self.hops -= 1
            times = np.arange(self.position, self.position + self.size) / self.rate
            self.position += self.size
            sine = 0.5 * np.sin(2 * np.pi * 440 * times)
            return self.size, sine.astype(np.float32).tobytes()

    alsaaudio = types.ModuleType("alsaaudio")
    monkeypatch.setattr(alsaaudio, "PCM", PCM, raising=False)
    monkeypatch.setattr(alsaaudio, "PCM_CAPTURE", 1, raising=False)
    monkeypatch.setattr(alsaaudio, "PCM_FORMAT_FLOAT_LE", 14, raising=False)
    monkeypatch.setitem(sys.modules, "alsaaudio", alsaaudio)

    runpy.run_path(str(DEMOS / "demo_alsa.py"))

    # each line of results is the pitch and the energy of one hop
    lines = capsys.readouterr().out.splitlines()[1:-1]
    assert len(lines) == 8
    assert float(lines[-1].split()[0]) == pytest.approx(440, abs=2)
