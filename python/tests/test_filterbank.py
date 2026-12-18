#! /usr/bin/env python

import numpy as np
from numpy.testing import TestCase, assert_equal, assert_almost_equal
from numpy.testing import assert_allclose

from aubio import cvec, filterbank, float_type
from utils import array_from_text_file

class aubio_filterbank_test_case(TestCase):

    def test_members(self):
        f = filterbank(40, 512)
        assert_equal ([f.n_filters, f.win_s], [40, 512])

    def test_set_coeffs(self):
        f = filterbank(40, 512)
        r = np.random.random([40, int(512 / 2) + 1]).astype(float_type)
        f.set_coeffs(r)
        assert_equal (r, f.get_coeffs())

    def test_phase(self):
        f = filterbank(40, 512)
        c = cvec(512)
        c.phas[:] = np.pi
        assert_equal( f(c), 0);

    def test_norm(self):
        f = filterbank(40, 512)
        c = cvec(512)
        c.norm[:] = 1
        assert_equal( f(c), 0);

    def test_random_norm(self):
        f = filterbank(40, 512)
        c = cvec(512)
        c.norm[:] = np.random.random((int(512 / 2) + 1,)).astype(float_type)
        assert_equal( f(c), 0)

    def test_random_coeffs(self):
        win_s = 128
        f = filterbank(40, win_s)
        c = cvec(win_s)
        r = np.random.random([40, int(win_s / 2) + 1]).astype(float_type)
        r /= r.sum()
        f.set_coeffs(r)
        c.norm[:] = np.random.random((int(win_s / 2) + 1,)).astype(float_type)
        assert_equal ( f(c) < 1., True )
        assert_equal ( f(c) > 0., True )

    def test_mfcc_coeffs(self):
        f = filterbank(40, 512)
        c = cvec(512)
        f.set_mel_coeffs_slaney(44100)
        c.norm[:] = np.random.random((int(512 / 2) + 1,)).astype(float_type)
        assert_equal ( f(c) < 1., True )
        assert_equal ( f(c) > 0., True )

    def test_mfcc_coeffs_16000(self):
        expected = array_from_text_file('filterbank_mfcc_16000_512.expected')
        f = filterbank(40, 512)
        f.set_mel_coeffs_slaney(16000)
        assert_almost_equal ( expected, f.get_coeffs() )

    def test_mfcc_coeffs_get_coeffs(self):
        f = filterbank(40, 512)
        coeffs = f.get_coeffs()
        self.assertIsInstance(coeffs, np.ndarray)
        assert_equal (coeffs, 0)
        assert_equal (np.shape(coeffs), (40, 512 / 2 + 1))

class aubio_filterbank_spans(TestCase):
    """The filterbank multiplies each filter's span of nonzero coefficients
    only. Its output must match every coefficient times every bin after each
    way the coefficients change. vDSP (macOS) sums in its own order, so the
    comparison allows float32 rounding."""

    win_s = 512
    n_bins = 257

    def setUp(self):
        self.rng = np.random.default_rng(42)

    def check(self, f, coeffs=None):
        if coeffs is None:
            coeffs = f.get_coeffs()
        for _ in range(4):
            c = cvec(self.win_s)
            c.norm[:] = self.rng.random(self.n_bins).astype(float_type)
            expected = coeffs.astype(np.float64) @ c.norm.astype(np.float64)
            assert_allclose(f(c), expected, rtol=1e-5, atol=1e-7)

    def narrow(self, n_filters, width):
        coeffs = np.zeros((n_filters, self.n_bins), dtype=float_type)
        for k in range(n_filters):
            start = 3 + 11 * k
            coeffs[k, start:start + width] = self.rng.random(width)
        return coeffs

    def test_set_coeffs_refreshes_spans(self):
        f = filterbank(8, self.win_s)
        narrow = self.narrow(8, 2)
        f.set_coeffs(narrow)
        self.check(f, narrow)
        wider = self.rng.random((8, self.n_bins)).astype(float_type)
        f.set_coeffs(wider)
        self.check(f, wider)
        f.set_coeffs(narrow)
        self.check(f, narrow)

    def test_band_setters_refresh_spans(self):
        f = filterbank(8, self.win_s)
        dense = self.rng.random((8, self.n_bins)).astype(float_type)
        freqs = np.linspace(100, 1500, 10).astype(float_type)
        setters = [
            lambda: f.set_triangle_bands(freqs, 16000),
            lambda: f.set_mel_coeffs(16000, 0, 8000),
            lambda: f.set_mel_coeffs_htk(16000, 200, 3000),
        ]
        for setter in setters:
            f.set_coeffs(dense)
            self.check(f, dense)
            setter()
            self.check(f)
        slaney = filterbank(40, self.win_s)
        slaney.set_coeffs(self.rng.random((40, self.n_bins)).astype(float_type))
        slaney.set_mel_coeffs_slaney(16000)
        self.check(slaney)

    def test_get_coeffs_returns_a_copy(self):
        f = filterbank(8, self.win_s)
        narrow = self.narrow(8, 3)
        f.set_coeffs(narrow)
        copy = f.get_coeffs()
        copy[:, -1] = 1.
        self.check(f, narrow)

    def test_empty_filter_gives_zero(self):
        f = filterbank(8, self.win_s)
        coeffs = self.narrow(8, 4)
        coeffs[5] = 0.
        f.set_coeffs(coeffs)
        c = cvec(self.win_s)
        c.norm[:] = 1.
        assert_equal(f(c)[5], 0.)
        self.check(f, coeffs)

    def test_inf_outside_band(self):
        """a bin outside a filter's band adds nothing to it, even an Inf"""
        f = filterbank(8, self.win_s)
        coeffs = self.narrow(8, 4)
        f.set_coeffs(coeffs)
        c = cvec(self.win_s)
        c.norm[:] = 1.
        c.norm[-1] = np.inf
        assert_equal(np.isfinite(f(c)), True)

class aubio_filterbank_wrong_values(TestCase):

    def test_negative_window(self):
        self.assertRaises(ValueError, filterbank, 40, -20)

    def test_negative_filters(self):
        self.assertRaises(ValueError, filterbank, -40, 1024)

    def test_filterbank_long_cvec(self):
        f = filterbank(40, 512)
        with self.assertRaises(ValueError):
            f(cvec(1024))

    def test_filterbank_short_cvec(self):
        f = filterbank(40, 512)
        with self.assertRaises(ValueError):
            f(cvec(256))

    def test_power_keeps_input(self):
        """set_power raises a copy: the cvec, often shared with other
        objects, is left as it was, and a second call gives the same"""
        f = filterbank(40, 1024)
        f.set_mel_coeffs(44100, 0, 22050)
        f.set_power(2)
        c = cvec(1024)
        c.norm[:] = 2.
        first = np.copy(f(c))
        assert_equal(c.norm, 2.)
        assert_equal(f(c), first)
        assert_equal(c.norm, 2.)

    def test_set_coeffs_wrong_shape(self):
        f = filterbank(40, 512)
        for shape in [(41, 257), (40, 256)]:
            with self.assertRaises(ValueError):
                f.set_coeffs(np.ones(shape, dtype=float_type))
        assert_equal(f.get_coeffs(), 0)

if __name__ == '__main__':
    from unittest import main
    main()
