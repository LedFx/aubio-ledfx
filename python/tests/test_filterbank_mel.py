#! /usr/bin/env python

import numpy as np
from numpy.testing import TestCase, assert_equal, assert_almost_equal
import pytest

from aubio import fvec, cvec, filterbank, float_type


def triangles(freqs, samplerate, win_s, norm=True):
    """triangles computed per bin in double precision, as librosa.filters.mel
    builds them, and the height of each"""
    freqs = np.asarray(freqs, dtype=np.float64)
    fft_freqs = np.arange(win_s // 2 + 1) * samplerate / win_s
    lower, center, upper = freqs[:-2, None], freqs[1:-1, None], freqs[2:, None]
    with np.errstate(divide='ignore', invalid='ignore'):
        rise = (fft_freqs - lower) / (center - lower)
        fall = (upper - fft_freqs) / (upper - center)
    weights = np.nan_to_num(np.maximum(0, np.minimum(rise, fall)))
    heights = 2. / (upper - lower) if norm else np.ones_like(upper)
    return weights * heights, heights[:, 0]


def triangle_error(coeffs, freqs, samplerate, win_s, norm=True):
    """largest difference with triangles(), relative to each band's height"""
    expected, heights = triangles(freqs, samplerate, win_s, norm)
    return np.max(np.abs(coeffs - expected).max(axis=1) / heights)


def htk_edges(n_filters, fmin, fmax):
    mels = np.linspace(1127. * np.log1p(fmin / 700.),
            1127. * np.log1p(fmax / 700.), n_filters + 2)
    return 700. * np.expm1(mels / 1127.)


class aubio_filterbank_mel_test_case(TestCase):

    def test_slaney(self):
        f = filterbank(40, 512)
        f.set_mel_coeffs_slaney(16000)
        a = f.get_coeffs()
        assert_equal(np.shape (a), (40, 512/2 + 1) )

    def test_other_slaney(self):
        f = filterbank(40, 512*2)
        f.set_mel_coeffs_slaney(44100)
        self.assertIsInstance(f.get_coeffs(), np.ndarray)
        #print "sum is", sum(sum(a))
        for win_s in [256, 512, 1024, 2048, 4096]:
            f = filterbank(40, win_s)
            f.set_mel_coeffs_slaney(32000)
            #print "sum is", sum(sum(a))
            self.assertIsInstance(f.get_coeffs(), np.ndarray)

    def test_triangle_freqs_zeros(self):
        f = filterbank(9, 1024)
        freq_list = [40, 80, 200, 400, 800, 1600, 3200, 6400, 12800, 15000, 24000]
        freqs = np.array(freq_list, dtype = float_type)
        f.set_triangle_bands(freqs, 48000)
        assert_equal ( f(cvec(1024)), 0)
        self.assertIsInstance(f.get_coeffs(), np.ndarray)

    def test_triangle_freqs_ones(self):
        f = filterbank(9, 1024)
        freq_list = [40, 80, 200, 400, 800, 1600, 3200, 6400, 12800, 15000, 24000]
        freqs = np.array(freq_list, dtype = float_type)
        f.set_triangle_bands(freqs, 48000)
        self.assertIsInstance(f.get_coeffs(), np.ndarray)
        spec = cvec(1024)
        spec.norm[:] = 1
        assert_almost_equal ( f(spec),
                [ 0.02070313, 0.02138672, 0.02127604, 0.02135417,
                    0.02133301, 0.02133301, 0.02133311, 0.02133334, 0.02133345])

    def test_triangle_freqs_with_zeros(self):
        """make sure set_triangle_bands works when list starts with 0"""
        freq_list = [0, 40, 80]
        freqs = np.array(freq_list, dtype = float_type)
        f = filterbank(len(freqs)-2, 1024)
        f.set_triangle_bands(freqs, 48000)
        assert_equal ( f(cvec(1024)), 0)
        self.assertIsInstance(f.get_coeffs(), np.ndarray)

    def test_triangle_freqs_with_wrong_negative(self):
        """make sure set_triangle_bands fails when list contains a negative"""
        freq_list = [-10, 0, 80]
        f = filterbank(len(freq_list)-2, 1024)
        with self.assertRaises(ValueError):
            f.set_triangle_bands(fvec(freq_list), 48000)

    def test_triangle_freqs_with_wrong_ordering(self):
        """make sure set_triangle_bands fails when list not ordered"""
        freq_list = [0, 80, 40]
        f = filterbank(len(freq_list)-2, 1024)
        with self.assertRaises(ValueError):
            f.set_triangle_bands(fvec(freq_list), 48000)

    def test_triangle_freqs_with_large_freq(self):
        """make sure set_triangle_bands warns when freq > nyquist"""
        samplerate = 22050
        freq_list = [0, samplerate//4, samplerate // 2 + 1]
        f = filterbank(len(freq_list)-2, 1024)
        with pytest.warns(UserWarning):
            f.set_triangle_bands(fvec(freq_list), samplerate)

    def test_triangle_freqs_with_not_enough_filters(self):
        """make sure set_triangle_bands warns when not enough filters"""
        samplerate = 22050
        freq_list = [0, 100, 1000, 4000, 8000, 10000]
        f = filterbank(len(freq_list)-3, 1024)
        with pytest.warns(UserWarning):
            f.set_triangle_bands(fvec(freq_list), samplerate)

    def test_triangle_freqs_with_too_many_filters(self):
        """make sure set_triangle_bands warns when too many filters"""
        samplerate = 22050
        freq_list = [0, 100, 1000, 4000, 8000, 10000]
        f = filterbank(len(freq_list)-1, 1024)
        with pytest.warns(UserWarning):
            f.set_triangle_bands(fvec(freq_list), samplerate)

    def test_triangle_freqs_with_double_value(self):
        """make sure set_triangle_bands works with 2 duplicate freqs"""
        samplerate = 22050
        freq_list = [0, 100, 1000, 4000, 4000, 4000, 10000]
        f = filterbank(len(freq_list)-2, 1024)
        with pytest.warns(UserWarning) as given:
            f.set_triangle_bands(fvec(freq_list), samplerate)
        # one for all of them
        assert [str(warning.message) for warning in given] == [
            "AUBIO WARNING: filterbank: 2 of the 7 band edges are the same as the"
            " one before, the first at 4000 Hz"]

    def test_triangle_freqs_with_triple(self):
        """make sure set_triangle_bands works with 3 duplicate freqs"""
        samplerate = 22050
        freq_list = [0, 100, 1000, 4000, 4000, 4000, 10000]
        f = filterbank(len(freq_list)-2, 1024)
        with pytest.warns(UserWarning):
            f.set_triangle_bands(fvec(freq_list), samplerate)


    def test_triangle_freqs_without_norm(self):
        """make sure set_triangle_bands works without """
        samplerate = 22050
        freq_list = fvec([0, 100, 1000, 10000])
        f = filterbank(len(freq_list) - 2, 1024)
        f.set_norm(0)
        f.set_triangle_bands(freq_list, samplerate)
        expected = f.get_coeffs()
        f.set_norm(1)
        f.set_triangle_bands(fvec(freq_list), samplerate)
        assert_almost_equal(f.get_coeffs().T,
                expected.T * 2. / (freq_list[2:] - freq_list[:-2]))

    def test_triangle_freqs_wrong_norm(self):
        f = filterbank(10, 1024)
        with self.assertRaises(ValueError):
            f.set_norm(-1)

    def test_triangle_freqs_with_power(self):
        f = filterbank(9, 1024)
        freqs = fvec([40, 80, 200, 400, 800, 1600, 3200, 6400, 12800, 15000,
            24000])
        f.set_power(2)
        f.set_triangle_bands(freqs, 48000)
        spec = cvec(1024)
        spec.norm[:] = .1
        expected = fvec([0.02070313, 0.02138672, 0.02127604, 0.02135417,
            0.02133301, 0.02133301, 0.02133311, 0.02133334, 0.02133345])
        expected /= 100.
        assert_almost_equal(f(spec), expected)

    def test_mel_coeffs(self):
        f = filterbank(40, 1024)
        f.set_mel_coeffs(44100, 0, 44100 / 2)

    def test_zero_fmax(self):
        f = filterbank(40, 1024)
        f.set_mel_coeffs(44100, 0, 0)

    def test_wrong_mel_coeffs(self):
        f = filterbank(40, 1024)
        with self.assertRaises(ValueError):
            f.set_mel_coeffs_slaney(0)
        with self.assertRaises(ValueError):
            f.set_mel_coeffs(44100, 0, -44100 / 2)
        with self.assertRaises(ValueError):
            f.set_mel_coeffs(44100, -0.1, 44100 / 2)
        with self.assertRaises(ValueError):
            f.set_mel_coeffs(-44100, 0.1, 44100 / 2)
        with self.assertRaises(ValueError):
            f.set_mel_coeffs_htk(-1, 0, 0)

    def test_mel_coeffs_htk(self):
        f = filterbank(40, 1024)
        f.set_mel_coeffs_htk(44100, 0, 44100 / 2)

    def test_triangle_narrow_bands(self):
        """a band with no bin on its rising edge kept a rising-edge value at
        the first bin above its lower edge, past its centre or upper edge"""
        freqs = fvec([100, 105, 110, 300, 600])  # bins are 43 Hz apart
        f = filterbank(3, 1024)
        f.set_norm(0)
        f.set_triangle_bands(freqs, 44100)
        coeffs = f.get_coeffs()
        assert_equal(coeffs[0], 0)  # no bin between 100 and 110 Hz
        assert_almost_equal(coeffs[1, 3], (300 - 3 * 44100 / 1024) / 190)
        assert triangle_error(coeffs, freqs, 44100, 1024, norm=False) < 1e-5

    def test_triangle_ledfx_low_bank(self):
        """LedFx's matt_mel bank from 20 to 350 Hz at 30 kHz, 4096 bins"""
        def hz_to_matt(hz):
            return 3700. * np.log(1 + hz / 230.) / np.log(12)
        for samples in (24, 48, 64, 100):
            matt = np.linspace(hz_to_matt(20), hz_to_matt(350), samples + 2)
            freqs = (230. * 12 ** (matt / 3700.) - 230.).astype(float_type)
            f = filterbank(samples, 4096)
            f.set_triangle_bands(freqs, 30000)
            err = triangle_error(f.get_coeffs(), freqs, 30000, 4096)
            assert err < 1e-5, (samples, err)

    def test_mel_coeffs_htk_edges(self):
        """the htk bank against edges and triangles computed in double
        precision, as librosa.filters.mel(htk=True) has them"""
        for n_filters, win_s, samplerate, fmin, fmax, tol in [
                (128, 2048, 44100, 0, 22050, 1e-5),  # band 0 is narrow
                (40, 512, 16000, 0, 8000, 3e-6),
                (24, 4096, 30000, 20, 350, 3e-6)]:
            f = filterbank(n_filters, win_s)
            f.set_mel_coeffs_htk(samplerate, fmin, fmax)
            err = triangle_error(f.get_coeffs(),
                    htk_edges(n_filters, fmin, fmax), samplerate, win_s)
            assert err < tol, (n_filters, samplerate, err)

    def test_triangle_freqs_shorter_than_filters(self):
        """3 frequencies fill only the first of 40 filters"""
        f = filterbank(40, 1024)
        with pytest.warns(UserWarning):
            f.set_triangle_bands(fvec([100., 200., 300.]), 44100)
        coeffs = f.get_coeffs()
        assert np.count_nonzero(coeffs[0]) > 0
        assert_equal(coeffs[1:], 0)

    def test_triangle_freqs_two_freqs(self):
        """2 frequencies (LedFx melbank with samples=0) give no filter"""
        f = filterbank(40, 4096)
        with pytest.warns(UserWarning):
            f.set_triangle_bands(fvec([20., 15000.]), 30000)
        assert_equal(f.get_coeffs(), 0)

    def test_triangle_freqs_one_freq(self):
        """a single frequency gives no filter"""
        f = filterbank(40, 1024)
        with pytest.warns(UserWarning):
            f.set_triangle_bands(fvec([100.]), 44100)
        assert_equal(f.get_coeffs(), 0)

    def test_slaney_more_than_40_filters(self):
        """slaney defines 40 filters, the others stay zero"""
        f = filterbank(128, 1024)
        with pytest.warns(UserWarning):
            f.set_mel_coeffs_slaney(44100)
        coeffs = f.get_coeffs()
        assert all(np.count_nonzero(row) > 0 for row in coeffs[:40])
        assert_equal(coeffs[40:], 0)

    def test_mel_coeffs_empty_or_reversed_range(self):
        """freq_min >= freq_max gave infinite coefficients"""
        f = filterbank(24, 4096)
        for method in (f.set_mel_coeffs, f.set_mel_coeffs_htk):
            for fmin, fmax in [(1000, 1000), (2000, 1000), (20000, 0)]:
                with self.assertRaises(ValueError):
                    method(30000, fmin, fmax)

    def test_mel_coeffs_not_finite(self):
        f = filterbank(24, 4096)
        nan, inf = float('nan'), float('inf')
        for method in (f.set_mel_coeffs, f.set_mel_coeffs_htk):
            for args in [(30000, nan, 1000), (30000, 0, nan),
                    (30000, 0, inf), (nan, 0, 1000), (inf, 0, 1000)]:
                with self.assertRaises(ValueError):
                    method(*args)
        for samplerate in (nan, inf):
            with self.assertRaises(ValueError):
                f.set_mel_coeffs_slaney(samplerate)


if __name__ == '__main__':
    from unittest import main
    main()
