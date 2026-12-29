/*
  Copyright (C) 2003-2013 Paul Brossier <piem@aubio.org>

  This file is part of aubio.

  aubio is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  aubio is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with aubio.  If not, see <http://www.gnu.org/licenses/>.

*/

/** \file

  Fast Fourier Transform

  Depending on how aubio was compiled, FFT are computed using one of:
    - [Ooura](http://www.kurims.kyoto-u.ac.jp/~ooura/fft.html)
    - PFFFT (bundled, single precision), with Ooura for the sizes it can't take
    - Intel IPP
    - [FFTW3](http://www.fftw.org)
    - [vDSP](https://developer.apple.com/library/mac/#documentation/Accelerate/Reference/vDSPRef/Reference/reference.html)

  \example spectral/test-fft.c

*/

#ifndef AUBIO_FFT_H
#define AUBIO_FFT_H

#ifdef __cplusplus
extern "C" {
#endif

/** FFT object

  This object computes forward and backward FFTs.

*/
typedef struct _aubio_fft_t aubio_fft_t;

/** create new FFT computation object

  \param size length of the FFT, from 2 to 2147483647. Which sizes in that
  range are accepted depends on the FFT aubio was built with:
    - PFFFT and Ooura (the default, except on macOS): powers of two
    - Accelerate (the default on macOS): f * 2^n, where f is 1, 3, 5 or 15 and n
    is at least 4
    - FFTW3: any size
    - Intel IPP (used instead of PFFFT and Ooura when the build finds it):
    powers of two, from 8

  \return a new object, or NULL: for any other size, with the reason logged, or
  if memory can't be allocated

*/
aubio_fft_t *new_aubio_fft(uint_t size);
/** delete FFT object

  \param s fft object as returned by new_aubio_fft

*/
void del_aubio_fft(aubio_fft_t *s);

/** compute forward FFT

  \param s fft object as returned by new_aubio_fft
  \param input input signal
  \param spectrum output spectrum

  \p input needs at least the size given to new_aubio_fft, and \p spectrum
  exactly size / 2 + 1 bins. Otherwise an error is logged and \p spectrum is
  left as it was. Values of \p input after the size are not used.

*/
void aubio_fft_do(aubio_fft_t *s, const fvec_t *input, cvec_t *spectrum);
/** compute backward (inverse) FFT

  \param s fft object as returned by new_aubio_fft
  \param spectrum input spectrum
  \param output output signal

  \p spectrum needs at least size / 2 + 1 bins, and \p output at least size
  values, size being the one given to new_aubio_fft. Otherwise an error is
  logged and \p output is left as it was. What lies after these is not used.

*/
void aubio_fft_rdo(aubio_fft_t *s, const cvec_t *spectrum, fvec_t *output);

/** compute forward FFT

  \param s fft object as returned by new_aubio_fft
  \param input real input signal
  \param compspec complex output fft real/imag

  Bin k is the sum over n of input[n] * exp(-2 pi i k n / size), not scaled.
  \p compspec[k] is its real part, for k from 0 to size / 2, and
  \p compspec[size - k] its imaginary part, for k from 1 to (size - 1) / 2
  (integer divisions).

  \p input and \p compspec need at least the size given to new_aubio_fft.
  Otherwise an error is logged and \p compspec is left as it was. Values after
  the size are not used.

*/
void aubio_fft_do_complex(aubio_fft_t *s, const fvec_t *input,
                          fvec_t *compspec);
/** compute backward (inverse) FFT from real/imag

  \param s fft object as returned by new_aubio_fft
  \param compspec real/imag input fft array
  \param output real output array

  \p compspec and \p output need at least the size given to new_aubio_fft.
  Otherwise an error is logged and \p output is left as it was. Values after
  the size are not used.

*/
void aubio_fft_rdo_complex(aubio_fft_t *s, const fvec_t *compspec,
                           fvec_t *output);

/** convert real/imag spectrum to norm/phas spectrum

  \param compspec real/imag input fft array
  \param spectrum cvec norm/phas output array

  \p spectrum needs exactly compspec->length / 2 + 1 bins. Otherwise an error
  is logged and \p spectrum is left as it was.

*/
void aubio_fft_get_spectrum(const fvec_t *compspec, cvec_t *spectrum);
/** convert norm/phas spectrum to real/imag spectrum

  \param spectrum cvec norm/phas input array
  \param compspec real/imag output fft array

  \p spectrum needs at least compspec->length / 2 + 1 bins. Otherwise an error
  is logged and \p compspec is left as it was.

*/
void aubio_fft_get_realimag(const cvec_t *spectrum, fvec_t *compspec);

/** compute phas spectrum from real/imag parts

  \param compspec real/imag input fft array
  \param spectrum cvec norm/phas output array

  \p spectrum needs exactly compspec->length / 2 + 1 bins. Otherwise an error
  is logged and \p spectrum is left as it was.

*/
void aubio_fft_get_phas(const fvec_t *compspec, cvec_t *spectrum);
/** compute imaginary part from the norm/phas cvec

  \param spectrum norm/phas input array
  \param compspec real/imag output fft array

  \p spectrum needs at least compspec->length / 2 + 1 bins. Otherwise an error
  is logged and \p compspec is left as it was.

  Only the imaginary parts are written: \p compspec[compspec->length - k], for
  k from 1 to (compspec->length - 1) / 2.

*/
void aubio_fft_get_imag(const cvec_t *spectrum, fvec_t *compspec);

/** compute norm component from real/imag parts

  \param compspec real/imag input fft array
  \param spectrum cvec norm/phas output array

  \p spectrum needs exactly compspec->length / 2 + 1 bins. Otherwise an error
  is logged and \p spectrum is left as it was.

*/
void aubio_fft_get_norm(const fvec_t *compspec, cvec_t *spectrum);
/** compute real part from norm/phas components

  \param spectrum norm/phas input array
  \param compspec real/imag output fft array

  \p spectrum needs at least compspec->length / 2 + 1 bins. Otherwise an error
  is logged and \p compspec is left as it was.

  Only the real parts are written: \p compspec[k], for k from 0 to
  compspec->length / 2.

*/
void aubio_fft_get_real(const cvec_t *spectrum, fvec_t *compspec);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_FFT_H */
