/*
  Copyright (C) 2003-2013 Paul Brossier <piem@aubio.org>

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

#include "aubio_priv.h"
#include "fvec.h"
#include "cvec.h"
#include "mathutils.h"
#include "spectral/fft.h"
#include "pitch/pitchyinfft.h"
#include "pitch/pitchyinfft_priv.h"

/** pitch yinfft structure */
struct _aubio_pitchyinfft_t {
  aubio_yinfft_core_t core;       /**< the weighted yin function */
  aubio_yinfft_refiner_t refiner; /**< finds the exact period of a low note */
  smpl_t tol;                     /**< Yin tolerance */
  uint_t peak_pos;                /**< currently selected peak pos*/
  /** shortest period under which to check for octave error */
  uint_t short_period;
};

// how far above the global minimum of the yin function a shorter period's
// dips may be, for that period to be preferred (see shortest_period below)
#define YINFFT_SUBMULTIPLE_MARGIN ((smpl_t)0.1)

// the lowest of yin[lag - 1], yin[lag] and yin[lag + 1], staying below tau
static uint_t aubio_pitchyinfft_dip(const fvec_t *yin, uint_t lag, uint_t tau) {
  uint_t pos = lag;
  if (yin->data[lag - 1] < yin->data[pos])
    pos = lag - 1;
  if (lag + 1 < tau && yin->data[lag + 1] < yin->data[pos])
    pos = lag + 1;
  return pos;
}

// When the period is not a whole number of samples, the lag nearest to k
// periods can be closer to it than the lag nearest to one period, and the
// global minimum of yin lands on that multiple: 3000 Hz at 44100 Hz has a
// period of 14.7 samples, the minimum was at 44, and 1000 Hz was returned
// (aubio#255, aubio#414). Return the shortest period tau / k whose multiples
// j * tau / k, for every j < k, are all dips of yin within a margin of the
// minimum, or tau when there is none.
static uint_t aubio_pitchyinfft_shortest_period(const fvec_t *yin, uint_t tau) {
  const smpl_t limit = yin->data[tau] + YINFFT_SUBMULTIPLE_MARGIN;
  uint_t k, j, period;
  // k <= tau / 2 keeps every lag at 2 or more
  for (k = tau / 2; k >= 2; k--) {
    // nearest lag to j * tau / k: (2 * j * tau + k) / (2 * k)
    period = aubio_pitchyinfft_dip(yin, (2 * tau + k) / (2 * k), tau);
    if (yin->data[period] > limit)
      continue;
    for (j = 2; j < k; j++) {
      uint_t lag = (2 * j * tau + k) / (2 * k);
      if (yin->data[aubio_pitchyinfft_dip(yin, lag, tau)] > limit)
        break;
    }
    if (j == k)
      return period;
  }
  return tau;
}

aubio_pitchyinfft_t *new_aubio_pitchyinfft(uint_t samplerate, uint_t bufsize) {
  aubio_pitchyinfft_t *p = AUBIO_NEW(aubio_pitchyinfft_t);

  if (!p) {
    return NULL;
  }
  if (aubio_yinfft_core_init(&p->core, samplerate, bufsize) != AUBIO_OK)
    goto beach;
  p->tol = (smpl_t)0.85;
  p->peak_pos = 0;
  if (aubio_yinfft_refiner_init(&p->refiner, &p->core) != AUBIO_OK)
    goto beach;
  // check for octave errors above 1300 Hz
  p->short_period = (uint_t)floor(samplerate / 1300. + .5);
  return p;

beach:
  del_aubio_pitchyinfft(p);
  return NULL;
}

void aubio_pitchyinfft_do(aubio_pitchyinfft_t *p, const fvec_t *input,
                          fvec_t *output) {
  uint_t tau;
  uint_t halfperiod;
  fvec_t *yin = p->core.yin;
  aubio_yinfft_core_do(&p->core, input, p->refiner.sqrraw);
  // find best candidates
  tau = fvec_min_elem(yin);
  if (yin->data[tau] < p->tol) {
    /* additional check for (unlikely) octave doubling in higher frequencies */
    if (tau > p->short_period) {
      // prefer the period itself to a multiple of it
      tau = aubio_pitchyinfft_shortest_period(yin, tau);
      // keep the selected lag for aubio_pitchyinfft_get_confidence
      p->peak_pos = tau;
      output->data[0] = aubio_yinfft_refiner_do(
          &p->refiner, &p->core, tau, fvec_quadratic_peak_pos(yin, tau));
    } else {
      /* should compare the minimum value of each interpolated peaks */
      halfperiod = tau / 2;
      if (yin->data[halfperiod] < p->tol)
        p->peak_pos = halfperiod;
      else
        p->peak_pos = tau;
      output->data[0] =
          aubio_yinfft_refiner_do(&p->refiner, &p->core, p->peak_pos,
                                  fvec_quadratic_peak_pos(yin, p->peak_pos));
    }
  } else {
    p->peak_pos = 0;
    output->data[0] = 0.;
  }
}

void del_aubio_pitchyinfft(aubio_pitchyinfft_t *p) {
  if (!p)
    return;
  // new_aubio_pitchyinfft calls this on failure, with some members NULL
  aubio_yinfft_core_del(&p->core);
  aubio_yinfft_refiner_del(&p->refiner);
  AUBIO_FREE(p);
}

void aubio_pitchyinfft_reset(aubio_pitchyinfft_t *p) {
  /* only for the confidence, 1 before the first sound */
  fvec_zeros(p->core.yin);
}

smpl_t aubio_pitchyinfft_get_confidence(aubio_pitchyinfft_t *o) {
  return 1 - o->core.yin->data[o->peak_pos];
}

uint_t aubio_pitchyinfft_set_tolerance(aubio_pitchyinfft_t *p, smpl_t tol) {
  if (!isfinite(tol)) {
    AUBIO_ERR("pitchyinfft: tolerance must be a finite number\n");
    return AUBIO_FAIL;
  }
  p->tol = tol;
  return AUBIO_OK;
}

smpl_t aubio_pitchyinfft_get_tolerance(aubio_pitchyinfft_t *p) {
  return p->tol;
}
