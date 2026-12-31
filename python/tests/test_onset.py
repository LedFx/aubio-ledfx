#! /usr/bin/env python

from numpy.testing import TestCase, assert_equal, assert_almost_equal
import numpy as np
import numpy.typing as npt
from aubio import onset, fvec, float_type

class aubio_onset_default(TestCase):

    def test_members(self):
        o = onset()
        assert_equal ([o.buf_size, o.hop_size, o.method, o.samplerate],
            [1024,512,'default',44100])

class aubio_onset_params(TestCase):

    samplerate = 44100

    def setUp(self):
        self.o = onset(samplerate = self.samplerate)

    def test_get_delay(self):
        self.assertGreater(self.o.get_delay(), 0)

    def test_get_delay_s(self):
        self.assertGreater(self.o.get_delay_s(), 0.)

    def test_get_delay_ms(self):
        self.assertGreater(self.o.get_delay_ms(), 0.)

    def test_get_minioi(self):
        self.assertGreater(self.o.get_minioi(), 0)

    def test_get_minioi_s(self):
        self.assertGreater(self.o.get_minioi_s(), 0.)

    def test_get_minioi_ms(self):
        self.assertGreater(self.o.get_minioi_ms(), 0.)

    def test_get_threshold(self):
        self.assertGreater(self.o.get_threshold(), 0.)

    def test_set_delay(self):
        val = 256
        self.o.set_delay(val)
        assert_equal (self.o.get_delay(), val)

    def test_set_delay_s(self):
        val = .05
        self.o.set_delay_s(val)
        assert_almost_equal (self.o.get_delay_s(), val)

    def test_set_delay_ms(self):
        val = 50.
        self.o.set_delay_ms(val)
        assert_almost_equal (self.o.get_delay_ms(), val)

    def test_set_minioi(self):
        val = 200
        self.o.set_minioi(val)
        assert_equal (self.o.get_minioi(), val)

    def test_set_minioi_s(self):
        val = 0.04
        self.o.set_minioi_s(val)
        assert_almost_equal (self.o.get_minioi_s(), val)

    def test_set_minioi_ms(self):
        val = 40.
        self.o.set_minioi_ms(val)
        assert_almost_equal (self.o.get_minioi_ms(), val)

    def test_set_threshold(self):
        val = 0.2
        self.o.set_threshold(val)
        assert_almost_equal (self.o.get_threshold(), val)

class aubio_onset_96000(aubio_onset_params):
    samplerate = 96000

class aubio_onset_32000(aubio_onset_params):
    samplerate = 32000

class aubio_onset_8000(aubio_onset_params):
    samplerate = 8000

class aubio_onset_coverate(TestCase):
    # extra tests to execute the C routines and improve coverage

    def test_all_methods(self):
        for method in ['default', 'energy', 'hfc', 'complexdomain', 'complex',
                'phase', 'wphase', 'mkl', 'kl', 'specflux', 'specdiff',
                'superflux', 'old_default']:
            o = onset(method=method, buf_size=512, hop_size=256)
            o(fvec(256))

    def test_get_methods(self):
        o = onset(method='default', buf_size=512, hop_size=256)

        assert o.get_silence() == -70
        o.set_silence(-20)
        assert_almost_equal(o.get_silence(), -20)

        assert o.get_compression() == 1
        o.set_compression(.99)
        assert_almost_equal(o.get_compression(), .99)

        assert o.get_awhitening() == 0
        o.set_awhitening(1)
        assert o.get_awhitening() == 1

        o.get_last()
        o.get_last_ms()
        o.get_last_s()
        o.get_descriptor()
        o.get_thresholded_descriptor()

    def test_refused_compression(self):
        o = onset(method='default', buf_size=512, hop_size=256)
        for value in (float('inf'), float('nan')):
            with self.assertRaises(ValueError):
                o.set_compression(value)
            assert o.get_compression() == 1


class aubio_onset_low_latency(TestCase):

    def test_superflux_defaults(self):
        o = onset('superflux', 2048, 512, 44100)
        assert_equal(o.get_low_latency(), 1)
        assert_almost_equal(o.get_threshold(), 0.04)
        assert_equal(o.get_delay(), 2048 // 4)
        assert_equal(o.get_compression(), 0)
        assert_equal(o.get_awhitening(), 0)

    def test_set_low_latency(self):
        o = onset('hfc', 2048, 512, 44100)
        assert_equal(o.get_low_latency(), 1)
        assert_almost_equal(o.get_threshold(), 0.1)
        assert_equal(o.get_delay(), 2048 // 4)
        o.set_low_latency(0)
        assert_equal(o.get_low_latency(), 0)
        assert_almost_equal(o.get_threshold(), 0.058)
        assert_equal(o.get_delay(), int(4.3 * 512))
        o.set_low_latency(1)
        assert_equal(o.get_low_latency(), 1)
        assert_almost_equal(o.get_threshold(), 0.1)
        assert_equal(o.get_delay(), 2048 // 4)

    def test_default_picker_by_method(self):
        on = ('default', 'hfc', 'complex', 'phase', 'specdiff', 'kl', 'mkl',
              'specflux', 'superflux', 'wphase')
        for method in on + ('energy',):
            o = onset(method, 1024, 512, 44100)
            assert_equal(o.get_low_latency(), int(method in on), method)

    def test_threshold_by_window(self):
        # each method has a threshold for windows of 1024, 2048 and 4096;
        # other windows use the nearest one
        cases = [('hfc', 1024, .15), ('hfc', 2048, .1), ('hfc', 4096, .07),
                 ('hfc', 256, .15), ('hfc', 512, .15), ('hfc', 8192, .07),
                 ('specflux', 1024, .3), ('complex', 2048, .08), ('kl', 2048, .15),
                 ('superflux', 2048, .04), ('superflux', 4096, .2),
                 ('wphase', 1024, .1), ('wphase', 2048, .1), ('wphase', 4096, .08),
                 ('energy', 1024, .6)]
        for method, win, threshold in cases:
            o = onset(method, win, 256, 44100)
            o.set_low_latency(1)
            assert_almost_equal(o.get_threshold(), threshold,
                                err_msg=f"{method} at {win}")
            assert_equal(o.get_delay(), win // 4)

    def test_bursts_on_their_own_hop(self):
        # a noise burst every 16 hops: superflux and hfc report each on its
        # hop, hfc with the default picker three hops later
        hop, period = 512, 16
        rng = np.random.default_rng(1)
        lates = {}
        for method in ('superflux', 'hfc', 'hfc-default-picker'):
            o = onset(method.split('-')[0], 2048, hop, 44100)
            if method.endswith('picker'):
                o.set_low_latency(0)
            late = []
            for i in range(period * 20):
                x = (4e-3 * (rng.random(hop) - .5)).astype(float_type)
                if i % period == 0:
                    x[100:] += (rng.random(hop - 100) - .5) \
                        * np.exp(-np.arange(hop - 100) / 60.)
                if o(x)[0] and i >= period:
                    late.append(i % period)
            lates[method] = late
        for method in ('superflux', 'hfc'):
            assert_equal(len(lates[method]), 19)
            assert_equal(set(lates[method]), {0})
        assert_equal(len(lates['hfc-default-picker']), 19)
        assert min(lates['hfc-default-picker']) >= 2


class aubio_onset_after_pop(TestCase):
    """one spike 10 to 30 dB louder than the music used to hide the onsets
    after it from the low-latency picker for seconds"""

    samplerate, hop, win = 30000, 500, 1024

    def bursts(self, pop: float) -> npt.NDArray[np.floating]:
        """24 decaying noise bursts, one every 0.4 s, and a spike of 20 ms
        pop dB louder after the 8th"""
        rng = np.random.RandomState(1)
        n = 24 * 12000
        t = (np.arange(n) % 12000) / self.samplerate
        x = (1e-4 + .02 * np.exp(-t / .01)) * rng.uniform(-1, 1, n)
        if pop:
            i = 8 * 12000 + 5000
            x[i:i + 600] = .02 * 10 ** (pop / 20.) * rng.uniform(-1, 1, 600)
        return x.astype(float_type)

    def found(self, method: str, x: npt.NDArray[np.floating]) -> list[int]:
        """the bursts from 1 s after the spike that have an onset"""
        o = onset(method, self.win, self.hop, self.samplerate)
        hops = [i for i in range(len(x) // self.hop)
                if o(x[i * self.hop:(i + 1) * self.hop])[0] > 0]
        return [b for b in range(12, 24) if {b * 24, b * 24 + 1} & set(hops)]

    def test_onsets_come_back(self) -> None:
        for method in ['default', 'complex', 'specdiff', 'kl', 'mkl', 'specflux', 'wphase']:
            clean = self.found(method, self.bursts(0))
            assert_equal(len(clean), 12, method)
            for pop in (10, 20, 30):
                got = self.found(method, self.bursts(pop))
                assert len(got) >= 11, (method, pop, got)

    def test_onsets_come_back_after_louder_music(self) -> None:
        """a drop of 30 or 40 dB used to hide them for many seconds"""
        for method in ['default', 'hfc', 'wphase']:
            for drop in (20, 30, 40):
                x = self.bursts(0)
                x[:9 * 12000] *= 10 ** (drop / 20.)
                assert len(self.found(method, x)) == 12, (method, drop)

    def test_quiet_song_after_a_loud_one(self) -> None:
        """30 dB quieter, and no reset between them: kl could miss it for 10 s"""
        rng = np.random.RandomState(1)
        t = np.arange(20 * self.samplerate) / self.samplerate
        level = np.where(t < 8, .5, .5 * 10 ** -1.5)
        x = (level * np.exp(-(t % .4) / .01) + 3e-5) * rng.uniform(-1, 1, len(t))
        o = onset('kl', self.win, self.hop, self.samplerate)
        hops = [i for i, hop in enumerate(x.astype(float_type).reshape(-1, self.hop))
                if o(hop)[0] > 0]
        # from 2 s after the drop on
        assert len({i // 24 for i in hops if i >= 25 * 24 and i % 24 <= 1}) == 25


class aubio_onset_digital_silence(TestCase):
    """ the silence gate tested only the hop where the peak picker confirms
    the peak, some hops after the hit: hits followed by digital silence were
    dropped (#120) """

    samplerate, win_s, hop_s = 30000, 4096, 500

    def clicks(self, n=64, bpm=128.):
        sr = self.samplerate
        period = 60. / bpm
        x = np.zeros(int(sr * (n * period + 1)), dtype=float_type)
        t = np.arange(int(.015 * sr)) / sr
        click = .7 * np.sin(2 * np.pi * 1000 * t) * np.exp(-t / .01)
        starts = [int(round((1 + k * period) * sr)) for k in range(n)]
        for s in starts:
            x[s:s + len(click)] = click
        return x, starts

    def found(self, x, starts, method='hfc', low_latency=None):
        o = onset(method, self.win_s, self.hop_s, self.samplerate)
        if low_latency is not None:
            o.set_low_latency(low_latency)
        last = []
        hop = self.hop_s
        for i in range(len(x) // hop):
            if o(x[i * hop:(i + 1) * hop])[0]:
                last.append(o.get_last())
        tol = .05 * self.samplerate
        return sum(any(abs(f - s) < tol for f in last) for s in starts), last

    def test_clicks_over_zeros(self):
        x, starts = self.clicks()
        for low_latency in (0, 1):
            hits, last = self.found(x, starts, low_latency=low_latency)
            assert_equal(hits, len(starts))
            assert_equal(len(last), len(starts))

    def test_quiet_noise_floor_unchanged(self):
        # with a noise floor above the silence threshold, no hop is silent
        x, starts = self.clicks()
        x = x + np.random.default_rng(0).normal(0, 1e-3, len(x)) \
            .astype(float_type)
        hits, _ = self.found(x, starts)
        assert_equal(hits, len(starts))

    def test_silence_still_gated(self):
        # a peak in a silence longer than the window is still dropped
        o = onset('hfc', self.win_s, self.hop_s, self.samplerate)
        hop = self.hop_s
        for i in range(20):
            o(np.zeros(hop, dtype=float_type))
        for i in range(40):
            x = np.zeros(hop, dtype=float_type)
            if i % 8 == 0:
                x[:50] = 1e-5
            assert_equal(o(x)[0], 0)


class aubio_onset_close_together(TestCase):
    """What the peak picker takes for one onset and what for two"""

    def reports(self, x: np.ndarray, method: str, buf_size: int,
                hop_size: int, samplerate: int) -> list[float]:
        o = onset(method, buf_size, hop_size, samplerate)
        x = x.astype(float_type)
        return [i * hop_size / samplerate
                for i in range(len(x) // hop_size)
                if o(x[i * hop_size:(i + 1) * hop_size])[0]]

    def test_weaker_hit_after_a_hit(self):
        # each hit 80 ms after one three times as loud: the mean of the last
        # 100 ms held the first and hid the second
        for samplerate, hop_size in ((44100, 512), (30000, 500)):
            rng = np.random.default_rng(0)
            x = np.zeros(samplerate * 4)
            starts = []
            for beat in np.arange(.5, 3.6, .5):
                for t, level in ((beat, .5), (beat + .08, .175)):
                    n = len(x) - int(t * samplerate)
                    decay = np.exp(-np.arange(n) / samplerate / .02)
                    x[-n:] += level * decay * rng.standard_normal(n)
                    starts.append(t)
            found = self.reports(x, 'hfc', 1024, hop_size, samplerate)
            assert_equal(len(found), len(starts))
            assert max(abs(f - s) for f, s in zip(found, starts)) < .05

    def test_beating_chord_once(self):
        # two of the three tones beat, 13 times a second: with a long window,
        # complex reported four of the five chords twice
        samplerate = 30000
        t = np.arange(samplerate * 6) / samplerate
        x = np.zeros(len(t))
        for start in np.arange(.5, 5, 1.):
            u = t[t >= start] - start
            chord = sum(np.sin(2 * np.pi * f * u) for f in (220, 233, 440))
            x[t >= start] += .2 * np.exp(-u / .25) * chord
        found = self.reports(x, 'complex', 4096, 500, samplerate)
        assert_equal(np.floor(found), np.arange(5))


if __name__ == '__main__':
    from unittest import main
    main()
