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

class aubio_notes_start(TestCase):

    def test_delay(self):
        # each note is right and comes within 0.12 s of its start: a median of
        # 6 hops needed 0.13 s
        samplerate, hop_size = 30000, 500
        midis = [60, 64, 67, 72, 48, 55, 79, 52]
        x, starts = harmonic_notes(midis, samplerate)
        for buf_size in (1024, 2048):
            ons, _ = run_notes(notes('default', buf_size, hop_size, samplerate), x,
                               hop_size)
            assert_equal([n for _, n in ons], midis)
            for (i, _), start in zip(ons, starts):
                assert 0 < i + hop_size - start < .12 * samplerate

    def test_same_note_again(self):
        # a rise of 12 dB starts the note again, one of 3 dB does not
        samplerate, hop_size = 44100, 512
        t = np.arange(samplerate) / samplerate
        for rise, expected in ((12, [69, 69]), (3, [69])):
            x = .1 * np.sin(2 * np.pi * 440 * t)
            x[len(x) // 2:] *= 10 ** (rise / 20)
            ons, _ = run_notes(notes('default', 1024, hop_size, samplerate),
                               x.astype(float_type), hop_size)
            assert_equal([n for _, n in ons], expected)

    def test_same_note_hit_again(self):
        # each hit starts as loud as the first and decays by 13 dB. With 4096 the
        # onset comes 100 ms after it, and only the first gave a note
        samplerate, hop_size = 30000, 500
        for midi in (45, 60, 67):
            t = np.arange(int(.3 * samplerate)) / samplerate
            hit = (self.steps([midi], [-10], .3, samplerate, 6) * np.exp(-5 * t) *
                   np.minimum(1, t / .005))
            x = np.r_[np.zeros(samplerate // 5), np.tile(hit, 4)].astype(float_type)
            for buf_size in (1024, 4096):
                ons, _ = run_notes(notes('default', buf_size, hop_size, samplerate),
                                   x, hop_size)
                assert_equal([n for _, n in ons], [midi] * 4)
                # one for each hit: they start at .2 s, .3 s apart
                assert_equal([int(((i + hop_size) / samplerate - .2) / .3)
                              for i, _ in ons], [0, 1, 2, 3])

    def test_small_rise_above_0_db(self):
        # the levels from before the first block counted as 0 dB: in a tone of 5 dB,
        # a rise of 1.6 dB in the first 70 ms was one of 6.6 dB, and the note started
        # again
        samplerate, hop_size = 44100, 256
        x = 2.5 * np.sin(2 * np.pi * 880 * np.arange(9000) / samplerate)
        x[1800:] *= 1.2
        o = notes('default', 1024, hop_size, samplerate)
        for _ in range(2):
            ons, _ = run_notes(o, x.astype(float_type), hop_size)
            assert_equal([n for _, n in ons], [81])
            o.reset()

    def steps(self, midis: list[int], levels: list[float], length: float,
              samplerate: int, partials: int = 1) -> np.ndarray:
        """ tones without a gap: each of these notes at these levels, in dB """
        n = int(length * samplerate)
        f = np.repeat(440. * 2 ** ((np.array(midis) - 69) / 12.), n)
        a = 10 ** (np.interp(np.arange(len(f)), np.arange(len(levels)) * n, levels) / 20)
        phase = 2 * np.pi * np.cumsum(f) / samplerate
        tone = sum(np.sin(k * phase) / k for k in range(1, partials + 1))
        return np.asarray(a * tone, float_type)

    def test_low_sines(self):
        # with few periods in the window a sine comes out too high: 49 Hz was
        # taken for 55 Hz in 68 ms, and 41 Hz for 44 Hz in 273 ms
        for samplerate, buf_size, hop_size in ((30000, 2048, 500), (44100, 2048, 512)):
            for midi in range(24, 41):
                x = np.r_[np.zeros(samplerate // 4, float_type),
                          self.steps([midi], [-6], .8, samplerate)]
                ons, _ = run_notes(notes('default', buf_size, hop_size, samplerate),
                                   x, hop_size)
                assert_equal([n for _, n in ons], [midi])

    def test_low_legato(self):
        # steps between notes with 4 to 7 periods in the window: with little more
        # than 4.5 the confidence in a clean tone is too low for a new note
        # without an onset
        for samplerate, buf_size, hop_size, first in ((30000, 1024, 500, 36),
                                                      (44100, 2048, 512, 30)):
            for midi in range(first, first + 9):
                for step in (-2, 2):
                    midis = [midi, midi + step]
                    x = self.steps(midis, [-10, -10], .7, samplerate, 6)
                    ons, _ = run_notes(notes('default', buf_size, hop_size, samplerate),
                                       x, hop_size)
                    assert_equal([n for _, n in ons], midis)

    def test_low_note_after_a_gap(self):
        # a window that is long enough for a low note still held the note before a
        # short silence, and that one came again
        for samplerate, buf_size, hop_size in ((30000, 1024, 500), (30000, 2048, 500),
                                               (30000, 4096, 500), (44100, 1024, 512),
                                               (44100, 2048, 512), (44100, 1024, 256)):
            o = notes('default', buf_size, hop_size, samplerate)
            found = 0
            for midis in ([45, 33], [43, 36], [38, 31], [47, 40], [57, 33], [33, 40]):
                for gap in (.02, .035, .045, .06):
                    x, starts = harmonic_notes(midis, samplerate, note_len=.35, gap=gap)
                    o.reset()
                    ons, _ = run_notes(o, x, hop_size)
                    second = [n for i, n in ons if i + hop_size > starts[1]]
                    assert second in ([], midis[1:]), (samplerate, buf_size, hop_size,
                                                       midis, gap, second)
                    found += len(second)
            # the onset detection misses some starts after so short a gap
            assert found > 10

    def test_low_octave_legato(self):
        # the note before the step came again in the longer window
        samplerate, hop_size = 44100, 512
        x = self.steps([40, 28], [-10, -10], .5, samplerate, 6)
        ons, _ = run_notes(notes('default', 2048, hop_size, samplerate), x, hop_size)
        assert_equal([n for _, n in ons], [40, 28])

    def test_low_tone_lasts(self):
        # a hop is a quarter of a period here, and the level of single hops goes up
        # and down by more than the drop that ends a note
        samplerate, hop_size = 44100, 256
        for midi in range(28, 36):
            for start in (8820, 8921):
                x = np.r_[np.zeros(start, float_type),
                          self.steps([midi], [-10], .6, samplerate, 6)]
                ons, offs = run_notes(notes('default', 1024, hop_size, samplerate), x,
                                      hop_size)
                assert_equal([n for _, n in ons], [midi])
                assert_equal(offs, [])

    def test_low_tone_does_not_start_again(self):
        # with a hop shorter than a period, the level of single hops rises with the
        # wave itself, and the notes of 24 to 26 started about 10 times in a second.
        # Now and then the start of a tone still counts twice
        samplerate, hop_size = 44100, 256
        for midi in range(24, 32):
            x = np.r_[np.zeros(samplerate // 5, float_type),
                      self.steps([midi], [-10], 1., samplerate, 6)]
            ons, _ = run_notes(notes('default', 1024, hop_size, samplerate), x,
                               hop_size)
            assert [n for _, n in ons] in ([midi], [midi, midi])

    def test_above_the_highest_note(self):
        # 16 and 13 kHz are both above note 127: the step between them ended it and
        # started it again
        samplerate, hop_size = 96000, 512
        f = np.repeat([16000., 13000.], samplerate // 2)
        x = .3 * np.sin(2 * np.pi * np.cumsum(f) / samplerate)
        ons, offs = run_notes(notes('default', 4096, hop_size, samplerate),
                              x.astype(float_type), hop_size)
        assert_equal([n for _, n in ons], [127])
        assert_equal(offs, [])

    def test_release_after_an_attack(self):
        # the level falls by 20 dB within 50 ms, before the note comes: later a drop
        # of 25 dB ends it
        samplerate, hop_size = 44100, 512
        t = np.arange(4 * samplerate) / samplerate
        level = np.interp(t, [.03, .05, 2, 2.1], [0, -20, -20, -45])
        x = self.steps([69] * 4, [-10] * 4, 1., samplerate, 6) * 10 ** (level / 20)
        x = np.r_[np.zeros(samplerate // 5), x]
        ons, offs = run_notes(notes('default', 1024, hop_size, samplerate),
                              x.astype(float_type), hop_size)
        assert_equal([n for _, n in ons], [69])
        assert_equal([n for _, n in offs], [69])
        assert 2.2 < offs[0][0] / samplerate < 2.3

    def test_minioi_without_an_onset(self):
        # the minimum time between two starts holds for a change of pitch too
        samplerate, hop_size = 30000, 500
        midis = [60, 64, 67, 72, 76, 79, 72, 67, 64, 60]
        x = self.steps(midis, [-10] * 10, .2, samplerate)
        for minioi, most in ((30., 10), (500., 4)):
            o = notes('default', 1024, hop_size, samplerate)
            o.set_minioi_ms(minioi)
            ons, _ = run_notes(o, x, hop_size)
            starts = np.array([i for i, _ in ons]) / samplerate
            assert len(ons) > most // 2 and len(ons) <= most
            assert min(np.diff(starts)) > minioi / 1000 - .001

    def test_release_without_an_onset(self):
        # the drop that ends a note counts from its own start: here the second
        # starts 8 dB below the first, after a slide, and falls by 5 dB more
        samplerate, hop_size = 30000, 500
        t = np.arange(2 * samplerate) / samplerate
        freq = 440 * 2 ** ((np.interp(t, [1, 1.1], [60, 62]) - 69) / 12)
        level = 10 ** (np.interp(t, [0, 1, 2], [-10, -18, -23]) / 20)
        x = level * np.sin(2 * np.pi * np.cumsum(freq) / samplerate)
        x = x.astype(float_type)
        ons, offs = run_notes(notes('default', 1024, hop_size, samplerate), x,
                              hop_size)
        assert_equal([n for _, n in ons], [60, 62])
        assert_equal([n for _, n in offs], [60])

class aubio_notes_chords(TestCase):
    """ of several notes at once, the pitch detection is seldom sure """

    settings = [(30000, 1024, 500), (30000, 2048, 500), (44100, 1024, 512),
                (44100, 2048, 512)]
    # drawn at random: a plain triad has a common root, which is a clear pitch
    chords = [
        [52, 58, 61, 66], [45, 49, 63, 66], [60, 62, 63, 69],
        [45, 56, 62, 65], [49, 63, 64, 67], [47, 53, 58, 72],
        [45, 48, 63, 71], [55, 57, 60, 64], [54, 62, 63, 70],
        [48, 54, 61, 67], [53, 54, 56, 58], [54, 58, 63, 68],
        [54, 58, 60, 62], [51, 64, 67, 71], [54, 55, 66, 67],
        [46, 47, 63, 66], [56, 66, 67, 69], [46, 55, 59, 72],
        [53, 60, 69, 70], [46, 49, 64, 70], [57, 61, 65, 70],
        [46, 50, 58, 68], [53, 61, 70, 71], [55, 56, 58, 63],
    ]
    length = .4

    def signal(self, samplerate: int) -> np.ndarray:
        """ the chords, one after the other, after 0.2 s of silence """
        t = np.arange(int(self.length * samplerate)) / samplerate
        env = .1 * np.minimum(1., t / .005) * np.exp(-4. * t)
        parts = [np.zeros(int(.2 * samplerate))]
        for chord in self.chords:
            parts.append(env * sum(
                np.sin(2 * np.pi * h * 440 * 2 ** ((m - 69) / 12) * t) / h
                for m in chord for h in range(1, 7)))
        return np.concatenate(parts).astype(float_type)

    def test_most_chords_give_a_note(self) -> None:
        for samplerate, buf_size, hop_size in self.settings:
            ons, _ = run_notes(notes('default', buf_size, hop_size, samplerate),
                               self.signal(samplerate), hop_size)
            found = {int((i / samplerate - .2) / self.length) for i, _ in ons}
            late = [n for n in range(8, len(self.chords)) if n in found]
            assert len(late) >= 12, (samplerate, buf_size, late)

    def test_reset(self) -> None:
        """ after a reset, the chords before it don't count """
        for samplerate, buf_size, hop_size in self.settings:
            signal = self.signal(samplerate)
            o = notes('default', buf_size, hop_size, samplerate)
            first = run_notes(o, signal, hop_size)
            again = run_notes(o, signal, hop_size)
            assert again != first, (samplerate, buf_size)
            o.reset()
            assert_equal(run_notes(o, signal, hop_size), first)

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
        assert_equal (results[0][1], [69, 123, 0])

if __name__ == '__main__':
    from unittest import main
    main()
