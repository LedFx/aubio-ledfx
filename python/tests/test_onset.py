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
              'specflux', 'superflux')
        for method in on + ('energy', 'wphase'):
            o = onset(method, 1024, 512, 44100)
            assert_equal(o.get_low_latency(), int(method in on), method)

    def test_threshold_by_window(self):
        # each method has a threshold for windows of 1024, 2048 and 4096;
        # other windows use the nearest one
        cases = [('hfc', 1024, .15), ('hfc', 2048, .1), ('hfc', 4096, .12),
                 ('hfc', 256, .15), ('hfc', 512, .15), ('hfc', 8192, .12),
                 ('specflux', 1024, .3), ('complex', 2048, .08),
                 ('superflux', 2048, .04), ('superflux', 4096, .2),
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
        for method in ['default', 'complex', 'specdiff', 'kl', 'mkl', 'specflux']:
            clean = self.found(method, self.bursts(0))
            assert_equal(len(clean), 12, method)
            for pop in (10, 20, 30):
                got = self.found(method, self.bursts(pop))
                assert len(got) >= 11, (method, pop, got)


class aubio_onset_after_drop(TestCase):
    """music that gets 15 to 40 dB quieter at once used to lose its onsets for
    up to 20 s: the low-latency picker still measured them against the louder
    ones before (LedFx/LedFx#3402)"""

    seconds, drop_at, period = 14, 6, .25

    def bursts(self, samplerate: int, gain_db: float,
               floor: float = 1e-4) -> npt.NDArray[np.floating]:
        """a decaying noise burst every 0.25 s, gain_db louder from drop_at
        on, over a floor that stays as it is"""
        rng = np.random.RandomState(1)
        t = np.arange(self.seconds * samplerate) / samplerate
        gain = np.where(t < self.drop_at, 1., 10 ** (gain_db / 20.))
        x = .5 * gain * np.exp(-(t % self.period) / .01) + floor
        return (x * rng.uniform(-1, 1, len(t))).astype(float_type)

    def onsets(self, method: str, samplerate: int, hop: int,
               x: npt.NDArray[np.floating]) -> npt.NDArray[np.floating]:
        """the times of the hops with an onset, from their start"""
        o = onset(method, 1024, hop, samplerate)
        return np.array([i * hop / samplerate for i in range(len(x) // hop)
                         if o(x[i * hop:(i + 1) * hop])[0] > 0])

    def test_onsets_come_back(self) -> None:
        for samplerate, hop in [(30000, 500), (44100, 735), (48000, 800)]:
            for method in ['default', 'complex', 'mkl', 'specflux']:
                for drop in [-15, -18, -20, -25, -30, -40]:
                    x = self.bursts(samplerate, drop, 1e-5)
                    at = self.onsets(method, samplerate, hop, x)
                    within = 2.5 if drop < -30 else 1.5
                    late = [s for s in np.arange(self.drop_at + within,
                                                 self.seconds, self.period)
                            if not np.any((at > s - hop / samplerate)
                                          & (at < s + .05))]
                    assert_equal(late, [], (samplerate, method, drop))

    def test_noise_after_music_has_no_onsets(self) -> None:
        for method in ['default', 'complex', 'mkl', 'specflux']:
            for floor in [1e-2, 1e-3]:
                x = self.bursts(30000, -200, floor)
                at = self.onsets(method, 30000, 500, x)
                assert_equal(at[at > self.drop_at + .1], [], (method, floor))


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


if __name__ == '__main__':
    from unittest import main
    main()
