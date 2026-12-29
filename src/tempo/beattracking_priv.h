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

  Private: lets the tests reach the time signature estimate. Not installed
  (see src/meson.build).

*/

#ifndef AUBIO_BEATTRACKING_PRIV_H
#define AUBIO_BEATTRACKING_PRIV_H

#include "fvec.h"
#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** 3 or 4 beats per bar, from the autocorrelation `acf` of length `acflen`
  around three and four periods of `gp` */
uint_t fvec_gettimesig(fvec_t *acf, uint_t acflen, uint_t gp);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_BEATTRACKING_PRIV_H */
