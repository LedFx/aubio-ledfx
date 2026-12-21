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

  Private: magnitude-only spectral analysis, for callers whose spectral
  descriptor never reads the phase. Not installed (see src/meson.build).

  aubio_fft_get_spectrum computes the phase of every bin with one atan2 per
  bin, the most expensive step of an analysis frame. Most descriptors
  (energy, hfc, specflux, kl, mkl, specdiff and the spectral statistics)
  read only fftgrain->norm, so onset and tempo skip that work for them. The
  norms are the same values either way.

*/

#ifndef AUBIO_SPECTRAL_PRIV_H
#define AUBIO_SPECTRAL_PRIV_H

#include "fvec.h"
#include "cvec.h"
#include "spectral/fft.h"
#include "spectral/phasevoc.h"
#include "spectral/specdesc.h"

#ifdef __cplusplus
extern "C" {
#endif

/** forward FFT that fills spectrum->norm only, leaving spectrum->phas as it was */
void aubio_fft_do_norm (aubio_fft_t *s, const fvec_t * input, cvec_t * spectrum);

/** aubio_pvoc_do, filling fftgrain->norm only, leaving fftgrain->phas as it was */
void aubio_pvoc_do_norm (aubio_pvoc_t *pv, const fvec_t * in, cvec_t * fftgrain);

/** 0 if the last block given to pv was read as silence, because a sample was
 * not finite or absurdly large, else 1 */
uint_t aubio_pvoc_input_was_valid (const aubio_pvoc_t *pv);

/** 1 if the descriptor reads fftgrain->phas (complex, phase, wphase), else 0 */
uint_t aubio_specdesc_reads_phase (const aubio_specdesc_t * o);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_SPECTRAL_PRIV_H */
