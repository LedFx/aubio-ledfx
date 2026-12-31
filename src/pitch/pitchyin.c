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

/** the difference function has no dip unless it gets below this */
#define PITCHYIN_FLAT ((smpl_t)0.99)

struct _aubio_pitchyin_t {
  uint_t bufsize; /**< samples in an input */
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
  o->bufsize = bufsize;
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

/* The sum of (a[j] - b[j])^2 over n samples. The compiler may not reorder one
   long sum, so eight side by side let it use vector instructions. gcc needs them
   as single variables, and the pointers moved on instead of an index. */
static smpl_t aubio_pitchyin_sqdiff(const smpl_t *a, const smpl_t *b,
                                    uint_t n) {
  smpl_t s0 = 0, s1 = 0, s2 = 0, s3 = 0, s4 = 0, s5 = 0, s6 = 0, s7 = 0;
  for (; n >= 8; n -= 8, a += 8, b += 8) {
    s0 += SQR(a[0] - b[0]);
    s1 += SQR(a[1] - b[1]);
    s2 += SQR(a[2] - b[2]);
    s3 += SQR(a[3] - b[3]);
    s4 += SQR(a[4] - b[4]);
    s5 += SQR(a[5] - b[5]);
    s6 += SQR(a[6] - b[6]);
    s7 += SQR(a[7] - b[7]);
  }
  for (; n > 0; n--, a++, b++) {
    s0 += SQR(*a - *b);
  }
  return s0 + s1 + s2 + s3 + s4 + s5 + s6 + s7;
}

/* Give the period at the dip of the difference function in lag pos. When the
   function only rises, as with a tone far too low for the buffer, or stays the
   same, as with a constant signal, its lowest value is that of lags 0 and 1,
   which is 1. Then there is no period, and no confidence in one. The dip of a
   tone just below half the sampling rate can fall a little short of 2 samples */
static void aubio_pitchyin_found(aubio_pitchyin_t *o, uint_t pos, fvec_t *out) {
  const uint_t found = o->yin->data[pos] < PITCHYIN_FLAT;
  o->peak_pos = found ? pos : 0;
  out->data[0] = found ? MAX(fvec_quadratic_peak_pos(o->yin, pos), 2) : 0;
}

void aubio_pitchyin_do(aubio_pitchyin_t *o, const fvec_t *input, fvec_t *out) {
  // a dip has to be one, whatever the tolerance
  const smpl_t tol = MIN(o->tol, PITCHYIN_FLAT);
  fvec_t *yin = o->yin;
  const smpl_t *input_data = input->data;
  const uint_t length = yin->length;
  smpl_t *yin_data = yin->data;
  uint_t tau;
  sint_t period;
  smpl_t tmp2 = 0.;

  yin_data[0] = 1.;
  if (input->length < o->bufsize) {
    AUBIO_ERR("pitchyin: expected an input of at least %d, got %d\n",
              o->bufsize, input->length);
    // no period, and no confidence in one
    o->peak_pos = 0;
    out->data[0] = 0;
    return;
  }
  AUBIO_ASSERT(input->length / 2 == o->yin->length);
  for (tau = 1; tau < length; tau++) {
    yin_data[tau] = aubio_pitchyin_sqdiff(input_data, input_data + tau, length);
    tmp2 += yin_data[tau];
    if (tmp2 != 0) {
      yin->data[tau] *= (smpl_t)tau / tmp2;
    } else {
      yin->data[tau] = 1.;
    }
    period = (sint_t)(tau - 3);
    if (tau > 4 && (yin_data[period] < tol) &&
        (yin_data[period] < yin_data[period + 1])) {
      aubio_pitchyin_found(o, (uint_t)period, out);
      return;
    }
  }
  aubio_pitchyin_found(o, fvec_min_elem(yin), out);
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
