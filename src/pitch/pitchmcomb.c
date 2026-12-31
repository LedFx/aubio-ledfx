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

#include "aubio_priv.h"
#include "fvec.h"
#include "cvec.h"
#include "pitch/pitchmcomb.h"

/* The numbers below were tuned on recordings of single voices and instruments
 * with a known pitch, clean and with mains hum or rumble under them. */

/** the loudest peaks that are tried as a partial of the pitch */
#define MCOMB_ROOTS 8
/** each is tried as partial 1 to this one, which makes a comb each */
#define MCOMB_DIVISORS 5
/** teeth of a comb */
#define MCOMB_TEETH 10
/** a peak this far from a tooth, in teeth, is no longer on it */
#define MCOMB_TOLERANCE ((smpl_t)0.13)
/** peaks below this share of the largest bin are left out */
#define MCOMB_FLOOR ((smpl_t)0.02)
/** the amplitudes are raised to this power */
#define MCOMB_POWER ((smpl_t)0.85)
/** tooth n counts n^-MCOMB_DECAY */
#define MCOMB_DECAY ((smpl_t)0.4)
/** what a peak between two teeth costs, and one far below the first tooth */
#define MCOMB_BETWEEN ((smpl_t)0.3)
#define MCOMB_BELOW ((smpl_t)0.25)
/** the lowest comb, in bins: closer partials are one peak to the window */
#define MCOMB_LOWEST ((smpl_t)1.5)
/** Hz, where the weighting of hum and rumble begins */
#define MCOMB_HUM 200.
/** the smallest window: a shorter one has no room for a comb */
#define MCOMB_MIN_SIZE 30

typedef struct {
  smpl_t pos; /**< interpolated position, in bins */
  smpl_t amp; /**< weighted and compressed amplitude, up to 1 */
} aubio_mcomb_peak_t;

struct _aubio_pitchmcomb_t {
  uint_t length;                   /**< bins of the spectrum */
  fvec_t *weight;                  /**< of each bin */
  aubio_mcomb_peak_t *peaks;       /**< of the spectrum, from low to high */
  smpl_t decay[MCOMB_TEETH + 1];   /**< how much each tooth counts */
  smpl_t precise[MCOMB_TEETH + 1]; /**< the same, to place the pitch */
  smpl_t confidence;
};

/* Where the top of a peak is: a parabola through the logarithm of the three
 * bins, which is nearly the shape of the window's main lobe. */
static smpl_t aubio_pitchmcomb_top(const smpl_t *norm, uint_t bin) {
  /* a neighbor of 0 has no logarithm */
  const smpl_t tiny = (smpl_t)1e-6;
  const smpl_t left = LOG(MAX(norm[bin - 1] / norm[bin], tiny));
  const smpl_t right = LOG(MAX(norm[bin + 1] / norm[bin], tiny));
  /* below 0, unless all three are as good as the same */
  const smpl_t curve = left + right;
  return curve < 0 ? (smpl_t)bin + (left - right) / (2 * curve) : (smpl_t)bin;
}

/* Fill p->peaks, and return how many there are. */
static uint_t aubio_pitchmcomb_find_peaks(aubio_pitchmcomb_t *p,
                                          const smpl_t *norm) {
  const smpl_t *weight = p->weight->data;
  smpl_t largest = 0;
  uint_t j, count = 0;
  for (j = 0; j < p->length; j++) {
    const smpl_t amp = norm[j] * weight[j];
    /* false of NaN */
    if (amp > largest)
      largest = amp;
  }
  if (!(largest > 0))
    return 0;
  for (j = 1; j + 1 < p->length; j++) {
    const smpl_t amp = norm[j] * weight[j];
    if (norm[j] > norm[j - 1] && norm[j] >= norm[j + 1] &&
        amp > MCOMB_FLOOR * largest) {
      p->peaks[count].pos = aubio_pitchmcomb_top(norm, j);
      p->peaks[count].amp = POW(amp / largest, MCOMB_POWER);
      count++;
    }
  }
  return count;
}

/* Put the indices of the largest peaks into roots, and return how many. */
static uint_t aubio_pitchmcomb_find_roots(const aubio_mcomb_peak_t *peaks,
                                          uint_t count, uint_t *roots) {
  uint_t i, k, found = 0;
  for (i = 0; i < count; i++) {
    if (found == MCOMB_ROOTS && peaks[i].amp <= peaks[roots[found - 1]].amp)
      continue;
    if (found < MCOMB_ROOTS)
      found++;
    for (k = found - 1; k > 0 && peaks[roots[k - 1]].amp < peaks[i].amp; k--)
      roots[k] = roots[k - 1];
    roots[k] = i;
  }
  return found;
}

/* The tooth nearest to a peak at pos on a comb with its first tooth at first,
 * and how far the peak is from it, in teeth. */
static uint_t aubio_pitchmcomb_tooth(smpl_t pos, smpl_t first, smpl_t *away) {
  const smpl_t ratio = pos / first;
  const uint_t tooth = (uint_t)(ratio + (smpl_t)0.5);
  *away = ABS(ratio - (smpl_t)tooth);
  return tooth;
}

/* What a peak says of a comb, by its place on it: 1 on a tooth. */
static smpl_t aubio_pitchmcomb_fit(uint_t tooth, smpl_t away) {
  if (tooth == 0)
    return -MCOMB_BELOW;
  if (away < MCOMB_TOLERANCE)
    return 1 - SQR(away / MCOMB_TOLERANCE);
  return -MCOMB_BETWEEN;
}

/* How well a comb fits: the peaks on its teeth count for it, more so on the
 * first ones, and those between them against it. So a comb an octave too high
 * misses every other partial, and one an octave too low has the partials on
 * its later teeth. */
static smpl_t aubio_pitchmcomb_score(const aubio_pitchmcomb_t *p, uint_t count,
                                     smpl_t first) {
  smpl_t score = 0;
  uint_t i;
  for (i = 0; i < count; i++) {
    smpl_t away;
    const uint_t tooth = aubio_pitchmcomb_tooth(p->peaks[i].pos, first, &away);
    if (tooth > MCOMB_TEETH)
      break;
    score +=
        aubio_pitchmcomb_fit(tooth, away) * p->peaks[i].amp * p->decay[tooth];
  }
  return score;
}

/* The pitch on the best comb: the mean of what each peak on it says. Sets the
 * confidence: how well all peaks up to the last tooth fit. */
static smpl_t aubio_pitchmcomb_refine(aubio_pitchmcomb_t *p, uint_t count,
                                      smpl_t first) {
  smpl_t sum = 0, weights = 0, fits = 0, all = 0;
  uint_t i;
  for (i = 0; i < count; i++) {
    smpl_t away;
    const smpl_t amp = p->peaks[i].amp;
    const uint_t tooth = aubio_pitchmcomb_tooth(p->peaks[i].pos, first, &away);
    if (tooth > MCOMB_TEETH)
      break;
    fits += aubio_pitchmcomb_fit(tooth, away) * amp;
    all += amp;
    if (tooth > 0 && away < MCOMB_TOLERANCE) {
      const smpl_t weight = SQR(amp) * p->precise[tooth];
      weights += weight;
      sum += weight * p->peaks[i].pos / (smpl_t)tooth;
    }
  }
  p->confidence = MAX(fits, 0) / all;
  return sum / weights;
}

void aubio_pitchmcomb_do(aubio_pitchmcomb_t *p, const cvec_t *fftgrain,
                         fvec_t *output) {
  uint_t roots[MCOMB_ROOTS] = {0};
  smpl_t best = 0, best_score = 0;
  uint_t i, divisor, count, n_roots;
  if (fftgrain->length < p->length) {
    AUBIO_ERR("pitchmcomb: expected a spectrum of at least %d bins, got %d\n",
              p->length, fftgrain->length);
    output->data[0] = 0;
    p->confidence = 0;
    return;
  }
  AUBIO_ASSERT_LENGTH(fftgrain, p->length);
  count = aubio_pitchmcomb_find_peaks(p, fftgrain->norm);
  n_roots = aubio_pitchmcomb_find_roots(p->peaks, count, roots);
  for (i = 0; i < n_roots; i++) {
    for (divisor = 1; divisor <= MCOMB_DIVISORS; divisor++) {
      const smpl_t first = p->peaks[roots[i]].pos / (smpl_t)divisor;
      smpl_t score;
      if (first < MCOMB_LOWEST)
        break;
      score = aubio_pitchmcomb_score(p, count, first);
      if (score > best_score) {
        best = first;
        best_score = score;
      }
    }
  }
  if (best > 0) {
    /* its score is above 0, so there is a peak on one of its teeth */
    output->data[0] = aubio_pitchmcomb_refine(p, count, best);
  } else {
    output->data[0] = 0;
    p->confidence = 0;
  }
}

smpl_t aubio_pitchmcomb_get_confidence(const aubio_pitchmcomb_t *p) {
  return p->confidence;
}

uint_t aubio_pitchmcomb_set_samplerate(aubio_pitchmcomb_t *p,
                                       uint_t samplerate) {
  uint_t j;
  if ((sint_t)samplerate < 1) {
    AUBIO_ERR("pitchmcomb: samplerate (%d) can not be < 1\n", samplerate);
    return AUBIO_FAIL;
  }
  for (j = 0; j < p->length; j++) {
    /* a high-pass of order 2: 12 dB an octave below MCOMB_HUM */
    const double freq = (double)j * samplerate / (2. * (p->length - 1));
    const double ratio = SQR(freq / MCOMB_HUM);
    p->weight->data[j] = (smpl_t)(ratio / (1. + ratio));
  }
  return AUBIO_OK;
}

aubio_pitchmcomb_t *new_aubio_pitchmcomb(uint_t bufsize, uint_t hopsize) {
  aubio_pitchmcomb_t *p;
  uint_t j;

  if (hopsize < 1) {
    AUBIO_ERR("pitchmcomb: got hop_size %d, but can not be < 1\n", hopsize);
    return NULL;
  }
  if (bufsize < MCOMB_MIN_SIZE) {
    AUBIO_ERR("pitchmcomb: got buffer_size %d, but can not be < %d\n", bufsize,
              MCOMB_MIN_SIZE);
    return NULL;
  }

  p = AUBIO_NEW(aubio_pitchmcomb_t);
  if (!p)
    return NULL;
  p->length = bufsize / 2 + 1;
  p->weight = new_fvec(p->length);
  /* a peak has a lower bin on both sides, so every other bin is one at most */
  p->peaks = AUBIO_ARRAY(aubio_mcomb_peak_t, p->length / 2);
  if (!p->weight || !p->peaks)
    goto beach;
  fvec_ones(p->weight);
  for (j = 0; j <= MCOMB_TEETH; j++) {
    /* before the first tooth, as the first one */
    const smpl_t tooth = (smpl_t)MAX(j, 1);
    p->decay[j] = POW(tooth, -MCOMB_DECAY);
    /* a later partial places the pitch more precisely */
    p->precise[j] = POW(tooth, (smpl_t)1.5);
  }
  return p;

beach:
  del_aubio_pitchmcomb(p);
  return NULL;
}

void aubio_pitchmcomb_reset(aubio_pitchmcomb_t *p) { p->confidence = 0; }

void del_aubio_pitchmcomb(aubio_pitchmcomb_t *p) {
  if (!p)
    return;
  if (p->weight)
    del_fvec(p->weight);
  AUBIO_FREE(p->peaks);
  AUBIO_FREE(p);
}
