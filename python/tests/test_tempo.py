#! /usr/bin/env python

from unittest import main
from numpy.testing import TestCase, assert_equal, assert_almost_equal
import aubio
import numpy as np
from aubio import float_type, tempo

class aubio_tempo_default(TestCase):

    def test_members(self):
        o = aubio.tempo()
        assert_equal ([o.buf_size, o.hop_size, o.method, o.samplerate],
            [1024,512,'default',44100])

class aubio_tempo_params(TestCase):

    samplerate = 44100

    def setUp(self):
        self.o = aubio.tempo(samplerate = self.samplerate)

    def test_get_delay(self):
        self.assertEqual(self.o.get_delay(), 0)

    def test_set_delay(self):
        val = 256
        self.o.set_delay(val)
        assert_equal (self.o.get_delay(), val)

    def test_set_negative_delay(self):
        """ a negative delay comes back negative, not as 2**32 - n (aubio#151) """
        self.o.set_delay(-100)
        assert_equal (self.o.get_delay(), -100)

    def test_get_delay_s(self):
        self.assertEqual(self.o.get_delay_s(), 0.)

    def test_set_delay_s(self):
        val = .05
        self.o.set_delay_s(val)
        assert_almost_equal (self.o.get_delay_s(), val)

    def test_get_delay_ms(self):
        self.assertEqual(self.o.get_delay_ms(), 0.)

    def test_set_delay_ms(self):
        val = 50.
        self.o.set_delay_ms(val)
        assert_almost_equal (self.o.get_delay_ms(), val)

    def test_get_threshold(self):
        assert_almost_equal(self.o.get_threshold(), 0.3)

    def test_set_threshold(self):
        val = .1
        self.o.set_threshold(val)
        assert_almost_equal (self.o.get_threshold(), val)

    def test_get_silence(self):
        self.assertEqual(self.o.get_silence(), -90.)

    def test_set_silence(self):
        val = -50.
        self.o.set_silence(val)
        assert_almost_equal (self.o.get_silence(), val)

    def test_get_last(self):
        self.assertEqual(self.o.get_last(), 0.)

    def test_get_last_s(self):
        self.assertEqual(self.o.get_last_s(), 0.)

    def test_get_last_ms(self):
        self.assertEqual(self.o.get_last_ms(), 0.)

    def test_get_period(self):
        self.assertEqual(self.o.get_period(), 0.)

    def test_get_period_s(self):
        self.assertEqual(self.o.get_period_s(), 0.)

    def test_get_last_tatum(self):
        self.assertEqual(self.o.get_last_tatum(), 0.)

    def test_set_tatum_signature(self):
        self.o.set_tatum_signature(8)
        self.o.set_tatum_signature(64)
        self.o.set_tatum_signature(1)

    def test_set_wrong_tatum_signature(self):
        with self.assertRaises(ValueError):
            self.o.set_tatum_signature(101)
        with self.assertRaises(ValueError):
            self.o.set_tatum_signature(0)

def click_train(bpm, samplerate, seconds=20):
    """ short noise bursts every beat """
    n = int(seconds * samplerate)
    signal = np.zeros(n, dtype=float_type)
    rng = np.random.default_rng(0)
    burst_len = int(0.02 * samplerate)
    envelope = np.exp(-np.arange(burst_len) / (0.004 * samplerate))
    for start in np.arange(0, n - burst_len, 60. * samplerate / bpm):
        start = int(round(start))
        signal[start:start + burst_len] += rng.standard_normal(burst_len) * envelope
    return signal


class aubio_tempo_samplerates(TestCase):
    """ the 206 bpm ceiling holds whatever the detection frame rate:
    it was a fixed 25 frames, 144 bpm at 30000/500 (LedFx) and 103 bpm at
    22050/512, so faster tempos were halved (aubio#284) """

    def found_bpm(self, bpm, samplerate, hop_size, win_s):
        o = tempo("default", win_s, hop_size, samplerate)
        signal = click_train(bpm, samplerate)
        for i in range(0, len(signal) - hop_size, hop_size):
            o(signal[i:i + hop_size])
        return o.get_bpm()

    def assert_tracks(self, samplerate, hop_size, win_s):
        for bpm in (120., 150., 160.):
            found = self.found_bpm(bpm, samplerate, hop_size, win_s)
            assert abs(found - bpm) < .05 * bpm, (bpm, found)

    def test_ledfx_rate(self):
        self.assert_tracks(30000, 500, 4096)

    def test_22050(self):
        self.assert_tracks(22050, 512, 1024)

    def test_44100_unchanged(self):
        self.assert_tracks(44100, 512, 1024)

def click_sections(sections, samplerate):
    """ click_train, with the tempo changing: sections is a list of
    (bpm, seconds) """
    total = sum(seconds for _, seconds in sections)
    signal = np.zeros(int(total * samplerate), dtype=float_type)
    rng = np.random.default_rng(0)
    burst_len = int(0.02 * samplerate)
    envelope = np.exp(-np.arange(burst_len) / (0.004 * samplerate))
    t, end = .5, 0.
    for bpm, seconds in sections:
        end += seconds
        while t < end:
            start = int(round(t * samplerate))
            n = min(burst_len, len(signal) - start)
            if n > 0:
                signal[start:start + n] += \
                    (rng.standard_normal(burst_len) * envelope)[:n]
            t += 60. / bpm
    return signal


def noise_bursts(samplerate, seconds=20):
    """ single samples of noise at random, about 44 a second """
    rng = np.random.default_rng(5)
    n = int(seconds * samplerate)
    return (rng.standard_normal(n) * (rng.random(n) < .001)).astype(float_type)


def track(signal, samplerate, hop_size, win_s):
    """ bpm, confidence and beat flag after each hop """
    o = tempo("default", win_s, hop_size, samplerate)
    bpm, conf, beats = [], [], []
    for i in range(0, len(signal) - hop_size + 1, hop_size):
        beats.append(o(signal[i:i + hop_size])[0] != 0)
        bpm.append(o.get_bpm())
        conf.append(o.get_confidence())
    return np.array(bpm), np.array(conf), np.array(beats)


class aubio_tempo_confidence(TestCase):
    """ the confidence was the comb filter peak over the sum of a
    mean-removed autocorrelation, which can be near zero or negative:
    noise bursts read up to 1.56 at 44100/512, clicks 1.9 and -5.6 at
    30000/500 """

    def assert_bounded(self, samplerate, hop_size, win_s):
        _, noise_conf, _ = track(noise_bursts(samplerate), samplerate,
                hop_size, win_s)
        assert 0 <= noise_conf.min() and noise_conf.max() <= 1, \
            (noise_conf.min(), noise_conf.max())
        for bpm in (80., 120., 174.):
            _, conf, _ = track(click_train(bpm, samplerate), samplerate,
                    hop_size, win_s)
            assert 0 <= conf.min() and conf.max() <= 1, \
                (bpm, conf.min(), conf.max())
            # a steady beat scores above noise once both have settled
            half = len(conf) // 2
            assert np.median(conf[half:]) > np.median(noise_conf[half:]), \
                (bpm, np.median(conf[half:]), np.median(noise_conf[half:]))

    def test_44100(self):
        self.assert_bounded(44100, 512, 1024)

    def test_ledfx_rate(self):
        self.assert_bounded(30000, 500, 4096)


class aubio_tempo_silence(TestCase):
    """ digital silence has no tempo: it read the 120 bpm prior, from the
    start and after music """

    samplerate, hop_size, win_s = 44100, 512, 1024

    def test_zeros(self):
        zeros = np.zeros(10 * self.samplerate, dtype=float_type)
        bpm, conf, beats = track(zeros, self.samplerate, self.hop_size,
                self.win_s)
        assert_equal(bpm, 0)
        assert_equal(conf, 0)
        assert not beats.any()

    def test_music_then_zeros(self):
        """ the last tempo holds through the silence, with no beats """
        music = click_train(140., self.samplerate)
        signal = np.concatenate([music,
            np.zeros(20 * self.samplerate, dtype=float_type)])
        bpm, _, beats = track(signal, self.samplerate, self.hop_size,
                self.win_s)
        silent = len(music) // self.hop_size + 64  # the beats already due
        assert abs(bpm[-1] - 140.) < .02 * 140., bpm[-1]
        assert not beats[silent:].any(), np.nonzero(beats[silent:])


def gapped_clicks(bpm, samplerate, seconds, first=.5):
    """ 30 ms clicks with digital silence between them """
    signal = np.zeros(int(seconds * samplerate), dtype=float_type)
    n = int(.03 * samplerate)
    s = np.arange(n) / samplerate
    click = .5 * np.sin(2 * np.pi * 1000. * s) * np.exp(-s / .005)
    starts = np.arange(first, seconds - .03, 60. / bpm)
    for t in starts:
        start = int(round(t * samplerate))
        signal[start:start + n] += click
    return signal, len(starts)


class aubio_tempo_silence_gate(TestCase):
    """ the silence gate tested only the hop of each beat, and beats come a
    few milliseconds early: on clicks with digital silence between them,
    every beat fell in the silent hop before its click and was dropped, at
    any silence threshold, while get_last() moved on regardless """

    def check(self, samplerate, hop_size, win_s, first):
        signal, clicks = gapped_clicks(120., samplerate, 12., first=first)
        signal = np.concatenate([signal,
            np.zeros(4 * samplerate, dtype=float_type)])
        o = tempo("default", win_s, hop_size, samplerate)
        beats, ghosts, after, last = 0, 0, 0, o.get_last()
        for i in range(0, len(signal) - hop_size + 1, hop_size):
            if o(signal[i:i + hop_size])[0]:
                beats += 1
                if i > 12 * samplerate:
                    after += 1
            elif o.get_last() != last:
                ghosts += 1
            last = o.get_last()
        # the first two seconds or so go to finding the tempo
        assert beats + 5 >= clicks, (beats, clicks)
        assert ghosts == 0, ghosts
        # only the beat due one period after the last click can be reported
        assert after <= 1, after

    def test_ledfx_rate(self):
        for first in (.5, .508, .514):
            self.check(30000, 500, 4096, first)

    def test_44100(self):
        self.check(44100, 512, 1024, .5)

    def test_48000(self):
        self.check(48000, 1024, 2048, .5)


class aubio_tempo_change(TestCase):
    """ at low detection frame rates the step change threshold, 2 * 3.9
    frames, spans most of a beat: at 48000/1024, after 174 bpm, 120 bpm was
    read as 179.7 (3:2) for as long as it lasted """

    def test_3_2_change_low_frame_rate(self):
        samplerate, hop_size, win_s = 48000, 1024, 2048
        signal = click_sections([(174., 8.), (120., 12.)], samplerate)
        bpm, _, _ = track(signal, samplerate, hop_size, win_s)
        t = (np.arange(len(bpm)) + 1) * hop_size / samplerate
        last = bpm[t > t[-1] - 3.]
        assert np.all(abs(last - 120.) < .02 * 120.), (last.min(), last.max())


if __name__ == '__main__':
    main()
