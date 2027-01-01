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

  Private: what aubio_sections_t and aubio_livebeat_t need to know, and what
  lets the tests reach long running times. Not installed (see src/meson.build).

*/

#ifndef AUBIO_TEMPO_PRIV_H
#define AUBIO_TEMPO_PRIV_H

#include <stdint.h>
#include "tempo/tempo.h"

#ifdef __cplusplus
extern "C" {
#endif

/** for how long the beat goes on in silence, in seconds, and the longest: here
    and in aubio_livebeat_t */
#define AUBIO_TEMPO_HOLD 2
#define AUBIO_TEMPO_HOLD_MAX 10

/** 1 if the last aubio_tempo_do() found a beat, else 0

  It is what aubio_tempo_do() would have reported with a hold of 0, see
  aubio_tempo_set_hold_s(): a beat that is only assumed isn't one, and what is
  assumed changes nothing here.

*/
uint_t aubio_tempo_heard_beat(const aubio_tempo_t *o);

/** the tempo that aubio_tempo_get_bpm() would give with a hold of 0 */
smpl_t aubio_tempo_heard_bpm(const aubio_tempo_t *o);

/** count `samples` more samples as processed, without processing them

  Reaching 2^32 samples, where 32-bit sample counts would wrap, takes
  minutes of analysis; this moves the count there at once.

*/
void aubio_tempo_skip(aubio_tempo_t *o, uint64_t samples);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_TEMPO_PRIV_H */
