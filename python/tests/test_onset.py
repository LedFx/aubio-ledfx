#! /usr/bin/env python

from numpy.testing import TestCase, assert_equal, assert_almost_equal
import numpy as np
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
        assert_equal(o.get_low_latency(), 0)
        o.set_low_latency(1)
        assert_equal(o.get_low_latency(), 1)
        assert_almost_equal(o.get_threshold(), 0.06)
        assert_equal(o.get_delay(), 2048 // 4)
        o.set_low_latency(0)
        assert_equal(o.get_low_latency(), 0)
        assert_almost_equal(o.get_threshold(), 0.058)
        assert_equal(o.get_delay(), int(4.3 * 512))

    def test_bursts_on_their_own_hop(self):
        # a noise burst every 16 hops: superflux reports each on its hop,
        # hfc with the default picker three hops later
        hop, period = 512, 16
        rng = np.random.default_rng(1)
        lates = {}
        for method in ('superflux', 'hfc'):
            o = onset(method, 2048, hop, 44100)
            late = []
            for i in range(period * 20):
                x = (4e-3 * (rng.random(hop) - .5)).astype(float_type)
                if i % period == 0:
                    x[100:] += (rng.random(hop - 100) - .5) \
                        * np.exp(-np.arange(hop - 100) / 60.)
                if o(x)[0] and i >= period:
                    late.append(i % period)
            lates[method] = late
        assert_equal(len(lates['superflux']), 19)
        assert_equal(set(lates['superflux']), {0})
        assert_equal(len(lates['hfc']), 19)
        assert min(lates['hfc']) >= 2


if __name__ == '__main__':
    from unittest import main
    main()
