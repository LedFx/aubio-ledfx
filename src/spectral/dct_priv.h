/*
  Copyright (C) 2026 the aubio-ledfx contributors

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

  Private: which library computes the DCT, and the prototypes of all its
  implementations. A build has the plain one and one of the others. Not
  installed (see src/meson.build).

  Exactly one of the AUBIO_DCT_ macros below is defined, in the order in which
  fft.c picks the FFT. dct.c and the dct_*.c files use only these.

*/

#ifndef AUBIO_DCT_PRIV_H
#define AUBIO_DCT_PRIV_H

#include "aubio_priv.h"
#include "fvec.h"

#if defined(HAVE_FFTW3)
#define AUBIO_DCT_FFTW 1
#elif defined(HAVE_ACCELERATE) && !defined(HAVE_AUBIO_DOUBLE)
// vDSP has no DCT in double precision
#define AUBIO_DCT_ACCELERATE 1
#elif defined(HAVE_INTEL_IPP)
#define AUBIO_DCT_IPP 1
#else
#define AUBIO_DCT_OOURA 1
#endif

typedef struct _aubio_dct_accelerate_t aubio_dct_accelerate_t;
aubio_dct_accelerate_t *new_aubio_dct_accelerate(uint_t size);
void aubio_dct_accelerate_do(aubio_dct_accelerate_t *s, const fvec_t *input,
                             fvec_t *output);
void aubio_dct_accelerate_rdo(aubio_dct_accelerate_t *s, const fvec_t *input,
                              fvec_t *output);
void del_aubio_dct_accelerate(aubio_dct_accelerate_t *s);

typedef struct _aubio_dct_fftw_t aubio_dct_fftw_t;
aubio_dct_fftw_t *new_aubio_dct_fftw(uint_t size);
void aubio_dct_fftw_do(aubio_dct_fftw_t *s, const fvec_t *input,
                       fvec_t *output);
void aubio_dct_fftw_rdo(aubio_dct_fftw_t *s, const fvec_t *input,
                        fvec_t *output);
void del_aubio_dct_fftw(aubio_dct_fftw_t *s);

typedef struct _aubio_dct_ipp_t aubio_dct_ipp_t;
aubio_dct_ipp_t *new_aubio_dct_ipp(uint_t size);
void aubio_dct_ipp_do(aubio_dct_ipp_t *s, const fvec_t *input, fvec_t *output);
void aubio_dct_ipp_rdo(aubio_dct_ipp_t *s, const fvec_t *input, fvec_t *output);
void del_aubio_dct_ipp(aubio_dct_ipp_t *s);

typedef struct _aubio_dct_ooura_t aubio_dct_ooura_t;
aubio_dct_ooura_t *new_aubio_dct_ooura(uint_t size);
void aubio_dct_ooura_do(aubio_dct_ooura_t *s, const fvec_t *input,
                        fvec_t *output);
void aubio_dct_ooura_rdo(aubio_dct_ooura_t *s, const fvec_t *input,
                         fvec_t *output);
void del_aubio_dct_ooura(aubio_dct_ooura_t *s);

typedef struct _aubio_dct_plain_t aubio_dct_plain_t;
aubio_dct_plain_t *new_aubio_dct_plain(uint_t size);
void aubio_dct_plain_do(aubio_dct_plain_t *s, const fvec_t *input,
                        fvec_t *output);
void aubio_dct_plain_rdo(aubio_dct_plain_t *s, const fvec_t *input,
                         fvec_t *output);
void del_aubio_dct_plain(aubio_dct_plain_t *s);

#endif /* AUBIO_DCT_PRIV_H */
