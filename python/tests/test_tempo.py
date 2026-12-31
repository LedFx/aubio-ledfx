#! /usr/bin/env python

from unittest import main, mock
from numpy.testing import TestCase, assert_equal, assert_almost_equal
import aubio
import numpy as np
from numpy.typing import NDArray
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

    def test_set_silence_not_finite(self):
        with self.assertRaises(ValueError):
            self.o.set_silence(float('nan'))
        assert_equal(self.o.get_silence(), -90.)

    def test_set_hold_s(self) -> None:
        assert_equal(self.o.get_hold_s(), 2)
        for seconds in (0, 10, .5):
            self.o.set_hold_s(seconds)
            assert_equal(self.o.get_hold_s(), seconds)
        for wrong in (-.1, 10.1, float('nan'), float('inf'), -float('inf')):
            with self.assertRaises(ValueError):
                self.o.set_hold_s(wrong)
            assert_equal(self.o.get_hold_s(), .5)
        assert self.o.is_holding() is False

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

    def test_last_tatum_delay(self):
        """ the delay is added to the last tatum, as to the last beat """
        self.o.set_delay(1000)
        assert_equal(self.o.get_last_tatum(), self.o.get_last())

    def test_set_tatum_signature(self):
        self.assertEqual(self.o.get_tatum_signature(), 4)
        for signature in (8, 64, 1):
            self.o.set_tatum_signature(signature)
            self.assertEqual(self.o.get_tatum_signature(), signature)

    def test_set_wrong_tatum_signature(self):
        with self.assertRaises(ValueError):
            self.o.set_tatum_signature(101)
        with self.assertRaises(ValueError):
            self.o.set_tatum_signature(0)
        self.assertEqual(self.o.get_tatum_signature(), 4)

class aubio_tempo_tatums(TestCase):

    def tatums(self, signature):
        " what each hop of clicks at 120 bpm has, and the time of the last tatum "
        o = tempo("default", 1024, 512, 44100)
        o.set_tatum_signature(signature)
        found = []
        for hop in click_train(120., 44100, 12)[:1000 * 512].reshape(-1, 512):
            o(hop)
            found.append((o.was_tatum(), o.is_beat(), o.get_last_tatum()))
            assert_equal(o.was_tatum(), found[-1][0])
        return found

    def test_tatums_divide_the_beats(self):
        for signature in (1, 2, 4, 6):
            found = self.tatums(signature)
            assert all((kind == 2) == beat for kind, beat, _ in found)
            events = [(kind, time) for kind, _, time in found if kind]
            assert_equal(events[0][0], 2)
            # once the tempo is steady
            steady = events[-6 * signature:]
            assert_equal(sorted(kind for kind, _ in steady),
                [1] * 6 * (signature - 1) + [2] * 6)
            assert_almost_equal(np.diff([time for _, time in steady]) / 22050,
                1 / signature, decimal=2)

    def test_tatums_stop_in_silence(self):
        " with the beats, and the time of the last one stays "
        o = tempo("default", 1024, 512, 44100)
        o.set_hold_s(0)
        clicks = click_train(120., 44100, 12)[:1000 * 512]
        silence = np.zeros(300 * 512, dtype=float_type)
        found = []
        for hop in np.concatenate([clicks, silence]).reshape(-1, 512):
            o(hop)
            found.append((o.was_tatum(), o.get_last_tatum()))
        kinds, last = zip(*found)
        # a beat is 43 hops
        assert any(kinds[950:1000])
        assert not any(kinds[1000 + 2 * 43:])
        assert_equal(last[1000 + 2 * 43], last[-1])

    def test_no_tatum_before_the_first_beat(self):
        assert_equal(tempo().was_tatum(), 0)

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


# what the classes from here on run on: "default", and in the subclasses at the
# end "specflux", whose comb most of them were written for
METHOD = "default"


class aubio_tempo_samplerates(TestCase):
    """ the 206 bpm ceiling holds whatever the detection frame rate:
    it was a fixed 25 frames, 144 bpm at 30000/500 (LedFx) and 103 bpm at
    22050/512, so faster tempos were halved (aubio#284) """

    def found_bpm(self, bpm, samplerate, hop_size, win_s):
        o = tempo(METHOD, win_s, hop_size, samplerate)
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


def track(signal, samplerate, hop_size, win_s, hold=2.):
    """ bpm, confidence and beat flag after each hop """
    o = tempo(METHOD, win_s, hop_size, samplerate)
    o.set_hold_s(hold)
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
        """ the last tempo holds through the silence, with no beats once the
        hold is over """
        music = click_train(140., self.samplerate)
        signal = np.concatenate([music,
            np.zeros(20 * self.samplerate, dtype=float_type)])
        for hold in (0., 2.):
            bpm, _, beats = track(signal, self.samplerate, self.hop_size,
                    self.win_s, hold)
            # the beats already due
            silent = len(music) // self.hop_size + 64
            assert abs(bpm[-1] - 140.) < .02 * 140., bpm[-1]
            if hold > 0:
                silent += int((hold - .5) * self.samplerate / self.hop_size)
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
        # only the beat due one period after the last click can be reported,
        # and with the hold those of 2 s after it
        self.check_hold(samplerate, hop_size, win_s, first, 0, (0, 1))
        self.check_hold(samplerate, hop_size, win_s, first, 2, (3, 4))

    def check_hold(self, samplerate: int, hop_size: int, win_s: int,
            first: float, hold: float, due: tuple[int, int]) -> None:
        signal, clicks = gapped_clicks(120., samplerate, 12., first=first)
        signal = np.concatenate([signal,
            np.zeros(4 * samplerate, dtype=float_type)])
        o = tempo(METHOD, win_s, hop_size, samplerate)
        o.set_hold_s(hold)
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
        assert due[0] <= after <= due[1], (hold, after)

    def test_ledfx_rate(self):
        for first in (.5, .508, .514):
            self.check(30000, 500, 4096, first)

    def test_44100(self):
        self.check(44100, 512, 1024, .5)

    def test_48000(self):
        self.check(48000, 1024, 2048, .5)


class aubio_tempo_hold(TestCase):
    """ the beat goes on in silence for the time of set_hold_s() """

    def test_beats_go_on(self) -> None:
        rate, hop = 30000, 500
        # it stops at 0.3 of a beat
        rng = np.random.default_rng(1)
        music = click_train(120., rate, 12)[:int(11.65 * rate) // hop * hop]
        music = music + rng.uniform(-1e-3, 1e-3, len(music)).astype(float_type)
        silence = np.zeros(4 * rate, dtype=float_type)
        o = tempo(METHOD, 4096, hop, rate)
        for block in music.reshape(-1, hop):
            o(block)
            assert not o.is_holding()
        bpm, sure, place = o.get_bpm(), o.get_confidence(), o.get_bar_beat()
        assert abs(bpm - 120) < 2 and sure > 0, (bpm, sure)
        beats, places = [], []
        for i, block in enumerate(silence.reshape(-1, hop)):
            o(block)
            silent = (i + 1) * hop / rate
            goes_on = silent <= 2
            assert_equal(o.get_phase() > 0, goes_on)
            # for the first beat it is the tracker's own
            if not .45 < silent < .55:
                assert_equal(o.is_holding(), .5 < silent and goes_on)
                assert_equal(o.get_confidence() == 0, silent > .5)
            if silent > .55:
                assert_equal(o.get_bpm(), bpm)
            if o.is_beat():
                beats.append(o.get_last_s())
                places.append(o.get_bar_beat())
        assert_equal(len(beats), 4)
        assert_almost_equal(np.diff(beats)[1:], [60 / bpm] * 2, decimal=3)
        assert abs(beats[1] - beats[0] - 60 / bpm) < .05, beats
        # the first one is the tracker's own, which hears the bar stop
        assert_equal(places[1:], [(place + k) % 4 for k in (2, 3, 4)])
        assert_equal(o.get_bar_beat(), places[-1])

    def test_slow_clicks(self) -> None:
        """ read at twice their tempo, their silences are longer than a beat,
        and there was no beat at a click. Also after a faster song """
        rate, hop = 30000, 500
        fast, _ = gapped_clicks(150., rate, 12.)
        slow, _ = gapped_clicks(45., rate, 24.)
        for start in (0, len(fast)):
            o = tempo(METHOD, 4096, hop, rate)
            beats = []
            for block in np.concatenate([fast[:start], slow]).reshape(-1, hop):
                o(block)
                if o.is_beat():
                    beats.append(o.get_last_s())
            assert abs(o.get_bpm() - 90) < 1, o.get_bpm()
            clicks = start / rate + np.arange(.5, 23, 60 / 45)[-8:]
            assert_equal([min(abs(b - c) for b in beats) < .07
                for c in clicks], [True] * 8)


def accented_train(bpm, samplerate, weak, seconds=20):
    """ click_train with every other burst at `weak` times the level """
    n = int(seconds * samplerate)
    signal = np.zeros(n, dtype=float_type)
    rng = np.random.default_rng(0)
    burst_len = int(0.02 * samplerate)
    envelope = np.exp(-np.arange(burst_len) / (0.004 * samplerate))
    for k, start in enumerate(np.arange(0, n - burst_len,
            60. * samplerate / bpm)):
        start = int(round(start))
        signal[start:start + burst_len] += rng.standard_normal(burst_len) \
            * envelope * (1. if k % 2 == 0 else weak)
    return signal


def final_bpm(signal, samplerate, hop_size, win_s, prior=None, at=0,
        method="default"):
    """ the tempo after the whole signal, with set_prior(*prior) called
    once `at` samples are in """
    o = tempo(method, win_s, hop_size, samplerate)
    for i in range(0, len(signal) - hop_size + 1, hop_size):
        if prior is not None and i == at:
            o.set_prior(*prior)
        o(signal[i:i + hop_size])
    return o.get_bpm()


class aubio_tempo_prior(TestCase):
    """ the tempo prior was fixed at 120 bpm: drum and bass at 174 bpm with
    a weaker backbeat read 87, and 85 bpm with a strong half-beat read 170 """

    rates = [(30000, 500, 4096), (44100, 512, 1024), (48000, 1024, 2048)]

    def test_defaults(self):
        o = tempo(METHOD, 4096, 500, 30000)
        assert_equal(o.get_prior(), 120.)
        assert_equal(o.get_prior_width(), 1.)
        o.set_prior(90., .5)
        assert_equal(o.get_prior(), 90.)
        assert_equal(o.get_prior_width(), .5)

    def test_wrong_prior(self):
        o = tempo(METHOD, 4096, 500, 30000)
        for centre, width in ((0., 1.), (-90., 1.), (90., 0.), (90., -1.),
                (20., 1.), (5000., 1.)):
            with self.assertRaises(ValueError):
                o.set_prior(centre, width)
        assert_equal(o.get_prior(), 120.)

    def test_fast_tempo(self):
        for samplerate, hop_size, win_s in self.rates:
            signal = accented_train(174., samplerate, .3)
            for method in ("default", "specflux"):
                found = final_bpm(signal, samplerate, hop_size, win_s,
                        prior=(90., 1.), method=method)
                assert abs(found - 87.) < .02 * 87., (method, found)
                found = final_bpm(signal, samplerate, hop_size, win_s,
                        prior=(170., 1.), method=method)
                assert abs(found - 174.) < .02 * 174., (method, found)
            # without one, "default" hears either
            found = final_bpm(signal, samplerate, hop_size, win_s,
                    method="specflux")
            assert abs(found - 87.) < .02 * 87., found

    def test_wide(self) -> None:
        """ a wide prior hardly moves the tempo that is read without one """
        samplerate, hop_size, win_s = self.rates[0]
        signal = accented_train(174., samplerate, .3)
        for method in ("default", "specflux"):
            for prior, bpm in ((None, 87.), ((170., 1.), 174.),
                    ((170., 8.), 87.)):
                found = final_bpm(signal, samplerate, hop_size, win_s,
                        prior=prior, method=method)
                assert abs(found - bpm) < .02 * bpm, (method, prior, found)

    def test_set_while_tracking(self):
        """ a new prior applies to a tempo already found """
        samplerate, hop_size, win_s = self.rates[0]
        signal = accented_train(174., samplerate, .3)
        found = final_bpm(signal, samplerate, hop_size, win_s,
                prior=(170., 1.), at=600 * hop_size)
        assert abs(found - 174.) < .02 * 174., found

    def test_slow_tempo(self):
        # hits this much alike are each a beat to "default", which takes a
        # narrower prior to hear otherwise
        for samplerate, hop_size, win_s in self.rates:
            signal = accented_train(170., samplerate, .7)
            for method, width in (("default", .5), ("specflux", 1.)):
                found = final_bpm(signal, samplerate, hop_size, win_s,
                        method=method)
                assert abs(found - 170.) < .02 * 170., (method, found)
                found = final_bpm(signal, samplerate, hop_size, win_s,
                        prior=(90., width), method=method)
                assert abs(found - 85.) < .02 * 85., (method, found)


def follow_time(signal, samplerate, hop_size, win_s, bpm, change, fast=None,
        method="default"):
    """ seconds from `change` until the tempo is within 4% of bpm for good """
    o = tempo(method, win_s, hop_size, samplerate)
    if fast is not None:
        o.set_fast_response(fast)
    found = []
    for i in range(0, len(signal) - hop_size + 1, hop_size):
        o(signal[i:i + hop_size])
        found.append(o.get_bpm())
    found = np.array(found)
    t = (np.arange(len(found)) + 1) * hop_size / samplerate
    wrong = np.nonzero(abs(found / bpm - 1) >= .04)[0]
    return t[wrong[-1] + 1] - change if len(wrong) else 0.


class aubio_tempo_fast_response(TestCase):
    """ fast_response, on by default, halves the memory of "default". The
    other methods estimate the tempo every second from 6 s weighted towards
    the most recent. Without it, every 1.5 s from 6 s
    weighted alike, a change from 100 to 140 bpm takes 6.7 s to follow at
    30000/500. It was off by default in 0.5.1 only, while the reported beats
    were extrapolated from the comb and landed on the off-beat more often
    with it (#121); they now come from the beat phase either way """

    rates = [(30000, 500, 4096), (44100, 512, 1024), (48000, 1024, 2048)]

    def test_follow(self):
        for samplerate, hop_size, win_s in self.rates:
            signal = click_sections([(100., 20.), (140., 20.)], samplerate)
            for method, longer in (("default", .5), ("specflux", 1.5)):
                fast = follow_time(signal, samplerate, hop_size, win_s, 140.,
                        20., method=method)
                slow = follow_time(signal, samplerate, hop_size, win_s, 140.,
                        20., fast=0, method=method)
                assert fast < 5., (method, samplerate, fast)
                assert slow > fast + longer, (method, samplerate, slow, fast)

    def test_set_fast_response(self):
        o = tempo(METHOD, 4096, 500, 30000)
        # on by default (off in 0.5.1 only)
        assert_equal(o.get_fast_response(), 1)
        o.set_fast_response(0)
        assert_equal(o.get_fast_response(), 0)
        o.set_prior(90., 1.)
        o.set_fast_response(1)
        assert_equal(o.get_fast_response(), 1)
        o.set_fast_response(0)
        assert_equal(o.get_fast_response(), 0)
        # the prior is kept
        assert_equal(o.get_prior(), 90.)
        o(np.zeros(500, dtype=float_type))
        # only before the first hop
        with self.assertRaises(ValueError):
            o.set_fast_response(1)
        assert_equal(o.get_fast_response(), 0)
        # setting the value it has is fine
        o.set_fast_response(0)


class aubio_tempo_phase(TestCase):
    """ the beat phase, every hop: one DFT bin at the beat period over the
    last 6 s of the detection function """

    rates = [(30000, 500, 4096), (44100, 512, 1024), (48000, 1024, 2048)]

    def test_before_tempo(self):
        o = tempo(METHOD, 4096, 500, 30000)
        o(np.zeros(500, dtype=float_type))
        assert_equal(o.get_phase(), 0)
        assert_equal(o.get_pulse(), 0)

    def test_clicks(self):
        """ near 0 at the end of the hop each click starts in, and the
        pulse is max(cos(2 pi phase), 0) """
        for samplerate, hop_size, win_s in self.rates:
            signal, _ = gapped_clicks(120., samplerate, 12., first=0.)
            o = tempo(METHOD, win_s, hop_size, samplerate)
            period = samplerate // 2
            errors = []
            for i in range(0, len(signal) - hop_size + 1, hop_size):
                o(signal[i:i + hop_size])
                phase, pulse = o.get_phase(), o.get_pulse()
                assert 0 <= phase < 1, phase
                # both 0: no phase, before the tempo is found
                if phase or pulse:
                    assert_almost_equal(pulse,
                            max(np.cos(2 * np.pi * phase), 0), decimal=5)
                starts = (i + period - 1) // period * period
                if i > 6 * samplerate and starts < i + hop_size:
                    errors.append(min(phase, 1 - phase))
            errors = np.array(errors)
            assert len(errors) >= 10, len(errors)
            assert np.all(errors < .1), (samplerate, errors.max())

    def test_follows_change(self):
        """ beats taken where the phase wraps follow a change from 100 to
        140 bpm """
        samplerate, hop_size, win_s = self.rates[0]
        signal = click_sections([(100., 20.), (140., 20.)], samplerate)
        o = tempo(METHOD, win_s, hop_size, samplerate)
        prev, beats = None, []
        for i in range(0, len(signal) - hop_size + 1, hop_size):
            o(signal[i:i + hop_size])
            phase = o.get_phase()
            if prev is not None and o.get_bpm() > 0 and phase < prev - .5:
                beats.append(i + hop_size)
            prev = phase
        beats = np.array(beats) / samplerate
        last = np.diff(beats[beats > 30.])
        assert abs(np.median(last) - 60. / 140.) < .01, np.median(last)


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


def lcg_noise(n, seed):
    """ uniform in [-0.5, 0.5), the generator of the C tests """
    out = np.empty(n)
    for i in range(n):
        seed = (seed * 1664525 + 1013904223) & 0xffffffff
        out[i] = (seed >> 8) / 16777216. - .5
    return out


def drum_groove(bpm, lead, samplerate, seconds=30., fills=True,
        shift_at=None):
    """ a rock groove in 16th-note steps, every fourth bar a fill of kicks
    and snares on every 16th, as test-tempo-grooves.c makes it; with
    shift_at, half a beat later from that time. Returns the signal and the
    beat times """
    n = int((seconds + lead) * samplerate)
    signal = np.zeros(n)
    t = np.arange(int(.3 * samplerate)) / samplerate
    kick = np.sin(2 * np.pi * np.cumsum(50 + 110 * np.exp(-t * 35))
            / samplerate) * np.exp(-t * 9)
    t = np.arange(int(.2 * samplerate)) / samplerate
    snare = lcg_noise(len(t), 3) * np.exp(-t * 18) * 1.2 \
        + np.sin(2 * np.pi * 185 * t) * np.exp(-t * 25) * .7
    hat_len = int(.06 * samplerate)
    hihat = np.diff(lcg_noise(hat_len + 1, 7)) \
        * np.exp(-np.arange(hat_len) / samplerate * 70) * .5
    sounds = {"k": kick, "K": kick * .6, "s": snare, "w": snare * .3,
            "h": hihat}
    groove = ["kh", "", "h", "", "sh", "", "h", ""] * 2
    fill = ["k", "K", "s", "w", "k", "K", "s", "s",
            "K", "k", "s", "w", "s", "s", "s", "s"]
    step = 60. / bpm / 4
    beats = []
    i = 0
    while True:
        at = lead + i * step
        if shift_at is not None and at >= shift_at:
            at += 2 * step
        if at >= seconds + lead - .3:
            break
        hits = (fill if fills and (i // 16) % 4 == 3 else groove)[i % 16]
        if i % 4 == 0:
            beats.append(at)
        b = int(np.floor(at * samplerate + .5))
        for c in hits:
            s = sounds[c][:n - b]
            signal[b:b + len(s)] += s
        i += 1
    signal += lcg_noise(n, 11) * 2e-3
    return (signal / np.abs(signal).max() * .9).astype(float_type), \
        np.array(beats)


def phase_errors(signal, beats, fast, samplerate=30000, hop_size=500,
        win_s=4096):
    """ the beat phase at each beat, from the last hop ending at or before
    it, as a distance to the beat in beats """
    o = tempo(METHOD, win_s, hop_size, samplerate)
    o.set_fast_response(fast)
    phase = []
    for i in range(0, len(signal) - hop_size + 1, hop_size):
        o(signal[i:i + hop_size])
        phase.append(o.get_phase())
    phase = np.array(phase)
    ends = (np.arange(len(phase)) + 1) * hop_size / samplerate
    at = phase[np.searchsorted(ends, beats, side='right') - 1]
    return np.minimum(at, 1 - at)


class aubio_tempo_phase_fills(TestCase):
    """ on drum fills the beat phase followed the snare rolls between the
    beats: at 110 bpm with a fill every fourth bar it read 0.2 to 0.43 beat
    late for each fill and about two beats after it """

    def test_fills(self):
        for fast in (0, 1):
            for lead in (0., .1):
                signal, beats = drum_groove(110., lead, 30000)
                errors = phase_errors(signal, beats[beats >= 8.], fast)
                assert len(errors) >= 30, len(errors)
                assert np.mean(errors < .1) >= .95, (fast, lead,
                        np.mean(errors < .1))

    def test_real_shift(self):
        """ a change of phase that lasts is followed after the hold """
        for fast in (0, 1):
            signal, beats = drum_groove(110., 0., 30000, seconds=40.,
                    fills=False, shift_at=15.)
            errors = phase_errors(signal, beats, fast)
            bad = np.nonzero((errors >= .1) & (beats >= 15.))[0]
            settled = beats[bad[-1] + 1] - 15. if len(bad) else 0.
            assert settled < 7., (fast, settled)


def house_groove(bpm, lead, samplerate, seconds=20., hat=.6, sixteenth=0.):
    """ a kick on every beat, a snare on 2 and 4, an open hi-hat on every
    off-beat, after lead seconds of noise floor; peak 0.9, as
    test-tempo-grooves.c makes it. sixteenth, when not 0, adds a closed
    hi-hat on the sixteenth before each beat at that level """
    n = int((seconds + lead) * samplerate)
    signal = np.zeros(n)
    period = 60. / bpm
    t = np.arange(int(.3 * samplerate)) / samplerate
    kick = np.sin(2 * np.pi * np.cumsum(50 + 110 * np.exp(-t * 35))
            / samplerate) * np.exp(-t * 9)
    hat_len = int(.06 * samplerate)
    hihat = np.diff(lcg_noise(hat_len + 1, 7)) \
        * np.exp(-np.arange(hat_len) / samplerate * 70) * hat
    snare_len = int(.2 * samplerate)
    snare = lcg_noise(snare_len, 3) \
        * np.exp(-np.arange(snare_len) / samplerate * 18) * .4
    closed_len = int(.03 * samplerate)
    closed = np.diff(lcg_noise(closed_len + 1, 13)) \
        * np.exp(-np.arange(closed_len) / samplerate * 150) * sixteenth
    k = 0
    while lead + k * period < seconds + lead - .3:
        b = int(np.floor((lead + k * period) * samplerate + .5))
        o = int(np.floor((lead + (k + .5) * period) * samplerate + .5))
        s = int(np.floor((lead + (k + .75) * period) * samplerate + .5))
        if sixteenth and s + closed_len < n:
            signal[s:s + closed_len] += closed
        signal[b:b + len(kick)] += kick[:n - b]
        if k % 2 == 1:
            signal[b:b + snare_len] += snare[:n - b]
        if o + hat_len < n:
            signal[o:o + hat_len] += hihat
        k += 1
    signal += lcg_noise(n, 11) * 2e-3
    return (signal / np.abs(signal).max() * .9).astype(float_type)


class aubio_tempo_fast_offbeat(TestCase):
    """ with fast_response, the beat tracker's comb chose between the beat
    and the off-beat of house, which scored within a percent of each other,
    and kept the off-beat once it locked; the beats are now where the beat
    phase wraps """

    samplerate, hop_size, win_s, bpm = 30000, 500, 4096, 128.

    def beats(self, signal, fast):
        o = tempo(METHOD, self.win_s, self.hop_size, self.samplerate)
        o.set_fast_response(fast)
        beats, wraps, prev = [], [], 0.
        for i in range(0, len(signal) - self.hop_size + 1, self.hop_size):
            beat = o(signal[i:i + self.hop_size])[0]
            phase = o.get_phase()
            end = (i + self.hop_size) / self.samplerate
            if beat:
                beats.append(end)
            if prev > 0 and phase > 0 and phase < prev - .5:
                wraps.append(end)
            prev = phase
        return np.array(beats), np.array(wraps)

    def test_on_the_kick(self):
        for lead in (0., .05, .1, .25):
            signal = house_groove(self.bpm, lead, self.samplerate)
            beats, _ = self.beats(signal, 1)
            beats = beats[beats >= 8.]
            error = (beats - lead) * self.bpm / 60.
            error -= np.floor(error + .5)
            on = np.mean(abs(error) < .15)
            assert len(beats) >= 20, (lead, len(beats))
            assert on >= .9, (lead, on)

    def test_beats_at_phase_wraps(self):
        signal = house_groove(self.bpm, .1, self.samplerate)
        beats, wraps = self.beats(signal, 1)
        assert len(beats) >= 30, len(beats)
        assert_equal(beats, wraps)


class aubio_tempo_silence_lock(TestCase):
    """ without fast_response, the phase the comb took at the one step its
    context-dependent model started on was kept, and which step that was
    depended on where the music fell on the 1.5 s step grid: digital silence
    before the music decided between the beat and the off-beat (#128) """

    def on_beat_share(self, signal, first_beat, bpm, samplerate=30000,
            hop_size=500, win_s=4096):
        o = tempo(METHOD, win_s, hop_size, samplerate)
        o.set_fast_response(0)
        on = beats = 0
        for i in range(len(signal) // hop_size):
            if o(signal[i * hop_size:(i + 1) * hop_size])[0]:
                at = (i + 1) * hop_size / samplerate
                if at < 8.:
                    continue
                beats += 1
                e = (at - first_beat) * bpm / 60.
                on += abs(e - np.floor(e + .5)) < .15
        return on, beats

    def test_house(self):
        samplerate = 30000
        groove = np.asarray(house_groove(128., 0., samplerate), dtype=float_type)
        for silence in (.5, 1.4):
            z = int(silence * samplerate)
            signal = np.r_[np.zeros(z, dtype=float_type), groove]
            on, beats = self.on_beat_share(signal, silence, 128.)
            assert beats >= 20 and on >= .9 * beats, (silence, on, beats)

    def test_drums(self):
        samplerate = 30000
        groove, beat_times = drum_groove(110., 0., samplerate)
        groove = np.asarray(groove, dtype=float_type)
        for silence in (0., .3):
            z = int(silence * samplerate)
            signal = np.r_[np.zeros(z, dtype=float_type), groove]
            on, beats = self.on_beat_share(signal, silence + beat_times[0],
                110.)
            assert beats >= 20 and on >= .9 * beats, (silence, on, beats)


class aubio_tempo_loud_hats(TestCase):
    """ four-to-the-floor whose off-beat open hi-hat is louder than the kick
    in the spectral flux, as in most Techno and House drops: the beat phase
    read the flux of every bin and sat on the hi-hat; three bands of the
    flux now choose between the beat and the off-beat, and the kick and the
    snare outvote the hi-hat """

    samplerate, hop_size, win_s, bpm = 30000, 500, 4096, 128.

    def run_lead(self, lead: float, fast: int,
            ) -> tuple[NDArray[np.floating], NDArray[np.floating]]:
        signal = house_groove(self.bpm, lead, self.samplerate, seconds=16.,
                hat=1.5)
        o = tempo(METHOD, self.win_s, self.hop_size, self.samplerate)
        o.set_fast_response(fast)
        errors, beats = [], []
        for i in range(0, len(signal) - self.hop_size + 1, self.hop_size):
            beat = o(signal[i:i + self.hop_size])[0]
            end = (i + self.hop_size) / self.samplerate
            if end < 8.:
                continue
            kick = (end - lead) * self.bpm / 60.
            error = o.get_phase() - (kick - np.floor(kick))
            errors.append(error - np.floor(error + .5))
            if beat:
                beats.append(kick - np.floor(kick + .5))
        return np.abs(errors), np.abs(beats)

    def test_phase_on_the_kick(self):
        for lead, fast in ((0., 0), (.1, 1)):
            errors, _ = self.run_lead(lead, fast)
            assert len(errors) >= 400, (lead, fast, len(errors))
            assert np.mean(errors < .1) >= .9, (lead, fast, errors.mean())

    def test_fast_beats_on_the_kick(self):
        _, beats = self.run_lead(.05, 1)
        assert len(beats) >= 14, len(beats)
        assert np.mean(beats < .15) >= .9, beats


def run_groove(signal: NDArray[np.floating], bpm: float, fast: int,
        samplerate: int = 30000, hop_size: int = 500, win_s: int = 4096,
        method: str | None = None, settled: float = 8.,
        ) -> tuple[NDArray[np.floating], NDArray[np.floating]]:
    """ a signal with its beats at whole multiples of 60 / bpm seconds, from
    `settled` seconds on: the distance of the beat phase from the beat at the end of each
    hop, in beats, and of the time of each reported beat, in seconds """
    o = tempo(method or METHOD, win_s, hop_size, samplerate)
    o.set_fast_response(fast)
    errors: list[float] = []
    beats: list[float] = []
    for i in range(0, len(signal) - hop_size + 1, hop_size):
        beat = o(signal[i:i + hop_size])[0]
        end = (i + hop_size) / samplerate
        if end < settled:
            continue
        on = end * bpm / 60.
        error = o.get_phase() - (on - np.floor(on))
        errors.append(error - np.floor(error + .5))
        if beat:
            at = o.get_last_s() * bpm / 60.
            beats.append((at - np.floor(at + .5)) * 60. / bpm)
    return np.abs(errors), np.abs(beats)


class aubio_tempo_kick_phase(TestCase):
    """ four-to-the-floor with a closed hi-hat on the sixteenth before each
    beat, louder than the kick in the spectral flux: the beat phase is the
    centre of everything that pulses at the beat period, and the hi-hat
    pulled it about 0.2 beat early, so that no beat was within 70 ms of a
    kick. While the band below 160Hz pulses steadily, the phase is now the
    kick's """

    samplerate, bpm = 30000, 128.

    def test_on_the_kick(self):
        signal = house_groove(self.bpm, 0., self.samplerate, seconds=16.,
                hat=.5, sixteenth=2.)
        for fast in (0, 1):
            errors, beats = run_groove(signal, self.bpm, fast,
                    self.samplerate)
            assert len(errors) >= 400, (fast, len(errors))
            assert np.mean(errors < .1) >= .9, (fast, np.median(errors))
            assert len(beats) >= 14, (fast, len(beats))
            assert np.mean(beats < .07) >= .9, (fast, beats)


def trance_groove(bpm, samplerate, seconds=16., hat=.5):
    """ a trance kick on every beat: a short click, then a body whose pitch
    falls from 350Hz to 50Hz at 20/s and rings with a decay of 2.5/s, so
    that its energy reaches the band below 160Hz tens of milliseconds after
    the click and stays there for most of the beat; an open hi-hat on every
    off-beat. Peak 0.9, as test-tempo-grooves.c makes it """
    n = int(seconds * samplerate)
    signal = np.zeros(n)
    period = 60. / bpm
    t = np.arange(int(.4 * samplerate)) / samplerate
    body = np.sin(2 * np.pi * np.cumsum(50 + 300 * np.exp(-t * 20))
            / samplerate) * np.exp(-t * 2.5) * np.minimum(1., t / .004)
    click_len = int(.006 * samplerate)
    click = lcg_noise(click_len, 5) \
        * np.exp(-np.arange(click_len) / samplerate * 600) * .15
    hat_len = int(.06 * samplerate)
    hihat = np.diff(lcg_noise(hat_len + 1, 7)) \
        * np.exp(-np.arange(hat_len) / samplerate * 70) * hat
    k = 0
    while k * period < seconds - .45:
        b = int(np.floor(k * period * samplerate + .5))
        o = int(np.floor((k + .5) * period * samplerate + .5))
        signal[b:b + len(body)] += body
        signal[b:b + click_len] += click
        signal[o:o + hat_len] += hihat
        k += 1
    signal += lcg_noise(n, 11) * 2e-3
    return (signal / np.max(np.abs(signal)) * .9).astype(float_type)


class aubio_tempo_kick_lag(TestCase):
    """ a trance kick: a click, then a falling pitch and a long sub-bass
    body. The band below 160Hz pulses steadily, but its phase, the centre of
    its flux, sat 0.17 beat after the click, and every beat came about 75 ms
    late. How far the low band lags the strongest pulse is now taken back """

    samplerate, bpm = 30000, 138.

    def test_on_the_kick(self):
        signal = trance_groove(self.bpm, self.samplerate)
        for fast in (0, 1):
            errors, beats = run_groove(signal, self.bpm, fast,
                    self.samplerate)
            assert len(errors) >= 400, (fast, len(errors))
            assert np.mean(errors < .1) >= .8, (fast, np.median(errors))
            assert len(beats) >= 16, (fast, len(beats))
            assert np.mean(beats < .07) >= .9, (fast, beats)


def rolling_groove(bpm, samplerate, seconds=16., hat=2.5, bass=3.):
    """ a kick on every beat, an open hi-hat on every off-beat, and a 55Hz
    bass note on the sixteenths after and before each beat; peak 0.9, as
    test-tempo-grooves.c makes it """
    n = int(seconds * samplerate)
    signal = np.zeros(n)
    period = 60. / bpm
    t = np.arange(int(.3 * samplerate)) / samplerate
    kick = np.sin(2 * np.pi * np.cumsum(50 + 110 * np.exp(-t * 35))
            / samplerate) * np.exp(-t * 9)
    hat_len = int(.06 * samplerate)
    hihat = np.diff(lcg_noise(hat_len + 1, 7)) \
        * np.exp(-np.arange(hat_len) / samplerate * 70) * hat
    t = np.arange(int(.2 * samplerate)) / samplerate
    note = np.sin(2 * np.pi * 55 * t) * np.minimum(t / .01, 1) \
        * np.exp(-t * 12) * bass
    k = 0
    while k * period < seconds - .3:
        b = int(np.floor(k * period * samplerate + .5))
        o = int(np.floor((k + .5) * period * samplerate + .5))
        signal[b:b + len(kick)] += kick[:n - b]
        if o + hat_len < n:
            signal[o:o + hat_len] += hihat
        for q in (1, 3):
            s = int(np.floor((k + q / 4.) * period * samplerate + .5))
            if s + len(note) < n:
                signal[s:s + len(note)] += note
        k += 1
    signal += lcg_noise(n, 11) * 2e-3
    return (signal / np.abs(signal).max() * .9).astype(float_type)


class aubio_tempo_rolling_bass(TestCase):
    """ four-to-the-floor with a loud off-beat hi-hat and a rolling bass on
    the sixteenths after and before each kick: the bass adds nothing at the
    beat period below 160Hz but makes that band pulse less regularly, the
    hi-hat outvoted the kick and the phase sat on the off-beat. The top band
    now counts half in the vote """

    samplerate, bpm = 30000, 128.

    def test_on_the_kick(self):
        signal = rolling_groove(self.bpm, self.samplerate)
        for fast in (0, 1):
            errors, beats = run_groove(signal, self.bpm, fast,
                    self.samplerate)
            assert len(errors) >= 400, (fast, len(errors))
            assert np.mean(errors < .1) >= .9, (fast, np.median(errors))
            assert len(beats) >= 14, (fast, len(beats))
            assert np.mean(beats < .07) >= .9, (fast, beats)


class aubio_tempo_bar(TestCase):
    """ the binding; tests/src/tempo/test-tempo-bar.c checks the downbeats """

    def test_defaults(self):
        o = tempo(METHOD, 4096, 500, 30000)
        assert_equal(o.get_bar_length(), 4)
        assert_equal(o.get_bar_beat(), 0)
        assert_equal(o.get_bar_position(), 0)
        assert_equal(o.get_bar_confidence(), 0)

    def test_set_bar_length(self):
        o = tempo(METHOD, 4096, 500, 30000)
        o.set_bar_length(3)
        assert_equal(o.get_bar_length(), 3)
        for bad in (1, 17):
            with self.assertRaises(ValueError):
                o.set_bar_length(bad)
        assert_equal(o.get_bar_length(), 3)

    def test_position_on_clicks(self):
        """ on each reported beat the position lies in [0, bar length) and
        its whole part is the bar beat """
        samplerate, hop = 30000, 500
        signal, _ = gapped_clicks(120., samplerate, 12., first=0.)
        o = tempo(METHOD, 4096, hop, samplerate)
        beats = 0
        for i in range(0, len(signal) - hop + 1, hop):
            if o(signal[i:i + hop])[0]:
                beats += 1
                pos = o.get_bar_position()
                assert 0 <= pos < 4, pos
                assert_equal(int(pos), o.get_bar_beat())
        assert beats >= 10, beats


def swing_groove(bpm, samplerate, seconds=16., swung=.7):
    """ a noise burst on every beat, and one at swung times its level on the
    swung eighth, two thirds of a beat on; peak 0.9, as
    test-tempo-grooves.c makes it """
    n = int(seconds * samplerate)
    signal = np.zeros(n)
    period = 60. / bpm
    length = int(.15 * samplerate)
    decay = np.exp(-np.arange(length) / samplerate * 18)
    on = lcg_noise(length, 3) * decay
    off = lcg_noise(length, 4) * decay * swung
    k = 0
    while (k + 1) * period < seconds - .3:
        b = int(np.floor(k * period * samplerate + .5))
        s = int(np.floor((k + 2. / 3.) * period * samplerate + .5))
        signal[b:b + length] += on[:n - b]
        signal[s:s + length] += off[:n - s]
        k += 1
    signal += lcg_noise(n, 11) * 2e-3
    return (signal / np.max(np.abs(signal)) * .9).astype(float_type)


class aubio_tempo_swing_phase(TestCase):
    """ no kick, a hit on every beat and a weaker one on the swung eighth
    before it: the beat phase was the centre of the two, 0.09 beat early,
    and the beats came about 90 ms before the hits on the beat. The phase is
    now the strongest pulse at the beat period near it. "default" reads this
    bare rhythm as 120 bpm for its first 9 to 13 s, "specflux" does not """

    samplerate, bpm = 30000, 80.

    def check(self, method: str, settled: float) -> None:
        signal = swing_groove(self.bpm, self.samplerate, settled + 8.)
        for fast in (0, 1):
            errors, beats = run_groove(signal, self.bpm, fast,
                    self.samplerate, method=method, settled=settled)
            assert len(errors) >= 400, (fast, len(errors))
            assert np.mean(errors < .05) >= .9, (fast, np.median(errors))
            assert len(beats) >= 9, (fast, len(beats))
            assert np.mean(beats < .05) >= .9, (fast, beats)

    def test_specflux_from_8_s(self) -> None:
        self.check("specflux", 8.)

    def test_default_from_14_s(self) -> None:
        self.check("default", 14.)

def advanced_runs(signal, advance, samplerate=30000, hop_size=500,
        win_s=4096):
    """ the same signal through a tempo with no phase advance and one with
    advance ms: per hop, the beat, the phase, the period, the bar position,
    the last beat's time and the bpm of each """
    out = []
    for ms in (0., advance):
        o = tempo(METHOD, win_s, hop_size, samplerate)
        o.set_phase_advance_ms(ms)
        rows = []
        for i in range(0, len(signal) - hop_size + 1, hop_size):
            beat = o(signal[i:i + hop_size])[0]
            at = (i + (beat - 1) * hop_size) / samplerate if beat else 0.
            rows.append((at, o.get_phase(), o.get_period_s(),
                o.get_bar_position(), o.get_last_s() if beat else 0.,
                o.get_bpm()))
        out.append(np.array(rows))
    return out


class aubio_tempo_phase_advance(TestCase):
    """ the phase advance moves the phase, the pulse, the bar position and
    the beats earlier by a time, for an output path that takes that long;
    the tracker itself is untouched """

    def test_default_and_range(self):
        o = tempo(METHOD, 4096, 500, 30000)
        assert_equal(o.get_phase_advance_ms(), 0)
        o.set_phase_advance_ms(26)
        assert_almost_equal(o.get_phase_advance_s(), .026)
        for bad in (-1., 201., float('nan')):
            with self.assertRaises(ValueError):
                o.set_phase_advance_ms(bad)
        assert_almost_equal(o.get_phase_advance_ms(), 26, decimal=4)
        o.set_phase_advance_ms(200)

    def test_zero_is_no_advance(self):
        signal = click_sections([(120., 12.)], 30000)
        o, p = tempo(METHOD, 4096, 500, 30000), \
            tempo(METHOD, 4096, 500, 30000)
        p.set_phase_advance_ms(0)
        for i in range(0, len(signal) - 500 + 1, 500):
            assert_equal(o(signal[i:i + 500]), p(signal[i:i + 500]))
            assert_equal(o.get_phase(), p.get_phase())
            assert_equal(o.get_bar_position(), p.get_bar_position())

    def check(self, signal, advance, end):
        a, b = advanced_runs(signal, advance)
        shift = advance / 1000. / np.where(a[:, 2] > 0, a[:, 2], 1.)
        has = a[:, 1] > 0
        # the phase, and the bar position, moved by the advance in beats
        d = b[:, 1] - a[:, 1] - shift
        d -= np.round(d)
        assert np.abs(d[has]).max() < 1e-4, np.abs(d[has]).max()
        d = b[:, 3] - a[:, 3] - shift
        d = (d + 2.) % 4. - 2.
        assert np.abs(d[has]).max() < 1e-4, np.abs(d[has]).max()
        # the tracker's own tempo did not move. A first one found in the
        # silence between two clicks is told with the next beat, so earlier
        both = (a[:, 5] > 0) & (b[:, 5] > 0)
        for bpm in (a[:, 5], b[:, 5]):
            assert np.count_nonzero(both) >= np.count_nonzero(bpm) - 5
        assert both.any()
        assert_equal(a[both, 5], b[both, 5])
        # the same beats, each the advance earlier, within a hop, and the
        # time of the beat itself unchanged; the last second is left out,
        # where an advanced beat can come before the signal ends and its
        # beat after, and so are the first two, as the first beat can be
        # just past when its phase is found
        ta, tb = a[a[:, 0] > 2.], b[b[:, 0] > 2. - advance / 1000.]
        ta = ta[ta[:, 0] < end - 1.]
        tb = tb[tb[:, 0] < end - 1. - advance / 1000.]
        assert_equal(len(ta), len(tb))
        early = ta[:, 0] - tb[:, 0]
        hop = 500 / 30000.
        # where the tracker's phase jumps (here, where the period does)
        # both beats come on the same hop, as early as it can be
        assert np.all((early > -1e-6) & (early < advance / 1000. + hop)), \
            early
        assert np.mean(np.abs(early - advance / 1000.) < hop) > .95, early
        late = np.abs(ta[:, 4] - tb[:, 4])
        assert np.all(late < advance / 1000. + hop), late
        assert np.mean(late < hop) > .95, late
        # never two beats within half a period
        assert np.all(np.diff(tb[:, 0]) > .5 * np.median(a[has, 2]))

    def test_clicks(self):
        for advance in (15., 26., 40.):
            self.check(click_sections([(120., 15.)], 30000), advance, 15.)

    def test_tempo_change(self):
        self.check(click_sections([(100., 20.), (140., 20.)], 30000), 26.,
                40.)

    def test_fills(self):
        """ #126's hold through fills runs on the tracker's phase """
        signal, _ = drum_groove(110., 0., 30000, seconds=30.)
        self.check(signal.astype(float_type), 26., 30.)

    def test_loud_hats(self):
        """ the bands' vote and the kick decide on the tracker's phase """
        self.check(house_groove(128., 0., 30000, seconds=20., hat=1.5),
                26., 20.)

    def test_after_silence(self):
        signal = click_sections([(120., 12.)], 30000)
        gap = np.zeros(6 * 30000, dtype=float_type)
        self.check(np.concatenate([signal, gap, signal]), 26., 30.)


class with_specflux(TestCase):
    """ the tests of the class beside it, on the method "specflux" """

    def setUp(self) -> None:
        patch = mock.patch(f"{__name__}.METHOD", "specflux")
        patch.start()
        self.addCleanup(patch.stop)


class aubio_tempo_samplerates_specflux(with_specflux, aubio_tempo_samplerates):
    pass


class aubio_tempo_confidence_specflux(with_specflux, aubio_tempo_confidence):
    pass


class aubio_tempo_silence_specflux(with_specflux, aubio_tempo_silence):
    pass


class aubio_tempo_hold_specflux(with_specflux, aubio_tempo_hold):
    pass


class aubio_tempo_silence_gate_specflux(with_specflux, aubio_tempo_silence_gate):
    pass


class aubio_tempo_phase_specflux(with_specflux, aubio_tempo_phase):
    pass


class aubio_tempo_change_specflux(with_specflux, aubio_tempo_change):
    pass


class aubio_tempo_phase_fills_specflux(with_specflux, aubio_tempo_phase_fills):
    pass


class aubio_tempo_fast_offbeat_specflux(with_specflux, aubio_tempo_fast_offbeat):
    pass


class aubio_tempo_silence_lock_specflux(with_specflux, aubio_tempo_silence_lock):
    pass


class aubio_tempo_loud_hats_specflux(with_specflux, aubio_tempo_loud_hats):
    pass


class aubio_tempo_kick_phase_specflux(with_specflux, aubio_tempo_kick_phase):
    pass


class aubio_tempo_kick_lag_specflux(with_specflux, aubio_tempo_kick_lag):
    pass


class aubio_tempo_rolling_bass_specflux(with_specflux, aubio_tempo_rolling_bass):
    pass


class aubio_tempo_bar_specflux(with_specflux, aubio_tempo_bar):
    pass


class aubio_tempo_phase_advance_specflux(with_specflux, aubio_tempo_phase_advance):
    pass


if __name__ == '__main__':
    main()
