/*
  Copyright (C) 2003-2009 Paul Brossier <piem@aubio.org>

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

/* This algorithm was developed by A. de Cheveigné and H. Kawahara and
 * published in:
 *
 * de Cheveigné, A., Kawahara, H. (2002) "YIN, a fundamental frequency
 * estimator for speech and music", J. Acoust. Soc. Am. 111, 1917-1930.
 *
 * see http://recherche.ircam.fr/equipes/pcm/pub/people/cheveign.html
 */

#include "aubio_priv.h"
#include "fvec.h"
#include "mathutils.h"
#include "pitch/pitchyin.h"

struct _aubio_pitchyin_t {
  fvec_t *yin;
  smpl_t tol;
  uint_t peak_pos;
};

aubio_pitchyin_t *new_aubio_pitchyin(uint_t bufsize) {
  aubio_pitchyin_t *o;

  // the difference function has bufsize / 2 lags, at least one
  if ((sint_t)bufsize < 2) {
    AUBIO_ERR("pitchyin: got buffer_size %d, but can not be < 2\n", bufsize);
    return NULL;
  }
  o = AUBIO_NEW(aubio_pitchyin_t);
  if (!o) {
    return NULL;
  }
  o->yin = new_fvec(bufsize / 2);
  if (!o->yin) {
    AUBIO_FREE(o);
    return NULL;
  }
  o->tol = (smpl_t)0.15;
  o->peak_pos = 0;
  return o;
}

void del_aubio_pitchyin(aubio_pitchyin_t *o) {
  if (!o)
    return;
  del_fvec(o->yin);
  AUBIO_FREE(o);
}

void aubio_pitchyin_do(aubio_pitchyin_t *o, const fvec_t *input, fvec_t *out) {
  const smpl_t tol = o->tol;
  fvec_t *yin = o->yin;
  const smpl_t *input_data = input->data;
  const uint_t length = yin->length;
  smpl_t *yin_data = yin->data;
  uint_t j, tau;
  sint_t period;
  smpl_t tmp, tmp2 = 0.;

  AUBIO_ASSERT(input->length / 2 == o->yin->length);
  yin_data[0] = 1.;
  for (tau = 1; tau < length; tau++) {
    yin_data[tau] = 0.;
    for (j = 0; j < length; j++) {
      tmp = input_data[j] - input_data[j + tau];
      yin_data[tau] += SQR(tmp);
    }
    tmp2 += yin_data[tau];
    if (tmp2 != 0) {
      yin->data[tau] *= (smpl_t)tau / tmp2;
    } else {
      yin->data[tau] = 1.;
    }
    period = (sint_t)(tau - 3);
    if (tau > 4 && (yin_data[period] < tol) &&
        (yin_data[period] < yin_data[period + 1])) {
      o->peak_pos = (uint_t)period;
      out->data[0] = fvec_quadratic_peak_pos(yin, o->peak_pos);
      return;
    }
  }
  o->peak_pos = (uint_t)fvec_min_elem(yin);
  out->data[0] = fvec_quadratic_peak_pos(yin, o->peak_pos);
}

void aubio_pitchyin_reset(aubio_pitchyin_t *o) {
  /* only for the confidence, 1 before the first sound */
  fvec_zeros(o->yin);
}

smpl_t aubio_pitchyin_get_confidence(aubio_pitchyin_t *o) {
  return 1 - o->yin->data[o->peak_pos];
}

uint_t aubio_pitchyin_set_tolerance(aubio_pitchyin_t *o, smpl_t tol) {
  if (!isfinite(tol)) {
    AUBIO_ERR("pitchyin: tolerance must be a finite number\n");
    return AUBIO_FAIL;
  }
  o->tol = tol;
  return AUBIO_OK;
}

smpl_t aubio_pitchyin_get_tolerance(aubio_pitchyin_t *o) { return o->tol; }
