"""Type stubs for aubio.midiconv: note names, MIDI numbers and frequencies."""

import numpy as np

from ._aubio import freqtomidi as freqtomidi, miditofreq as miditofreq

__all__ = ["note2midi", "midi2note", "freq2note", "note2freq"]

str_instances: type[str]
int_instances: type[int]

def note2midi(note: str) -> int: ...
def midi2note(midi: int | np.integer) -> str: ...
def freq2note(freq: float) -> str: ...
def note2freq(note: str) -> float: ...
