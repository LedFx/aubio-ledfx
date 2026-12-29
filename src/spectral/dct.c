/*
  Copyright (C) 2018 Paul Brossier <piem@aubio.org>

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

  Discrete Cosine Transform

  Functions aubio_dct_do() and aubio_dct_rdo() are equivalent to MATLAB/Octave
  dct() and idct() functions, as well as scipy.fftpack.dct(x, norm='ortho') and
  scipy.fftpack.idct(x, norm='ortho')

  \example spectral/test-dct.c

*/

#include "aubio_priv.h"
#include "fvec.h"
#include "spectral/dct.h"

// function pointers prototypes
typedef void (*aubio_dct_do_t)(void *s, const fvec_t *input, fvec_t *output);
typedef void (*aubio_dct_rdo_t)(void *s, const fvec_t *input, fvec_t *output);
typedef void (*del_aubio_dct_t)(void *s);

#if defined(HAVE_ACCELERATE)
typedef struct _aubio_dct_accelerate_t aubio_dct_accelerate_t;
extern aubio_dct_accelerate_t *new_aubio_dct_accelerate(uint_t size);
extern void aubio_dct_accelerate_do(aubio_dct_accelerate_t *s,
                                    const fvec_t *input, fvec_t *output);
extern void aubio_dct_accelerate_rdo(aubio_dct_accelerate_t *s,
                                     const fvec_t *input, fvec_t *output);
extern void del_aubio_dct_accelerate(aubio_dct_accelerate_t *s);
#elif defined(HAVE_FFTW3)
typedef struct _aubio_dct_fftw_t aubio_dct_fftw_t;
extern aubio_dct_fftw_t *new_aubio_dct_fftw(uint_t size);
extern void aubio_dct_fftw_do(aubio_dct_fftw_t *s, const fvec_t *input,
                              fvec_t *output);
extern void aubio_dct_fftw_rdo(aubio_dct_fftw_t *s, const fvec_t *input,
                               fvec_t *output);
extern void del_aubio_dct_fftw(aubio_dct_fftw_t *s);
#elif defined(HAVE_INTEL_IPP)
typedef struct _aubio_dct_ipp_t aubio_dct_ipp_t;
extern aubio_dct_ipp_t *new_aubio_dct_ipp(uint_t size);
extern void aubio_dct_ipp_do(aubio_dct_ipp_t *s, const fvec_t *input,
                             fvec_t *output);
extern void aubio_dct_ipp_rdo(aubio_dct_ipp_t *s, const fvec_t *input,
                              fvec_t *output);
extern void del_aubio_dct_ipp(aubio_dct_ipp_t *s);
#else
typedef struct _aubio_dct_ooura_t aubio_dct_ooura_t;
extern aubio_dct_ooura_t *new_aubio_dct_ooura(uint_t size);
extern void aubio_dct_ooura_do(aubio_dct_ooura_t *s, const fvec_t *input,
                               fvec_t *output);
extern void aubio_dct_ooura_rdo(aubio_dct_ooura_t *s, const fvec_t *input,
                                fvec_t *output);
extern void del_aubio_dct_ooura(aubio_dct_ooura_t *s);
#endif

// plain mode
typedef struct _aubio_dct_plain_t aubio_dct_plain_t;
extern aubio_dct_plain_t *new_aubio_dct_plain(uint_t size);
extern void aubio_dct_plain_do(aubio_dct_plain_t *s, const fvec_t *input,
                               fvec_t *output);
extern void aubio_dct_plain_rdo(aubio_dct_plain_t *s, const fvec_t *input,
                                fvec_t *output);
extern void del_aubio_dct_plain(aubio_dct_plain_t *s);

// Each implementation as functions of the types above: its own take a pointer
// to its own object, and a call through a pointer to another type of function
// is undefined.
#define AUBIO_DCT_CALLBACKS(name)                                              \
  static void name##_do(void *s, const fvec_t *input, fvec_t *output) {        \
    aubio_dct_##name##_do((aubio_dct_##name##_t *)s, input, output);           \
  }                                                                            \
  static void name##_rdo(void *s, const fvec_t *input, fvec_t *output) {       \
    aubio_dct_##name##_rdo((aubio_dct_##name##_t *)s, input, output);          \
  }                                                                            \
  static void name##_del(void *s) {                                            \
    del_aubio_dct_##name((aubio_dct_##name##_t *)s);                           \
  }

#if defined(HAVE_ACCELERATE)
AUBIO_DCT_CALLBACKS(accelerate)
#elif defined(HAVE_FFTW3)
AUBIO_DCT_CALLBACKS(fftw)
#elif defined(HAVE_INTEL_IPP)
AUBIO_DCT_CALLBACKS(ipp)
#else
AUBIO_DCT_CALLBACKS(ooura)
#endif
AUBIO_DCT_CALLBACKS(plain)

struct _aubio_dct_t {
  uint_t size;
  void *dct;
  aubio_dct_do_t dct_do;
  aubio_dct_rdo_t dct_rdo;
  del_aubio_dct_t del_dct;
};

aubio_dct_t *new_aubio_dct(uint_t size) {
  aubio_dct_t *s = AUBIO_NEW(aubio_dct_t);

  if (!s) {
    return NULL;
  }
  s->size = size;
#if defined(HAVE_ACCELERATE)
  // vDSP supports sizes = f * 2 ** n, where n >= 4 and f in [1, 3, 5, 15]
  // see https://developer.apple.com/documentation/accelerate/1449930-vdsp_dct_createsetup
  {
    uint_t radix = size;
    uint_t order = 0;
    while ((radix >= 1) && ((radix / 2) * 2 == radix)) {
      radix /= 2;
      order++;
    }
    if (order < 4 || (radix != 1 && radix != 3 && radix != 5 && radix != 15)) {
      goto plain;
    }
  }
  s->dct = (void *)new_aubio_dct_accelerate(size);
  if (s->dct) {
    s->dct_do = accelerate_do;
    s->dct_rdo = accelerate_rdo;
    s->del_dct = accelerate_del;
    return s;
  }
#elif defined(HAVE_FFTW3)
  // fftw supports any positive integer size
  s->dct = (void *)new_aubio_dct_fftw(size);
  if (s->dct) {
    s->dct_do = fftw_do;
    s->dct_rdo = fftw_rdo;
    s->del_dct = fftw_del;
    return s;
  } else {
    AUBIO_WRN("dct: unexpected error while creating dct_fftw with size %d\n",
              size);
    goto plain;
  }
#elif defined(HAVE_INTEL_IPP)
  // unclear from the docs, but intel ipp seems to support any size
  s->dct = (void *)new_aubio_dct_ipp(size);
  if (s->dct) {
    s->dct_do = ipp_do;
    s->dct_rdo = ipp_rdo;
    s->del_dct = ipp_del;
    return s;
  } else {
    AUBIO_WRN("dct: unexpected error while creating dct_ipp with size %d\n",
              size);
    goto plain;
  }
#else
  // ooura support sizes that are power of 2
  if (aubio_is_power_of_two(size) != 1 || size == 1) {
    goto plain;
  }
  s->dct = (void *)new_aubio_dct_ooura(size);
  if (s->dct) {
    s->dct_do = ooura_do;
    s->dct_rdo = ooura_rdo;
    s->del_dct = ooura_del;
    return s;
  }
  // too large, or out of memory: plain would take far more
  goto beach;
#endif
  // falling back to plain mode
  AUBIO_WRN("dct: no optimised implementation could be created for size %d\n",
            size);
plain:
  s->dct = (void *)new_aubio_dct_plain(size);
  if (s->dct) {
    s->dct_do = plain_do;
    s->dct_rdo = plain_rdo;
    s->del_dct = plain_del;
    return s;
  } else {
    goto beach;
  }
beach:
  AUBIO_ERROR("dct: failed creating with size %d, should be > 0\n", size);
  del_aubio_dct(s);
  return NULL;
}

void del_aubio_dct(aubio_dct_t *s) {
  if (!s)
    return;
  if (s->dct && s->del_dct)
    s->del_dct(s->dct);
  AUBIO_FREE(s);
}

// the implementations read and write size values, whatever the vectors hold
static uint_t aubio_dct_check_lengths(const aubio_dct_t *s, const fvec_t *input,
                                      const fvec_t *output) {
  if (input->length != s->size || output->length != s->size) {
    AUBIO_ERR("dct: expected an input and an output of %d, got %d and %d\n",
              s->size, input->length, output->length);
    return AUBIO_FAIL;
  }
  return AUBIO_OK;
}

void aubio_dct_do(aubio_dct_t *s, const fvec_t *input, fvec_t *output) {
  if (aubio_dct_check_lengths(s, input, output))
    return;
  s->dct_do(s->dct, input, output);
}

void aubio_dct_rdo(aubio_dct_t *s, const fvec_t *input, fvec_t *output) {
  if (aubio_dct_check_lengths(s, input, output))
    return;
  s->dct_rdo(s->dct, input, output);
}
