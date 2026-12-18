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

  Private: access to the coefficients of a filterbank that keeps its spans.
  Not installed (see src/meson.build).

  aubio_filterbank_do multiplies the spectrum by the nonzero span of each
  filter only, which it finds after the coefficients change.
  aubio_filterbank_get_coeffs hands out a matrix the caller may write at any
  time, so after it the filterbank reads every coefficient again. aubio's own
  setters and the Python bindings use these two instead.

*/

#ifndef AUBIO_FILTERBANK_PRIV_H
#define AUBIO_FILTERBANK_PRIV_H

#include "fmat.h"
#include "spectral/filterbank.h"

#ifdef __cplusplus
extern "C" {
#endif

/** the coefficients, read only; the filterbank keeps its spans */
const fmat_t *aubio_filterbank_peek_coeffs (const aubio_filterbank_t * f);

/** the coefficients, to write before the next aubio_filterbank_do(); the
  filterbank finds its spans again then */
fmat_t *aubio_filterbank_coeffs_to_update (aubio_filterbank_t * f);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_FILTERBANK_PRIV_H */
