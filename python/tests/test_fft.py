#! /usr/bin/env python

import subprocess
import sys

from numpy.testing import TestCase
from numpy.testing import assert_equal, assert_almost_equal
import numpy as np
import pytest
from aubio import fvec, fft, cvec
from math import pi, floor
from random import random

class aubio_fft_test_case(TestCase):

    def test_members(self):
        """ check members are set correctly """
        win_s = 2048
        f = fft(win_s)
        assert_equal (f.win_s, win_s)

    def test_output_dimensions(self):
        """ check the dimensions of output """
        win_s = 1024
        timegrain = fvec(win_s)
        f = fft (win_s)
        fftgrain = f (timegrain)
        del f
        assert_equal (fftgrain.norm.shape, (win_s/2+1,))
        assert_equal (fftgrain.phas.shape, (win_s/2+1,))

    def test_zeros(self):
        """ check the transform of zeros is all zeros """
        win_s = 512
        timegrain = fvec(win_s)
        f = fft (win_s)
        fftgrain = f (timegrain)
        assert_equal ( fftgrain.norm, 0 )
        try:
            assert_equal ( fftgrain.phas, 0 )
        except AssertionError:
            assert_equal (fftgrain.phas[fftgrain.phas > 0], +pi)
            assert_equal (fftgrain.phas[fftgrain.phas < 0], -pi)
            assert_equal (np.abs(fftgrain.phas[np.abs(fftgrain.phas) != pi]), 0)
            self.skipTest('fft(fvec(%d)).phas != +0, ' % win_s \
                    + 'This is expected when using fftw3 on powerpc.')

    def test_impulse(self):
        """ check the transform of one impulse at a random place """
        win_s = 256
        i = int(floor(random()*win_s))
        impulse = pi * random()
        f = fft(win_s)
        timegrain = fvec(win_s)
        timegrain[i] = impulse
        fftgrain = f ( timegrain )
        #self.plot_this ( fftgrain.phas )
        assert_almost_equal ( fftgrain.norm, impulse, decimal = 6 )
        assert_equal ( fftgrain.phas <= pi, True)
        assert_equal ( fftgrain.phas >= -pi, True)

    def test_impulse_negative(self):
        """ check the transform of a negative impulse at a random place """
        win_s = 256
        i = int(floor(random()*win_s))
        impulse = -.1
        f = fft(win_s)
        timegrain = fvec(win_s)
        timegrain[0] = 0
        timegrain[i] = impulse
        fftgrain = f ( timegrain )
        #self.plot_this ( fftgrain.phas )
        assert_almost_equal ( fftgrain.norm, abs(impulse), decimal = 5 )
        if impulse < 0:
            # phase can be pi or -pi, as it is not unwrapped
            #assert_almost_equal ( abs(fftgrain.phas[1:-1]) , pi, decimal = 6 )
            assert_almost_equal ( fftgrain.phas[0], pi, decimal = 6)
            assert_almost_equal ( np.fmod(fftgrain.phas[-1], pi), 0, decimal = 6)
        else:
            #assert_equal ( fftgrain.phas[1:-1] == 0, True)
            assert_equal ( fftgrain.phas[0], 0)
            assert_almost_equal ( np.fmod(fftgrain.phas[-1], pi), 0, decimal = 6)
        # now check the resynthesis
        synthgrain = f.rdo ( fftgrain )
        #self.plot_this ( fftgrain.phas.T )
        assert_equal ( fftgrain.phas <= pi, True)
        assert_equal ( fftgrain.phas >= -pi, True)
        #self.plot_this ( synthgrain - timegrain )
        assert_almost_equal ( synthgrain, timegrain, decimal = 6 )

    def test_impulse_at_zero(self):
        """ check the transform of one impulse at a index 0 """
        win_s = 1024
        impulse = pi
        f = fft(win_s)
        timegrain = fvec(win_s)
        timegrain[0] = impulse
        fftgrain = f ( timegrain )
        #self.plot_this ( fftgrain.phas )
        assert_equal ( fftgrain.phas[0], 0)
        # could be 0 or -0 depending on fft implementation (0 for fftw3, -0 for ooura)
        assert_almost_equal ( fftgrain.phas[1], 0)
        assert_almost_equal ( fftgrain.norm[0], impulse, decimal = 6 )

    def test_rdo_before_do(self):
        """ check running fft.rdo before fft.do works """
        win_s = 1024
        f = fft(win_s)
        fftgrain = cvec(win_s)
        t = f.rdo( fftgrain )
        assert_equal ( t, 0 )

    def plot_this(self, this):
        from pylab import plot, show
        plot ( this )
        show ()

    def test_local_fftgrain(self):
        """ check aubio.fft() result can be accessed after deletion """
        def compute_grain(impulse):
            win_s = 1024
            timegrain = fvec(win_s)
            timegrain[0] = impulse
            f = fft(win_s)
            fftgrain = f ( timegrain )
            return fftgrain
        impulse = pi
        fftgrain = compute_grain(impulse)
        assert_equal ( fftgrain.phas[0], 0)
        assert_almost_equal ( fftgrain.phas[1], 0)
        assert_almost_equal ( fftgrain.norm[0], impulse, decimal = 6 )

    def test_local_reconstruct(self):
        """ check aubio.fft.rdo() result can be accessed after deletion """
        def compute_grain(impulse):
            win_s = 1024
            timegrain = fvec(win_s)
            timegrain[0] = impulse
            f = fft(win_s)
            fftgrain = f ( timegrain )
            r = f.rdo(fftgrain)
            return r
        impulse = pi
        r = compute_grain(impulse)
        assert_almost_equal ( r[0], impulse, decimal = 6)
        assert_almost_equal ( r[1:], 0)

class aubio_fft_odd_sizes(TestCase):

    def test_reconstruct_with_odd_size(self):
        win_s = 29
        self.recontruct(win_s, 'odd sizes not supported')

    def test_reconstruct_with_radix15(self):
        win_s = 2 ** 4 * 15
        self.recontruct(win_s, 'radix 15 supported')

    def test_reconstruct_with_radix5(self):
        win_s = 2 ** 4 * 5
        self.recontruct(win_s, 'radix 5 supported')

    def test_reconstruct_with_radix3(self):
        win_s = 2 ** 4 * 3
        self.recontruct(win_s, 'radix 3 supported')

    def recontruct(self, win_s, skipMessage):
        try:
            f = fft(win_s)
        except RuntimeError:
            self.skipTest(skipMessage)
        input_signal = fvec(win_s)
        input_signal[win_s//2] = 1
        c = f(input_signal)
        output_signal = f.rdo(c)
        assert_almost_equal(input_signal, output_signal)

class aubio_fft_against_numpy(TestCase):
    """ norm and phase against numpy's FFT, at sizes on either side of 32,
    where the bundled pffft takes over from ooura in builds that have it """

    def check(self, win_s, x):
        f = fft(win_s)
        c = f(x)
        ref = np.fft.rfft(x.astype(np.float64))
        scale = np.abs(ref).max()
        assert np.abs(c.norm - np.abs(ref)).max() < 2e-6 * scale, win_s
        # phase where the bin isn't negligible
        big = np.abs(ref) > 1e-3 * scale
        dphase = np.angle(np.exp(1j * (c.phas - np.angle(ref))))
        assert np.abs(dphase[big]).max() < 1e-4, win_s
        assert np.abs(f.rdo(c) - x).max() < 2e-5, win_s

    def test_sizes(self):
        rng = np.random.default_rng(3)
        for win_s in [4, 16, 32, 64, 1024, 4096, 8192]:
            if win_s < 32:
                # backends differ under 32: Accelerate refuses 4 and 8,
                # Intel IPP 4 and less; ooura and FFTW take them
                try:
                    fft(win_s)
                except RuntimeError:
                    continue
            self.check(win_s, rng.uniform(-1, 1, win_s).astype(fvec(1).dtype))

    def test_unaligned_input(self):
        """ a view one sample into an array, as a slice of a recording is """
        rng = np.random.default_rng(4)
        for win_s in [32, 1024, 4096]:
            buf = rng.uniform(-1, 1, win_s + 1).astype(fvec(1).dtype)
            self.check(win_s, buf[1:])

class aubio_fft_wrong_params(TestCase):

    def test_large_input_timegrain(self):
        win_s = 1024
        f = fft(win_s)
        t = fvec(win_s + 1)
        with self.assertRaises(ValueError):
            f(t)

    def test_small_input_timegrain(self):
        win_s = 1024
        f = fft(win_s)
        t = fvec(1)
        with self.assertRaises(ValueError):
            f(t)

    def test_large_input_fftgrain(self):
        win_s = 1024
        f = fft(win_s)
        s = cvec(win_s + 5)
        with self.assertRaises(ValueError):
            f.rdo(s)

    def test_small_input_fftgrain(self):
        win_s = 1024
        f = fft(win_s)
        s = cvec(16)
        with self.assertRaises(ValueError):
            f.rdo(s)

    def test_wrong_buf_size(self):
        win_s = -1
        with self.assertRaises(ValueError):
            fft(win_s)

    def test_buf_size_too_small(self):
        win_s = 1
        with self.assertRaises(RuntimeError):
            fft(win_s)

# In a process of its own: on macOS only the first arrays of a size, before other
# tests have used that size, start at odd places.
NEW_OBJECTS = """
import sys
import aubio
import numpy as np

size = int(sys.argv[1])
rng = np.random.default_rng(size)
x = rng.uniform(-1, 1, size).astype(aubio.float_type)
given = aubio.cvec(size)
given.norm = rng.uniform(0, 1, size // 2 + 1).astype(aubio.float_type)
given.phas = rng.uniform(-3, 3, size // 2 + 1).astype(aubio.float_type)
found, alive = {}, []
for n in range(60):
    # later on, objects of odd sizes, some of them freed again, move the next ones
    if n >= 20:
        alive.append(aubio.pcen(int(rng.integers(1, 2 * size))))
        if n % 3 == 2:
            del alive[int(rng.integers(len(alive)))]
    objects = aubio.fft(size), aubio.pvoc(size, size // 2), aubio.dct(size)
    alive += objects
    spectra = {"fft": objects[0](x), "pvoc": objects[1](x[:size // 2])}
    arrays = {name: (c.norm, c.phas) for name, c in spectra.items()}
    arrays |= {"fft.rdo": (objects[0].rdo(given),), "pvoc.rdo": (objects[1].rdo(given),),
               "dct": (objects[2](x),), "dct.rdo": (objects[2].rdo(x),)}
    for name, values in arrays.items():
        found.setdefault(name, []).append(b"".join(v.tobytes() for v in values))
for name, bits in found.items():
    others = [n for n, b in enumerate(bits) if b != bits[-1]]
    if others:
        print(name, "differs in objects", *others)
"""

@pytest.mark.parametrize("size", [16, 64, 256, 512, 1024, 2048, 4096, 8192])
def test_new_objects_give_the_same_bits(size: int) -> None:
    """ for the same samples, wherever their memory is: on macOS the last digits
    could differ """
    run = subprocess.run([sys.executable, "-c", NEW_OBJECTS, str(size)],
                         capture_output=True, text=True, timeout=120)
    assert run.returncode == 0, run.stderr
    assert run.stdout == ""

if __name__ == '__main__':
    from unittest import main
    main()
