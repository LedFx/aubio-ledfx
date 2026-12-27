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

  Private: the snare hits the classifiers were trained on. Not installed (see
  src/meson.build).

*/

#ifndef AUBIO_DRUMS_PRIV_H
#define AUBIO_DRUMS_PRIV_H

#include "onset/drums.h"

#ifdef __cplusplus
extern "C" {
#endif

/** whether the last frame had a snare hit before the test for steady noise

  aubio_drums_do() reports a snare only when its rattle varies more than
  steady noise does. The classifier of aubio_sections_t was trained on the
  hits without that test, and reads them here.

  \return 1 if the snare's function rose through its threshold, 80 ms or more
  after it last did, 0 if not

*/
uint_t aubio_drums_get_untested_snare (const aubio_drums_t *o);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_DRUMS_PRIV_H */
