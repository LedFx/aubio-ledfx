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

  Private: lets the tests reach long running times. Not installed (see
  src/meson.build).

*/

#ifndef AUBIO_ONSET_PRIV_H
#define AUBIO_ONSET_PRIV_H

#include <stdint.h>
#include "onset/onset.h"

#ifdef __cplusplus
extern "C" {
#endif

/** count `samples` more samples as processed, without processing them

  Reaching 2^32 samples, where 32-bit sample counts would wrap, takes
  minutes of analysis; this moves the count there at once.

*/
void aubio_onset_skip (aubio_onset_t *o, uint64_t samples);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_ONSET_PRIV_H */
