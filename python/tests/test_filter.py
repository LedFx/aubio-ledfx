#! /usr/bin/env python

import numpy as np
from numpy.testing import TestCase, assert_equal, assert_almost_equal
from aubio import fvec, digital_filter
from utils import array_from_text_file

class aubio_filter_test_case(TestCase):

    def test_members(self):
        f = digital_filter()
        assert_equal (f.order, 7)
        f = digital_filter(5)
        assert_equal (f.order, 5)
        f(fvec())

    def test_cweighting_error(self):
        f = digital_filter (2)
        self.assertRaises ( ValueError, f.set_c_weighting, 44100 )
        f = digital_filter (8)
        self.assertRaises ( ValueError, f.set_c_weighting, 44100 )
        f = digital_filter (5)
        self.assertRaises ( ValueError, f.set_c_weighting, 0 )
        f = digital_filter (7)
        self.assertRaises ( ValueError, f.set_a_weighting, 0 )
        f = digital_filter (5)
        self.assertRaises ( ValueError, f.set_a_weighting, 192000 )

    def test_c_weighting(self):
        expected = array_from_text_file('c_weighting_test_simple.expected')
        f = digital_filter(5)
        f.set_c_weighting(44100)
        v = fvec(32)
        v[12] = .5
        u = f(v)
        assert_almost_equal (expected[1], u)

    def test_c_weighting_8000(self):
        expected = array_from_text_file('c_weighting_test_simple_8000.expected')
        f = digital_filter(5)
        f.set_c_weighting(8000)
        v = fvec(32)
        v[12] = .5
        u = f(v)
        assert_almost_equal (expected[1], u)

    def test_a_weighting(self):
        expected = array_from_text_file('a_weighting_test_simple.expected')
        f = digital_filter(7)
        f.set_a_weighting(44100)
        v = fvec(32)
        v[12] = .5
        u = f(v)
        assert_almost_equal (expected[1], u)

    def test_a_weighting_parted(self):
        expected = array_from_text_file('a_weighting_test_simple.expected')
        f = digital_filter(7)
        f.set_a_weighting(44100)
        v = fvec(16)
        v[12] = .5
        u = f(v)
        assert_almost_equal (expected[1][:16], u)
        # one more time
        v = fvec(16)
        u = f(v)
        assert_almost_equal (expected[1][16:], u)

    def test_set_biquad(self):
        f = digital_filter(3)
        f.set_biquad(0., 0., 0, 0., 0.)

    def test_set_biquad_wrong_order(self):
        f = digital_filter(4)
        with self.assertRaises(ValueError):
            f.set_biquad(0., 0., 0, 0., 0.)

    def test_any_samplerate(self):
        # the weightings are designed for the samplerate, not looked up
        rates = [4000, 8000, 11025, 16000, 22050, 24000, 30000, 32000,
                44100, 48000, 88200, 96000, 192000, 193000]
        f = digital_filter(7)
        for sr in rates:
            f.set_a_weighting(sr)
        f = digital_filter(5)
        for sr in rates:
            f.set_c_weighting(sr)

    def test_read_back(self):
        f = digital_filter(3)
        assert_equal(f.get_feedforward(), [1, 0, 0])
        assert_equal(f.get_feedback(), [1, 0, 0])
        assert_equal(f.get_samplerate(), 0)
        f.set_biquad(.1, .2, .3, -.4, .05)
        # exact: they are doubles in every build
        assert_equal(f.get_feedforward(), [.1, .2, .3])
        assert_equal(f.get_feedback(), [1, -.4, .05])
        f.get_feedback()[:] = 0  # an array of its own
        assert_equal(f.get_feedback(), [1, -.4, .05])

    def test_read_back_weighting(self):
        for order, set_weighting in ((7, "set_a_weighting"), (5, "set_c_weighting")):
            f = digital_filter(order)
            getattr(f, set_weighting)(48000)
            assert_equal(f.get_samplerate(), 48000)
            b, a = f.get_feedforward(), f.get_feedback()
            assert b.dtype == a.dtype == np.float64
            assert b.shape == a.shape == (order,)
            # the equation of the docstring
            x = np.random.default_rng(1).uniform(-1, 1, 200)
            y = np.zeros(len(x) + order)
            x = np.concatenate((np.zeros(order), x))
            for n in range(order, len(x)):
                y[n] = b @ x[n - order + 1:n + 1][::-1]
                y[n] -= a[1:] @ y[n - order + 1:n][::-1]
            assert_almost_equal(f(fvec(x[order:])), y[order:], decimal=5)

class aubio_filter_wrong_params(TestCase):

    def test_negative_order(self):
        with self.assertRaises(ValueError):
            digital_filter(-1)

if __name__ == '__main__':
    from unittest import main
    main()
