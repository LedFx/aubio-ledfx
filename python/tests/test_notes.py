#! /usr/bin/env python

from numpy.testing import TestCase, assert_equal, assert_almost_equal
from aubio import notes, float_type
import numpy as np
from utils import read_wav, hops, sound_path

AUBIO_DEFAULT_NOTES_SILENCE = -70.
AUBIO_DEFAULT_NOTES_RELEASE_DROP = 10.
AUBIO_DEFAULT_NOTES_MINIOI_MS = 30.

class aubio_notes_default(TestCase):

    def test_members(self):
        o = notes()
        assert_equal ([o.buf_size, o.hop_size, o.method, o.samplerate],
            [1024,512,'default',44100])


class aubio_notes_midi_range(TestCase):
    """ note-on events stay valid MIDI (aubio#357) """

    def note_ons(self, freq, amp, silence):
        samplerate, hop_size = 44100, 256
        o = notes("default", 512, hop_size, samplerate)
        o.set_silence(silence)
        t = np.arange(2 * samplerate) / samplerate
        signal = np.zeros_like(t)
        for start in (0.2, 0.9, 1.5):  # three bursts, three onsets
            burst = (t >= start) & (t < start + 0.4)
            signal[burst] = amp * np.sin(2 * np.pi * freq * t[burst])
        signal = signal.astype(float_type)
        found = []
        for i in range(0, len(signal) - hop_size, hop_size):
            out = o(signal[i:i + hop_size])
            if out[0] != 0:
                found.append((out[0], out[1]))
        return found

    def assert_valid(self, found):
        assert len(found) > 0
        for pitch, velocity in found:
            assert 0 <= pitch <= 127
            assert 1 <= velocity <= 127

    def test_quiet_notes_below_silence_floor(self):
        # 127 + level was negative: -16 here
        self.assert_valid(self.note_ons(440., 1e-7, -200.))

    def test_high_notes(self):
        self.assert_valid(self.note_ons(13000., .5, -70.))

def harmonic_notes(midis, samplerate, attack=.005, note_len=.6, gap=.1):
    """ a harmonic tone (6 harmonics) for each MIDI note, after 0.2s of
    silence; returns the signal and the start of each note in samples """
    parts, starts, pos = [np.zeros(int(.2 * samplerate))], [], int(.2 * samplerate)
    for m in midis:
        f = 440. * 2 ** ((m - 69) / 12.)
        t = np.arange(int(note_len * samplerate)) / samplerate
        env = np.minimum(1., t / attack) * np.exp(-2. * t)
        x = sum(np.sin(2 * np.pi * k * f * t) / k for k in range(1, 7))
        starts.append(pos)
        parts += [.3 * env * x, np.zeros(int(gap * samplerate))]
        pos += len(parts[-2]) + len(parts[-1])
    return np.concatenate(parts).astype(float_type), starts

def run_notes(o, signal, hop_size):
    """ the note-ons and note-offs of o on signal, as (sample, note) lists """
    ons, offs = [], []
    for i in range(0, len(signal) - hop_size + 1, hop_size):
        out = o(signal[i:i + hop_size])
        if out[2] > 0: offs.append((i, out[2]))
        if out[0] > 0: ons.append((i, out[0]))
    return ons, offs

class aubio_notes_low_notes(TestCase):
    """ notes at or below MIDI 45 were dropped, but their note-off was sent """

    def test_midi_30_to_60(self):
        samplerate, hop_size = 44100, 512
        midis = list(range(30, 61))
        signal, starts = harmonic_notes(midis, samplerate)
        o = notes("default", 1024, hop_size, samplerate)
        ons, offs = run_notes(o, signal, hop_size)
        for m, s in zip(midis, starts):
            found = [n for i, n in ons if s <= i < s + .6 * samplerate]
            assert_equal(found, [m])
        # every note-off names the note that is sounding
        sounding = None
        for i, kind, n in sorted([(i, 0, n) for i, n in offs] +
                                 [(i, 1, n) for i, n in ons]):
            if kind == 0:
                assert_equal(n, sounding)
                sounding = None
            else:
                sounding = n

class aubio_notes_onset_method(TestCase):
    """ the method argument selects the onset detection function """

    def test_methods(self):
        for method in ['hfc', 'energy', 'specflux', 'complex', 'phase',
                       'wphase', 'specdiff', 'kl', 'mkl']:
            o = notes(method, 1024, 512, 44100)
            assert_equal(o.method, method)
        with self.assertRaises(RuntimeError):
            notes('unknown', 1024, 512, 44100)

    def test_default_is_hfc(self):
        signal, _ = harmonic_notes([48, 55, 60, 64], 44100)
        a = run_notes(notes('default', 1024, 512, 44100), signal, 512)
        b = run_notes(notes('hfc', 1024, 512, 44100), signal, 512)
        assert_equal(a, b)

    def test_energy_soft_attacks(self):
        """ with an 80 ms attack, hfc (the default) finds most notes twice,
        and energy once """
        samplerate, hop_size = 44100, 256
        midis = [60, 64, 67, 72, 67, 64] * 4
        signal, starts = harmonic_notes(midis, samplerate, attack=.08, gap=0.)
        ons, _ = run_notes(notes('energy', 1024, hop_size, samplerate),
                signal, hop_size)
        assert_equal(len(ons), len(midis))
        for m, s in zip(midis, starts):
            found = [n for i, n in ons if s <= i < s + .6 * samplerate]
            assert_equal(found, [m])

class aubio_notes_params(TestCase):

    samplerate = 44100

    def setUp(self):
        self.o = notes(samplerate = self.samplerate)

    def test_get_minioi_ms(self):
        assert_equal (self.o.get_minioi_ms(), AUBIO_DEFAULT_NOTES_MINIOI_MS)

    def test_set_minioi_ms(self):
        val = 40.
        self.o.set_minioi_ms(val)
        assert_almost_equal (self.o.get_minioi_ms(), val)

    def test_get_silence(self):
        assert_equal (self.o.get_silence(), AUBIO_DEFAULT_NOTES_SILENCE)

    def test_set_silence(self):
        val = -50
        self.o.set_silence(val)
        assert_equal (self.o.get_silence(), val)

    def test_get_release_drop(self):
        assert_equal (self.o.get_release_drop(), AUBIO_DEFAULT_NOTES_RELEASE_DROP)

    def test_set_release_drop(self):
        val = 50
        self.o.set_release_drop(val)
        assert_equal (self.o.get_release_drop(), val)

    def test_set_release_drop_wrong(self):
        val = -10
        with self.assertRaises(ValueError):
            self.o.set_release_drop(val)

    def test_set_release_drop_nan(self):
        with self.assertRaises(ValueError):
            self.o.set_release_drop(float('nan'))
        assert_equal (self.o.get_release_drop(), AUBIO_DEFAULT_NOTES_RELEASE_DROP)

    def test_set_silence_wrong(self):
        with self.assertRaises(ValueError):
            self.o.set_silence(70)
        assert_equal (self.o.get_silence(), AUBIO_DEFAULT_NOTES_SILENCE)

class aubio_notes_sinewave(TestCase):

    def analyze_file(self, filepath):
        win_s = 512 # fft size
        hop_s = 256 # hop size

        signal, samplerate = read_wav(filepath)

        tolerance = 0.8

        notes_o = notes("default", win_s, hop_s, samplerate)
        total_frames = 0

        results = []
        for samples, read in hops(signal, hop_s):
            new_note = notes_o(samples)
            if (new_note[0] != 0):
                note_str = ' '.join(["%.2f" % i for i in new_note])
                results.append( [total_frames, np.copy(new_note)] )
            total_frames += read
        return results

    def test_sinewave(self):
        results = self.analyze_file(sound_path('44100Hz_44100f_sine441.wav'))
        assert_equal (len(results), 1)
        assert_equal (len(results[0]), 2)
        assert_equal (results[0][0], 1280)
        assert_equal (results[0][1], [69, 123, -1])

if __name__ == '__main__':
    from unittest import main
    main()
