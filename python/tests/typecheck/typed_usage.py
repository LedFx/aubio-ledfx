"""Typed use of aubio's named accessors, checked by pyrefly (strict).

The lint job checks it against the stubs in python/lib/aubio; CI's Typing job
checks it against the built package, where mypy's stubtest also checks the
stubs against the extension. test_typing.py runs it, so it stays working
code. Every getter that names a value of a call's output appears here.
"""

from typing import assert_type

import numpy as np
from numpy.typing import NDArray

import aubio

SR, HOP, WIN = 30000, 500, 1024


class Hop:
    """What one hop's analysis found, read with getters, not indices."""

    def __init__(self) -> None:
        self.beat = False
        self.onset = False
        self.pitch = 0.0
        self.note_on = 0.0
        self.velocity = 0.0
        self.note_off = 0.0
        self.descriptor = 0.0
        self.kick = 0.0
        self.snare = 0.0
        self.hat = 0.0
        self.fluxes = (0.0, 0.0, 0.0)
        self.kick_probability = 0.0
        self.filtered_kick = 0.0
        self.probabilities = (0.0, 0.0, 0.0, 0.0)
        self.intensity = 0.0
        self.breakdown = 0
        self.drop_start = False
        self.section = 0
        self.pitch_classes: list[float] = []
        self.notes_held: list[tuple[float, float, int]] = []
        self.frontend = ""


class Analysis:
    """aubio's live analysers, run one hop at a time as LedFx runs them."""

    def __init__(self) -> None:
        self.pvoc = aubio.pvoc(WIN, HOP)
        self.tempo = aubio.tempo("default", 4096, HOP, SR)
        self.onset = aubio.onset("hfc", WIN, HOP, SR)
        self.pitch = aubio.pitch("yinfft", 2048, HOP, SR)
        self.pitch.set_unit("midi")
        self.notes = aubio.notes("default", 2048, HOP, SR)
        self.specdesc = aubio.specdesc("hfc", WIN)
        self.drums = aubio.drums(WIN, HOP, SR)
        self.sections = aubio.sections(WIN, HOP, SR)
        self.pvoc_notes = aubio.pvoc(4096, HOP)
        self.notefinder = aubio.notefinder(4096, SR)

    def __call__(self, samples: NDArray[np.float32]) -> Hop:
        hop = Hop()
        spectrum = self.pvoc(samples)
        assert_type(spectrum, aubio.cvec)
        assert_type(spectrum.norm, NDArray[np.float32])

        # single values: call, then read the scalar
        self.tempo(samples)
        hop.beat = self.tempo.is_beat()
        self.onset(samples)
        hop.onset = self.onset.is_onset()
        self.pitch(samples)
        hop.pitch = self.pitch.get_pitch()
        self.specdesc(spectrum)
        hop.descriptor = self.specdesc.get_descriptor()

        # several values: each has a getter
        self.notes(samples)
        hop.note_on = self.notes.get_note_on()
        hop.velocity = self.notes.get_velocity()
        hop.note_off = self.notes.get_note_off()

        out = self.drums.do_kick(spectrum, samples)
        assert_type(out, NDArray[np.float32])
        hop.kick = self.drums.get_kick()
        hop.snare = self.drums.get_snare()
        hop.hat = self.drums.get_hat()
        hop.fluxes = (
            self.drums.get_kick_flux(),
            self.drums.get_snare_flux(),
            self.drums.get_hat_flux(),
        )
        hop.kick_probability = self.drums.get_kick_probability()
        hop.filtered_kick = self.drums.get_filtered_kick()
        # the index constants, for code that keeps the arrays
        assert_type(aubio.drums.FILTERED_KICK, int)
        assert float(out[aubio.drums.FILTERED_KICK]) == hop.filtered_kick

        self.sections(samples, self.tempo)
        hop.probabilities = (
            self.sections.get_probability(aubio.sections.OTHER),
            self.sections.get_probability(aubio.sections.BUILDUP),
            self.sections.get_probability(aubio.sections.DROP),
            self.sections.get_probability(aubio.sections.BREAKDOWN),
        )
        hop.intensity = self.sections.get_intensity()
        hop.breakdown = self.sections.get_breakdown()
        hop.drop_start = self.sections.get_drop_start()
        hop.section = self.sections.get_section()

        strengths = self.notefinder(self.pvoc_notes(samples))
        assert_type(strengths, NDArray[np.float32])
        hop.pitch_classes = [float(v) for v in strengths]
        positions = self.notefinder.get_positions()
        amplitudes = self.notefinder.get_amplitudes()
        ids = self.notefinder.get_ids()
        hop.notes_held = [
            (float(p), float(a), int(i))
            for p, a, i in zip(positions, amplitudes, ids)
            if i > 0
        ]
        assert_type(self.notefinder.get_count(), int)
        assert len(hop.notes_held) == self.notefinder.get_count()
        hop.frontend = self.notefinder.get_frontend()
        return hop


def analyse(signal: NDArray[np.float32]) -> list[Hop]:
    """Each whole hop of signal, analysed."""
    analysis = Analysis()
    return [
        analysis(signal[i : i + HOP]) for i in range(0, len(signal) - HOP + 1, HOP)
    ]
