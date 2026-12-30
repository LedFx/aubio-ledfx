/*
  Copyright (C) 2026 aubio-ledfx contributors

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

  Private: what the spectral code shares and does not install (see
  src/meson.build).

  Magnitude-only spectral analysis is for callers whose spectral descriptor
  never reads the phase.

  aubio_fft_get_spectrum computes the phase of every bin with one atan2 per
  bin, the most expensive step of an analysis frame. Most descriptors
  (energy, hfc, specflux, kl, mkl, specdiff and the spectral statistics)
  read only fftgrain->norm, so onset and tempo skip that work for them. The
  norms are the same values either way.

*/

#ifndef AUBIO_SPECTRAL_PRIV_H
#define AUBIO_SPECTRAL_PRIV_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "fvec.h"
#include "cvec.h"
#include "spectral/fft.h"
#include "spectral/phasevoc.h"
#include "spectral/specdesc.h"

#ifdef __cplusplus
extern "C" {
#endif

/** 1 if vDSP can set up a DFT or a DCT of this size, else 0: f * 2 ** n, where
 * n >= 4 and f is 1, 3, 5 or 15 */
static inline uint_t aubio_is_vdsp_size(uint_t size) {
  uint_t order = 0;
  while (size && size % 2 == 0) {
    size /= 2;
    order++;
  }
  return order >= 4 && (size == 1 || size == 3 || size == 5 || size == 15);
}

#if defined(HAVE_ACCELERATE)
/** zeros for a DFT or a DCT of vDSP to work on, or NULL. AUBIO_FREE frees them.
 *
 * vDSP can round in another way when its arrays don't start at a multiple of 64
 * bytes. calloc gives any multiple of 16, and a caller's array starts anywhere,
 * so the last digits could differ for the same values. */
static inline smpl_t *aubio_vdsp_array(uint_t length) {
  const size_t count = length;
  void *array = NULL;
  if (count > SIZE_MAX / sizeof(smpl_t) ||
      posix_memalign(&array, 64, count * sizeof(smpl_t)) != 0) {
    return NULL;
  }
  memset(array, 0, count * sizeof(smpl_t));
  return (smpl_t *)array;
}
#endif

/** forward FFT that fills spectrum->norm only, leaving spectrum->phas as it was */
void aubio_fft_do_norm(aubio_fft_t *s, const fvec_t *input, cvec_t *spectrum);

/** aubio_pvoc_do, filling fftgrain->norm only, leaving fftgrain->phas as it was */
void aubio_pvoc_do_norm(aubio_pvoc_t *pv, const fvec_t *in, cvec_t *fftgrain);

/** 0 if one of these samples is not finite or absurdly large, so that a block
 * with them is read as silence, else 1 */
uint_t aubio_pvoc_is_valid(const smpl_t *x, uint_t length);

/** 1 if the descriptor reads fftgrain->phas (complex, phase, wphase), else 0 */
uint_t aubio_specdesc_reads_phase(const aubio_specdesc_t *o);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_SPECTRAL_PRIV_H */
