#! /usr/bin/env python

from numpy.testing import TestCase, assert_equal
import numpy as np
from numpy import sin, arange, mean, median, isnan, pi, log2, random, floating
from numpy.typing import NDArray
from aubio import fvec, pitch, freqtomidi, float_type

class aubio_pitch_Good_Values(TestCase):

    def test_new_default(self):
        " creating a pitch object without parameters "
        p = pitch()
        assert_equal ( [p.method, p.buf_size, p.hop_size, p.samplerate],
            ['default', 1024, 512, 44100])

    def test_get_unit(self):
        " the unit is read back, by its short name "
        p = pitch()
        assert_equal (p.get_unit(), 'Hz')
        for unit, name in [('midi', 'midi'), ('hertz', 'Hz'), ('cent', 'cent'),
                ('default', 'Hz'), ('bin', 'bin')]:
            p.set_unit(unit)
            assert_equal (p.get_unit(), name)
        with self.assertRaises(ValueError):
            p.set_unit('nope')
        assert_equal (p.get_unit(), 'bin')

    def test_run_on_silence(self):
        " creating a pitch object with parameters "
        p = pitch('default', 2048, 512, 32000)
        assert_equal ( [p.method, p.buf_size, p.hop_size, p.samplerate],
            ['default', 2048, 512, 32000])

    def test_run_on_zeros(self):
        " running on silence gives 0 "
        p = pitch('default', 2048, 512, 32000)
        f = fvec (512)
        for _ in range(10): assert_equal (p(f), 0.)

    def test_run_on_ones(self):
        " running on ones gives 0 "
        p = pitch('default', 2048, 512, 32000)
        f = fvec (512)
        f[:] = 1
        for _ in range(10): assert_equal (p(f), 0.)

class aubio_pitch_Sinusoid(TestCase):

    def run_pitch_on_sinusoid(self, method, buf_size, hop_size, samplerate, freq):
        # create pitch object
        p = pitch(method, buf_size, hop_size, samplerate)
        # duration in seconds
        seconds = .3
        # duration in samples
        duration =  seconds * samplerate
        # increase to the next multiple of hop_size
        duration = duration - duration % hop_size + hop_size;
        # build sinusoid
        sinvec = self.build_sinusoid(duration, freq, samplerate)

        self.run_pitch(p, sinvec, freq)

    def build_sinusoid(self, length, freq, samplerate):
        return sin( 2. * pi * arange(length).astype(float_type) * freq / samplerate)

    def run_pitch(self, p, input_vec, freq):
        pitches, errors = [], []
        input_blocks = input_vec.reshape((-1, p.hop_size))
        for new_block in input_blocks:
            pitch = p(new_block)[0]
            pitches.append(pitch)
            errors.append(1. - freqtomidi(pitch) / freqtomidi(freq))
        assert_equal ( len(input_blocks), len(pitches) )
        assert_equal ( isnan(pitches), False )
        # cut the first candidates
        #cut = ( p.buf_size - p.hop_size ) / p.hop_size
        pitches = pitches[2:]
        errors = errors[2:]
        # check that the mean of all relative errors is less than 10%
        #assert abs (mean(errors) ) < 0.1, pitches
        assert abs (median(errors) ) < 0.06, "median of relative errors is bigger than 0.06 (%f)\n found %s\n errors %s" % (mean(errors), pitches, errors)
        #print 'len(pitches), cut:', len(pitches), cut
        #print 'median errors: ', median(errors), 'median pitches: ', median(pitches)

pitch_algorithms = [ "default", "yinfft", "yin", "yinfast", "schmitt", "mcomb", "fcomb",
        "specacf", "pyinfft" ]

#freqs = [ 27.5, 55., 110., 220., 440., 880., 1760., 3520. ]
freqs = [             110., 220., 440., 880., 1760., 3520. ]
signal_modes = []
for freq in freqs:
    signal_modes += [
        ( 4096,  2048, 44100, freq ),
        ( 2048,  512, 44100, freq ),
        ( 2048, 1024, 44100, freq ),
        ( 2048, 1024, 32000, freq ),
        # LedFx's settings: a hop that isn't a power of two, and a samplerate
        # mcomb's C-weighting had no coefficients for (it crashed)
        ( 4096,  500, 30000, freq ),
        ]

freqs = [ ] #55., 110., 220., 440., 880., 1760., 3520. ]
for freq in freqs:
    signal_modes += [
        ( 2048, 1024, 22050, freq ),
        ( 1024,  256, 16000, freq ),
        ( 1024,  256, 8000,  freq ),
        ( 1024, 512+256, 8000, freq ),
        ]

"""
signal_modes = [
        ( 4096,  512, 44100, 2.*882. ),
        ( 4096,  512, 44100, 882. ),
        ( 4096,  512, 44100, 440. ),
        ( 2048,  512, 44100, 440. ),
        ( 2048, 1024, 44100, 440. ),
        ( 2048, 1024, 44100, 440. ),
        ( 2048, 1024, 32000, 440. ),
        ( 2048, 1024, 22050, 440. ),
        ( 1024,  256, 16000, 440. ),
        ( 1024,  256, 8000,  440. ),
        ( 1024, 512+256, 8000, 440. ),
        ]
"""

def create_test (algo, mode):
    def do_test_pitch(self):
        self.run_pitch_on_sinusoid(algo, mode[0], mode[1], mode[2], mode[3])
    return do_test_pitch

for algo in pitch_algorithms:
    for mode in signal_modes:
        _test_method = create_test (algo, mode)
        _test_method.__name__ = 'test_pitch_%s_%d_%d_%dHz_sin_%.0f' % ( algo,
                mode[0], mode[1], mode[2], mode[3] )
        setattr (aubio_pitch_Sinusoid, _test_method.__name__, _test_method)

class aubio_pitch_high_samplerate(TestCase):

    def test_yinfft_96000(self):
        """ yinfft above 50.2kHz, past its weighting table (aubio#435) """
        samplerate, buf_size, hop_size = 96000, 4096, 512
        p = pitch('yinfft', buf_size, hop_size, samplerate)
        freq = 440.
        t = arange(hop_size * 40, dtype=float_type) / samplerate
        signal = (.5 * sin(2. * pi * freq * t)).astype(float_type)
        found = [p(signal[i:i + hop_size])[0]
                 for i in range(0, len(signal), hop_size)]
        assert abs(median(found[10:]) - freq) < 5.

class aubio_pitch_confidence(TestCase):

    def sine_confidence(self, method, buf_size, hop_size, samplerate, freq):
        p = pitch(method, buf_size, hop_size, samplerate)
        t = arange(hop_size * 40, dtype=float_type) / samplerate
        signal = (.5 * sin(2. * pi * freq * t)).astype(float_type)
        found, confidence = [], []
        for i in range(0, len(signal), hop_size):
            found.append(p(signal[i:i + hop_size])[0])
            confidence.append(p.get_confidence())
        return median(found[10:]), median(confidence[10:])

    def test_yinfft_confidence_below_1300Hz(self):
        """ yinfft's confidence was 0 for every note below 1300 Hz (aubio#167) """
        for freq in [110., 440., 880.]:
            found, confidence = self.sine_confidence('yinfft', 4096, 735, 44100, freq)
            assert abs(found - freq) < 2., (freq, found)
            assert .9 < confidence <= 1., (freq, confidence)

    def test_yinfft_high_notes(self):
        """ yinfft returned a sub-multiple of high notes (aubio#255, aubio#414) """
        for buf_size, hop_size, samplerate, freqs in [
                (4096, 735, 44100, [2500., 3000., 5000.]),
                # LedFx's settings
                (4096, 500, 30000, [800., 1600., 3200.])]:
            for freq in freqs:
                found, _ = self.sine_confidence('yinfft', buf_size, hop_size,
                        samplerate, freq)
                assert abs(12 * log2(found / freq)) < .5, (samplerate, freq, found)

    def test_specacf_confidence(self):
        """ specacf's confidence was its tolerance, 0.85 whatever the input """
        found, confidence = self.sine_confidence('specacf', 2048, 512, 44100, 440.)
        assert abs(found - 440.) < 2., found
        assert .9 < confidence <= 1., confidence
        _, confidence = self.sine_confidence('specacf', 2048, 512, 44100, 0.)
        assert_equal(confidence, 0.)

class aubio_pitch_tolerance(TestCase):

    methods = ['specacf', 'fcomb', 'schmitt']

    def found_in(self, p: pitch, signal: NDArray[floating]) -> list[float]:
        signal = signal.astype(float_type)
        return [float(p(signal[i:i + p.hop_size])[0])
                for i in range(0, len(signal), p.hop_size)][8:]

    def test_noise(self):
        """ specacf, fcomb and schmitt gave noise a pitch, whatever the tolerance """
        noise = random.default_rng(1).uniform(-.5, .5, 512 * 60)
        for method in self.methods:
            p = pitch(method, 2048, 512, 44100)
            assert_equal(p.get_tolerance(), .5)
            found = self.found_in(p, noise)
            assert sum(f > 0 for f in found) < len(found) / 5, (method, found)
            p.reset()
            p.set_tolerance(1)
            assert_equal(p.get_tolerance(), 1)
            found = self.found_in(p, noise)
            assert sum(f > 0 for f in found) > .9 * len(found), (method, found)

    def test_missing_fundamental(self):
        """ a low note from a small speaker lacks its lowest harmonic """
        t = arange(512 * 40, dtype=float_type) / 44100
        h = arange(2, 6)[:, None]
        signal = (.2 * sin(2 * pi * 110 * h * t + h * h)).sum(0)
        for method in self.methods:
            # also with the tolerances that suit yin, yinfft and callers of both
            for tolerance in [None, .15, .8, .85]:
                p = pitch(method, 2048, 512, 44100)
                if tolerance is not None:
                    p.set_tolerance(tolerance)
                for f in self.found_in(p, signal):
                    assert abs(f - 110) < 1, (method, tolerance, f)
                assert p.get_confidence() > .7, method

class aubio_pitch_pyinfft(TestCase):

    def run_frames(self, p, freqs):
        """ feed one hop of a sine per entry of freqs (0: silence) """
        hop_size, samplerate = p.hop_size, p.samplerate
        found, confidence, pos = [], [], 0
        for freq in freqs:
            t = (pos + arange(hop_size, dtype=float_type)) / samplerate
            pos += hop_size
            found.append(p((.5 * sin(2. * pi * freq * t)).astype(float_type))[0])
            confidence.append(p.get_confidence())
        return found, confidence

    def test_sines_and_silence(self):
        """ pyinfft follows steady tones, and is unvoiced (0) in silence """
        # LedFx's settings
        p = pitch('pyinfft', 4096, 500, 30000)
        for freq in [110., 440., 1760., 3520.]:
            found, confidence = self.run_frames(p, [freq] * 30 + [0.] * 30)
            for f in found[15:30]:
                # rounded to 10 cents; yinfft reads low sines a little sharp
                assert abs(1200 * log2(f / freq)) < 25., (freq, found)
            assert min(confidence[15:30]) > .9, (freq, confidence)
            assert_equal(found[45:], [0.] * 15)
            assert max(confidence[45:]) < .1, (freq, confidence)

    def test_midi_unit(self):
        p = pitch('pyinfft', 2048, 512, 44100)
        p.set_unit('midi')
        found, _ = self.run_frames(p, [440.] * 20)
        assert abs(median(found[10:]) - 69.) < .1, found

    def test_tolerance_ignored(self):
        """ pyinfft has no tolerance; setting one (as LedFx does) is harmless """
        p = pitch('pyinfft', 4096, 500, 30000)
        p.set_tolerance(.8)
        assert_equal(p.get_tolerance(), 1.)
        found, _ = self.run_frames(p, [440.] * 20)
        assert abs(1200 * log2(median(found[10:]) / 440.)) < 10., found

    def test_confidence_through_a_gap(self):
        """ the forward filter's voicing probability, at LedFx's settings,
        on two noisy tones around a gap: values the forward filter gave when
        it multiplied out each transition band (aubio-ledfx 0.5.1), every
        tenth frame. It now sums the band with running sums, which rounds
        differently by up to about 2e-7. """
        import numpy as np
        sr, hop = 30000, 500
        rng = np.random.default_rng(7)
        n = 120 * hop
        t = np.arange(n) / sr
        phase = 2 * np.pi * np.cumsum(np.where(t < 1.0, 220., 330.)) / sr
        x = (.5 * np.sin(phase) * (t % 1.0 < .8)
            + .05 * rng.standard_normal(n)).astype(float_type)
        p = pitch('pyinfft', 4096, hop, sr)
        confidence = []
        for i in range(0, n, hop):
            p(x[i:i + hop])
            confidence.append(p.get_confidence())
        expected = [0.010102, 0.999841, 0.999897, 0.999898, 0.999898,
            0.999506, 0.000481, 0.999972, 0.999938, 0.999939, 0.999937,
            0.999849]
        np.testing.assert_allclose(confidence[::10], expected, atol=2e-5)

    def test_small_buffer(self):
        """ too short for two periods of C8: refused, not overrun """
        with self.assertRaises(RuntimeError):
            pitch('pyinfft', 16, 16, 44100)
        # odd sizes have no Nyquist bin (fftw3f builds accept them)
        with self.assertRaises(RuntimeError):
            pitch('pyinfft', 4095, 512, 44100)
        p = pitch('pyinfft', 32, 16, 44100)
        p(fvec(16))

class aubio_pitch_wrong_params(TestCase):

    def test_nan_tolerance(self):
        for method in ['yinfft', 'yin', 'yinfast', 'mcomb']:
            p = pitch(method, 2048, 512, 44100)
            p.set_tolerance(.3)
            for bad in [float('nan'), float('inf'), -float('inf')]:
                with self.assertRaises(ValueError):
                    p.set_tolerance(bad)
            if method != 'mcomb':
                assert abs(p.get_tolerance() - .3) < 1e-6

    def test_yin_one_sample(self):
        """ pitch('yin', 1, ...) built a yin object with no difference function """
        with self.assertRaises(RuntimeError):
            pitch('yin', 1, 1, 44100)
        p = pitch('yin', 2, 1, 44100)
        p(fvec(1))

    def test_mcomb_small_buffer(self):
        """ mcomb refuses a window that is too short for its combs """
        with self.assertRaises(RuntimeError):
            pitch('mcomb', 16, 16, 44100)
        p = pitch('mcomb', 32, 16, 44100)
        p(sin(arange(16, dtype=float_type)).astype(float_type))

class aubio_pitch_mcomb(TestCase):

    settings = [(4096, 500, 30000), (2048, 256, 30000), (4096, 512, 44100), (2048, 512, 44100)]

    def tone(self, freq: float, amplitudes: list[float],
             setting: tuple[int, int, int]) -> np.ndarray:
        """ half a second of a pitch, its partials with these amplitudes """
        _, hop_size, samplerate = setting
        t = arange(samplerate // 2 // hop_size * hop_size) / samplerate
        # the phases are any that don't add up to a click
        return np.sum([a * sin(2. * pi * freq * (k + 1) * t + k * k)
                       for k, a in enumerate(amplitudes)], axis=0)

    def run_hops(self, setting: tuple[int, int, int],
                 signal: np.ndarray) -> np.ndarray:
        """ pitch and confidence, once the window is full """
        buf_size, hop_size, samplerate = setting
        p = pitch('mcomb', buf_size, hop_size, samplerate)
        p.set_silence(-200)
        blocks = signal.astype(float_type).reshape(-1, hop_size)
        out = np.array([(p(b)[0], p.get_confidence()) for b in blocks])
        return out[buf_size // hop_size + 1:].T

    def assert_pitch(self, setting: tuple[int, int, int], signal: np.ndarray,
                     freq: float) -> np.ndarray:
        found, confidence = self.run_hops(setting, signal)
        cents = 1200 * np.abs(log2(np.maximum(found, 1.) / freq))
        assert cents.max() < 10., (setting, freq, cents.max(), found[:5])
        return confidence

    def test_strong_upper_partial(self):
        """ the pitch is found when a partial above the fifth is the loudest """
        for setting in self.settings:
            for freq in [130.81, 196., 261.63]:
                self.assert_pitch(setting, self.tone(
                    freq, [.1, .1, .08, .08, .1, .3, .1, .05], setting), freq)

    def test_hum(self):
        """ mains hum louder than the music isn't taken for the pitch """
        for setting in self.settings:
            for mains in [50., 60.]:
                hum = self.tone(mains, [.3, .01, .1], setting)
                for freq in [329.63, 440., 783.99]:
                    self.assert_pitch(setting, hum + self.tone(
                        freq, [.2, .12, .08, .04], setting), freq)

    def test_noise_above_a_bass_note(self):
        """ a bass note is found under steady tones of 520 and 1560 Hz """
        for setting in self.settings:
            hop_size = setting[1]
            whine = np.tile(self.tone(520., [.2, 0., .1], setting), 3)
            for freq in [98., 110.]:
                note = self.tone(freq, [.25, .12, .06, .03], setting)
                signal = whine.copy()
                signal[-len(note):] += note
                found = self.run_hops(setting, signal)[0]
                tail = found[-(len(note) // hop_size) // 2:]
                cents = 1200 * np.abs(log2(np.maximum(tail, 1.) / freq))
                assert cents.max() < 20., (setting, freq, cents.max(), tail[:5])

    def test_held_note(self):
        """ a note held for long isn't taken for steady noise """
        rng = np.random.default_rng(2)
        for setting in self.settings:
            _, hop_size, samplerate = setting
            t = arange(30 * samplerate // hop_size * hop_size) / samplerate
            signal = np.sum([.2 * .6 ** k * sin(2. * pi * 261.63 * (k + 1) * t + k * k)
                             for k in range(8)], axis=0)
            signal += .06 * rng.standard_normal(len(t))
            self.assert_pitch(setting, signal, 261.63)

    def test_low_notes(self):
        """ the weighting against hum leaves low notes alone """
        for freq in [41.2, 55., 98.]:
            self.assert_pitch(self.settings[0], self.tone(freq, [.3, .15, .08, .04],
                                                          self.settings[0]), freq)

    def test_confidence(self):
        """ the confidence was always 0 """
        for setting in self.settings:
            tone = self.tone(220., [.3, .2, .1, .05], setting)
            noise = .2 * np.random.default_rng(1).standard_normal(len(tone))
            assert self.assert_pitch(setting, tone, 220.).min() > .95
            # partials beyond the comb's don't count, nor does the level
            saw = self.tone(110., [.3 / k for k in range(1, 40)], setting)
            assert self.assert_pitch(setting, saw, 110.).min() > .9
            assert self.assert_pitch(setting, tone / 100, 220.).min() > .95
            assert median(self.run_hops(setting, noise)[1]) < .5
            assert_equal(self.run_hops(setting, 0 * tone), 0)

class aubio_pitch_units(TestCase):

    def sine_pitch(self, method, unit, buf_size, hop_size, samplerate, freq):
        p = pitch(method, buf_size, hop_size, samplerate)
        p.set_unit(unit)
        t = arange(hop_size * 40, dtype=float_type) / samplerate
        signal = (.5 * sin(2. * pi * freq * t)).astype(float_type)
        found = [p(signal[i:i + hop_size])[0]
                 for i in range(0, len(signal), hop_size)]
        return median(found[10:])

    def test_cent(self):
        """ "cent" returned MIDI note numbers: it is 100 times the MIDI note,
        cents above MIDI note 0 (8.1758 Hz) """
        for freq in [110., 440., 1000.]:
            cent = self.sine_pitch('yinfft', 'cent', 4096, 735, 44100, freq)
            midi = self.sine_pitch('yinfft', 'midi', 4096, 735, 44100, freq)
            assert abs(cent - 100 * freqtomidi(freq)) < 5., (freq, cent)
            assert abs(cent - 100 * midi) < .01, (freq, cent, midi)
        assert_equal(self.sine_pitch('yinfft', 'cent', 4096, 735, 44100, 0.), 0.)

class aubio_pitch_yinfft_bass(TestCase):

    def test_sines(self):
        """ yinfft read low sines sharp: +82 cents at 42 Hz, +12 at 100 Hz at
        LedFx's 4096/500/30000, +159 cents at 42 Hz at 4096/735/44100 """
        for buf_size, hop_size, samplerate in [(4096, 500, 30000),
                                               (4096, 735, 44100)]:
            for freq in [42., 50., 60., 71., 84., 100., 150., 440.]:
                p = pitch('yinfft', buf_size, hop_size, samplerate)
                p.set_tolerance(.8)
                t = arange(hop_size * 40, dtype=float_type) / samplerate
                signal = (.5 * sin(2. * pi * freq * t)).astype(float_type)
                found = [p(signal[i:i + hop_size])[0]
                         for i in range(0, len(signal), hop_size)]
                cents = 1200 * log2(median(found[10:]) / freq)
                assert abs(cents) < 5., (samplerate, freq, cents)

if __name__ == '__main__':
    from unittest import main
    main()
