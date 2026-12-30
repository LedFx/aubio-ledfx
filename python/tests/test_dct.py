#! /usr/bin/env python


import platform
import sys
import warnings

import numpy as np
import pytest
from numpy.testing import TestCase, assert_almost_equal, assert_equal
import aubio

precomputed_arange = [ 9.89949512, -6.44232273,  0., -0.67345482, 0.,
        -0.20090288, 0., -0.05070186]

precomputed_some_ones = [ 4.28539848,  0.2469689,  -0.14625292, -0.58121818,
        -0.83483052, -0.75921834, -0.35168475,  0.24087936,
        0.78539824, 1.06532764,  0.97632152,  0.57164496, 0.03688532,
        -0.39446154, -0.54619485, -0.37771079]

class aubio_dct(TestCase):

    def test_init(self):
        """ test that aubio.dct() is created with expected size """
        a_dct = aubio.dct()
        self.assertEqual(a_dct.size, 1024)

    def test_arange(self):
        """ test that dct(arange(8)) is computed correctly

        >>> from scipy.fftpack import dct
        >>> a_in = np.arange(8).astype(aubio.float_type)
        >>> precomputed = dct(a_in, norm='ortho')
        """
        N = len(precomputed_arange)
        a_dct = aubio.dct(8)
        a_in = np.arange(8).astype(aubio.float_type)
        a_expected = aubio.fvec(precomputed_arange)
        assert_almost_equal(a_dct(a_in), a_expected, decimal=5)

    def test_some_ones(self):
        """ test that dct(somevector) is computed correctly """
        a_dct = aubio.dct(16)
        a_in = np.ones(16).astype(aubio.float_type)
        a_in[1] = 0
        a_in[3] = np.pi
        a_expected = aubio.fvec(precomputed_some_ones)
        assert_almost_equal(a_dct(a_in), a_expected, decimal=6)

    def test_reconstruction(self):
        """ test that some_ones vector can be recontructed """
        a_dct = aubio.dct(16)
        a_in = np.ones(16).astype(aubio.float_type)
        a_in[1] = 0
        a_in[3] = np.pi
        a_dct_in = a_dct(a_in)
        a_dct_reconstructed = a_dct.rdo(a_dct_in)
        assert_almost_equal(a_dct_reconstructed, a_in, decimal=6)

    def test_negative_size(self):
        """ test that creation fails with a negative size """
        with self.assertRaises(ValueError):
            aubio.dct(-1)

    def test_wrong_length(self):
        """ test that do and rdo refuse an input that is not of dct's size """
        # 12 is computed without an FFT unless aubio is built with fftw3 or
        # IPP. It used to warn, then read past the end of a short input.
        for size in (12, 16):
            a_dct = aubio.dct(size)
            a_in = np.arange(size).astype(aubio.float_type)
            outputs = a_dct(a_in), a_dct.rdo(a_in)
            expected = [output.copy() for output in outputs]
            for length in (1, size - 1, size + 1, 4 * size):
                for transform in (a_dct, a_dct.rdo):
                    with self.subTest(size=size, length=length):
                        with self.assertRaises(ValueError):
                            transform(np.ones(length, dtype=aubio.float_type))
                        # the refused call wrote nothing into the outputs
                        assert_equal(outputs[0], expected[0])
                        assert_equal(outputs[1], expected[1])

    def test_wrong_size(self):
        """ test that creation fails with a non power-of-two size """
        # supports for non 2** fft sizes only when compiled with fftw3
        size = 13
        try:
            with self.assertRaises(RuntimeError):
                aubio.dct(size)
        except AssertionError:
            self.skipTest('creating aubio.dct with size %d did not fail' % size)

def dct_reference(x: np.ndarray, inverse: bool = False) -> np.ndarray:
    """ orthonormal DCT type II (or III) of x in double, through an FFT """
    n = len(x)
    scale = np.full(n, np.sqrt(2. / n))
    scale[0] = np.sqrt(1. / n)
    turn = np.exp(1j * np.pi * np.arange(n) / (2 * n))
    x = x.astype(np.float64)
    if inverse:
        return 2 * n * np.fft.ifft(scale * x * turn, 2 * n)[:n].real
    mirrored = np.fft.fft(np.concatenate((x, x[::-1])))[:n]
    return scale * (mirrored * turn.conj()).real / 2


def as_ranges(sizes: list[int]) -> str:
    """ [1, 2, 3, 5] as '1-3, 5' """
    ranges: list[list[int]] = []
    for size in sizes:
        if ranges and size == ranges[-1][1] + 1:
            ranges[-1][1] = size
        else:
            ranges.append([size, size])
    return ", ".join(str(a) if a == b else "%d-%d" % (a, b)
                     for a, b in ranges)


def test_dct_reference():
    """ the reference of test_all_sizes against the definition """
    for n in (1, 2, 13, 48, 512):
        x = np.random.default_rng(n).uniform(-1, 1, n)
        k, j = np.arange(n)[:, None], np.arange(n)[None, :]
        matrix = np.sqrt(2. / n) * np.cos(np.pi * k * (2 * j + 1) / (2 * n))
        matrix[0] = np.sqrt(1. / n)
        assert_almost_equal(dct_reference(x), matrix @ x, decimal=11)
        assert_almost_equal(dct_reference(x, True), matrix.T @ x, decimal=11)


def test_all_sizes(capsys: pytest.CaptureFixture[str]):
    """ do and rdo of every size up to 512, f * 2**n up to 2048, 2**n to 8192 """
    # above 2048 only powers of two: without Accelerate or FFTW the others are
    # computed directly, with a matrix of size * size
    large = {f << n for f in (1, 3, 5, 15) for n in range(4, 14)
             if f << n <= (8192 if f == 1 else 2048)}
    sizes = sorted(large | set(range(1, 513)))
    double = aubio.float_type == 'float64'
    # as a part of the largest output
    tolerance = 1e-11 if double else 5e-5
    largest_error = 0.
    for size in sizes:
        x = np.random.default_rng(size).uniform(-1, 1, size)
        x = x.astype(aubio.float_type)
        with warnings.catch_warnings():
            warnings.simplefilter("error")
            a_dct = aubio.dct(size)
            outputs = a_dct(x).copy(), a_dct.rdo(x).copy()
        for inverse, output in zip((False, True), outputs):
            expected = dct_reference(x, inverse)
            error = np.max(np.abs(output - expected))
            error /= np.max(np.abs(expected))
            assert error <= tolerance, (size, inverse, error)
            largest_error = max(largest_error, error)
    # one line for the log, also from a worker of "pytest -n". Accelerate and
    # FFTW take 48 for the fft too, the implementations in aubio don't.
    try:
        aubio.fft(48)
        fft_48 = "takes"
    except RuntimeError:
        fft_48 = "refuses"
    vdsp_only = sorted(size for size in large if size & (size - 1))
    with capsys.disabled():
        sys.stderr.write(
            "\ndct: %s %s, %s: sizes %s; of them f * 2**n and not a power of "
            "two: %s; largest error %.3g; the fft %s size 48\n"
            % (platform.system(), platform.machine(), aubio.float_type,
               as_ranges(sizes), ", ".join(map(str, vdsp_only)),
               largest_error, fft_48))


@pytest.mark.parametrize("size", [13, 16, 40])
def test_result_as_input(size: int):
    """ the array that a call returns is written by the next call """
    d = aubio.dct(size)
    x = np.random.default_rng(size).uniform(-1, 1, size).astype(aubio.float_type)
    for transform in (d, d.rdo):
        once = transform(x).copy()
        twice = transform(once).copy()
        assert twice.any()
        np.testing.assert_array_equal(transform(transform(x)), twice)


@pytest.mark.parametrize("size", [13, 16, 48, 240, 512])
def test_same_bits_wherever_the_input_starts(size: int) -> None:
    """ on macOS the last digits could differ, for sizes such as 48 """
    d = aubio.dct(size)
    x = np.random.default_rng(size).uniform(-1, 1, size).astype(aubio.float_type)
    room = np.zeros(size + 32, aubio.float_type)
    for transform in (d, d.rdo):
        found: set[bytes] = set()
        for start in range(32):
            room[start:start + size] = x
            found.add(transform(room[start:start + size]).tobytes())
        assert len(found) == 1


def test_mfcc_filter_counts():
    """ mfcc with a number of filters that is no power of two """
    for buf_size, n_filters in ((512, 48), (2048, 80)):
        o = aubio.mfcc(buf_size, n_filters, 13, 44100)
        spectrum = aubio.cvec(buf_size)
        spectrum.norm[1:] = 1.
        coeffs = o(spectrum)
        assert coeffs.shape == (13,)
        assert np.all(np.isfinite(coeffs))


if __name__ == '__main__':
    from unittest import main
    main()
