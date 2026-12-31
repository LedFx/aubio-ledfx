/*
  Copyright (C) 2004, 2005  Mario Lang <mlang@delysid.org>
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

#include "aubio_priv.h"
#include "fvec.h"
#include "pitch/pitchschmitt.h"

/** how far the sound must rise above 0, over its highest point, to arm the
  trigger, and then fall below 0, over its lowest, to fire it */
#define SCHMITT_LEVEL ((smpl_t)0.4)
/** how many distances between triggers are compared as the period */
#define SCHMITT_PROPOSALS 8
/** how much of the best match a shorter distance needs to be the period:
  its multiples match as well as the period itself */
#define SCHMITT_MATCH ((smpl_t)0.85)

/** the longest period in a block of n samples: at longer lags too little of it
  is left to compare */
#define SCHMITT_LONGEST(n) ((uint_t)((n) * 9. / 16.))

/** the confidence that a tolerance of 0 asks for */
#define SCHMITT_STRICTEST ((smpl_t)0.8)
/** the tolerance of a new object */
#define SCHMITT_TOLERANCE ((smpl_t)0.5)

struct _aubio_pitchschmitt_t {
  uint_t length;     /**< samples in a block */
  uint_t filled;     /**< how many of them have come */
  smpl_t *block;     /**< the samples that came */
  smpl_t *x;         /**< a full block, without its mean */
  smpl_t *energy;    /**< running sum of the squares of x, length + 1 */
  smpl_t max;        /**< the highest of x */
  smpl_t min;        /**< the lowest of x */
  uint_t *triggers;  /**< where the trigger fired */
  smpl_t tol;        /**< tolerance */
  smpl_t confidence; /**< confidence */
};

aubio_pitchschmitt_t *new_aubio_pitchschmitt(uint_t size) {
  aubio_pitchschmitt_t *p;

  if ((sint_t)size < 1) {
    AUBIO_ERR("pitchschmitt: got buffer_size %d, but can not be < 1\n", size);
    return NULL;
  }

  p = AUBIO_NEW(aubio_pitchschmitt_t);
  if (!p) {
    return NULL;
  }
  p->length = size;
  p->block = AUBIO_ARRAY(smpl_t, size);
  p->x = AUBIO_ARRAY(smpl_t, size);
  p->energy = AUBIO_ARRAY(smpl_t, size + 1);
  // between two shots the sound rises once and falls once
  p->triggers = AUBIO_ARRAY(uint_t, size / 2 + 1);
  if (!p->block || !p->x || !p->energy || !p->triggers) {
    del_aubio_pitchschmitt(p);
    return NULL;
  }
  p->tol = SCHMITT_TOLERANCE;
  return p;
}

/** let the trigger run over the block.

  \param highest gets the index of the shot that follows the highest point
  \return how often it fired */
static uint_t aubio_pitchschmitt_trigger(aubio_pitchschmitt_t *p,
                                         uint_t *highest) {
  const smpl_t *x = p->x;
  const smpl_t above = p->max * SCHMITT_LEVEL, below = p->min * SCHMITT_LEVEL;
  uint_t j, armed = 0, n = 0;
  smpl_t peak = 0, top = 0;
  if (!(above > 0 && below < 0))
    return 0;
  for (j = 0; j + 1 < p->length; j++) {
    peak = MAX(peak, x[j]);
    if (x[j] >= above)
      armed = 1;
    if (armed && x[j] >= below && x[j + 1] < below) {
      if (peak > top) {
        top = peak;
        *highest = n;
      }
      p->triggers[n++] = j;
      peak = 0;
      armed = 0;
    }
  }
  return n;
}

/** how alike the block and itself \p lag samples later are: 1 for a sound that
  repeats after that time, about 0 for noise */
static smpl_t aubio_pitchschmitt_match(const aubio_pitchschmitt_t *p,
                                       uint_t lag) {
  uint_t n = p->length - lag;
  const smpl_t *a = p->x, *b = p->x + lag;
  const smpl_t energy = p->energy[n] + p->energy[p->length] - p->energy[lag];
  // The compiler may not reorder one long sum, so eight side by side let it use
  // vector instructions. gcc needs them as single variables, and the pointers
  // moved on instead of an index.
  smpl_t s0 = 0, s1 = 0, s2 = 0, s3 = 0, s4 = 0, s5 = 0, s6 = 0, s7 = 0;
  for (; n >= 8; n -= 8, a += 8, b += 8) {
    s0 += a[0] * b[0];
    s1 += a[1] * b[1];
    s2 += a[2] * b[2];
    s3 += a[3] * b[3];
    s4 += a[4] * b[4];
    s5 += a[5] * b[5];
    s6 += a[6] * b[6];
    s7 += a[7] * b[7];
  }
  for (; n > 0; n--, a++, b++) {
    s0 += *a * *b;
  }
  s0 += s1 + s2 + s3 + s4 + s5 + s6 + s7;
  return energy > 0 ? 2 * s0 / energy : 0;
}

/** the best match for a time between two lags

  \param a match at the first lag
  \param b match at the next one
  \param one match at lag 1

  \return the highest that a mix of the samples at the two lags has: it takes the
  place of the sample between them */
static smpl_t aubio_pitchschmitt_between(smpl_t a, smpl_t b, smpl_t one) {
  // the shares of the two in the best mix, times a constant
  const smpl_t u = a - one * b, v = b - one * a;
  if (!(u > 0 && v > 0 && one * one < 1))
    return MAX(a, b);
  return SQRT((a * u + b * v) / (1 - one * one));
}

/** collect the distances from the shot that follows the highest point to the
  others, the nearest first. The trigger fires more than once in the period of
  some sounds, but at that point once in every period: so the period is one of
  the distances, though rarely the mean one.

  \return how many there are, up to SCHMITT_PROPOSALS */
static uint_t aubio_pitchschmitt_propose(const aubio_pitchschmitt_t *p,
                                         uint_t n_triggers, uint_t highest,
                                         uint_t *lags) {
  const uint_t longest = SCHMITT_LONGEST(p->length);
  uint_t before = highest, after = highest + 1, n = 0;
  while (n < SCHMITT_PROPOSALS && (before > 0 || after < n_triggers)) {
    const uint_t here = p->triggers[highest];
    const uint_t back = before > 0 ? here - p->triggers[before - 1] : p->length;
    const uint_t ahead =
        after < n_triggers ? p->triggers[after] - here : p->length;
    const uint_t lag = MIN(back, ahead);
    if (back <= ahead)
      before--;
    else
      after++;
    if (lag > longest)
      break;
    // the same distance to both sides, give or take a sample, counts once
    if (lag >= 2 && (n == 0 || lag > lags[n - 1] + 1))
      lags[n++] = lag;
  }
  return n;
}

/** find the period of the block that p->x and p->energy hold

  \return the period, or 0 */
static smpl_t aubio_pitchschmitt_period(aubio_pitchschmitt_t *p) {
  uint_t lags[SCHMITT_PROPOSALS] = {0}, n, i, lag, highest = 0;
  smpl_t match[SCHMITT_PROPOSALS] = {0}, score[SCHMITT_PROPOSALS] = {0};
  smpl_t best = 0, one, here, left, right, curve;
  n = aubio_pitchschmitt_trigger(p, &highest);
  n = aubio_pitchschmitt_propose(p, n, highest, lags);
  if (n == 0)
    return 0;
  one = aubio_pitchschmitt_match(p, 1);
  for (i = 0; i < n; i++) {
    // noise makes the trigger fire a little early or late
    lag = lags[i];
    match[i] = aubio_pitchschmitt_match(p, lag);
    left = lag > 2 ? aubio_pitchschmitt_match(p, lag - 1) : 0;
    right = aubio_pitchschmitt_match(p, lag + 1);
    // a short period can end far from a sample, and twice that period on one:
    // compare them by the match between the samples
    score[i] = MAX(aubio_pitchschmitt_between(left, match[i], one),
                   aubio_pitchschmitt_between(match[i], right, one));
    if (left > match[i] && left > right) {
      match[i] = left;
      lags[i] = lag - 1;
    } else if (right > match[i]) {
      match[i] = right;
      lags[i] = lag + 1;
    }
    best = MAX(best, score[i]);
  }
  if (!(best > 0))
    return 0;
  for (i = 0; i + 1 < n && score[i] < SCHMITT_MATCH * best; i++)
    ;
  // from there to the top of the match, and the place between the samples
  lag = lags[i];
  here = match[i];
  for (;;) {
    left = aubio_pitchschmitt_match(p, lag - 1);
    right = aubio_pitchschmitt_match(p, lag + 1);
    if (left > here && left >= right && lag > 2) {
      here = left;
      lag--;
    } else if (right > here && lag < SCHMITT_LONGEST(p->length)) {
      here = right;
      lag++;
    } else {
      break;
    }
  }
  p->confidence = MIN(here, 1);
  curve = left - 2 * here + right;
  // at the shortest and the longest lag a neighbour may be higher: no top, no
  // vertex
  if (!(curve < 0) || left > here || right > here)
    return (smpl_t)lag;
  // a period under 2 samples would be a pitch above half the sampling rate
  return MAX((smpl_t)lag + (left - right) / (2 * curve), 2);
}

static smpl_t aubio_pitchschmitt_block(aubio_pitchschmitt_t *p) {
  uint_t j;
  smpl_t mean = 0, max = 0, min = 0, period;
  p->confidence = 0;
  for (j = 0; j < p->length; j++) {
    // the raw API doesn't check its input. A NaN counts as 0
    const smpl_t v = p->block[j];
    p->x[j] = v == v ? v : 0;
    mean += p->x[j];
  }
  mean /= (smpl_t)p->length;
  for (j = 0; j < p->length; j++) {
    const smpl_t v = p->x[j] - mean;
    p->x[j] = v;
    max = MAX(max, v);
    min = MIN(min, v);
    p->energy[j + 1] = p->energy[j] + SQR(v);
  }
  p->max = max;
  p->min = min;
  period = aubio_pitchschmitt_period(p);
  return p->confidence > SCHMITT_STRICTEST * (1 - p->tol) ? period : 0;
}

void aubio_pitchschmitt_do(aubio_pitchschmitt_t *p, const fvec_t *input,
                           fvec_t *output) {
  uint_t j;
  /* a shorter input is fine: the samples are gathered until there is a block
   * of them */
  if (input->length > p->length) {
    AUBIO_ERR("pitchschmitt: expected an input of at most %d, got %d\n",
              p->length, input->length);
    output->data[0] = 0;
    return;
  }
  output->data[0] = 0;
  for (j = 0; j < input->length; j++) {
    p->block[p->filled++] = input->data[j];
    if (p->filled == p->length) {
      p->filled = 0;
      output->data[0] = aubio_pitchschmitt_block(p);
    }
  }
}

smpl_t aubio_pitchschmitt_get_confidence(const aubio_pitchschmitt_t *p) {
  return p->confidence;
}

uint_t aubio_pitchschmitt_set_tolerance(aubio_pitchschmitt_t *p, smpl_t tol) {
  if (!isfinite(tol)) {
    AUBIO_ERR("pitchschmitt: tolerance must be a finite number\n");
    return AUBIO_FAIL;
  }
  p->tol = tol;
  return AUBIO_OK;
}

smpl_t aubio_pitchschmitt_get_tolerance(const aubio_pitchschmitt_t *p) {
  return p->tol;
}

void aubio_pitchschmitt_reset(aubio_pitchschmitt_t *p) {
  /* the rest is written before it is read */
  p->filled = 0;
  p->confidence = 0;
}

void del_aubio_pitchschmitt(aubio_pitchschmitt_t *p) {
  if (!p)
    return;
  AUBIO_FREE(p->block);
  AUBIO_FREE(p->x);
  AUBIO_FREE(p->energy);
  AUBIO_FREE(p->triggers);
  AUBIO_FREE(p);
}
