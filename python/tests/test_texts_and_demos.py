"""Note names, the names in error texts, and the demos."""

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
