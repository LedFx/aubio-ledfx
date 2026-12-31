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
#include "mathutils.h"
#include "pitch/pitchmcomb.h"

typedef struct _aubio_spectralpeak_t aubio_spectralpeak_t;
typedef struct _aubio_spectralcandidate_t aubio_spectralcandidate_t;
static uint_t aubio_pitchmcomb_get_root_peak(aubio_spectralpeak_t *peaks,
                                             uint_t length);
static uint_t aubio_pitchmcomb_quadpick(aubio_spectralpeak_t *spectral_peaks,
                                        const fvec_t *X);
static void aubio_pitchmcomb_spectral_pp(aubio_pitchmcomb_t *p,
                                         const fvec_t *oldmag);
static void aubio_pitchmcomb_combdet(aubio_pitchmcomb_t *p,
                                     const fvec_t *newmag);

struct _aubio_pitchmcomb_t {
  smpl_t threshold;            /**< offset threshold [0.033 or 0.01]     */
  smpl_t alpha;                /**< normalisation exponent [9]           */
  uint_t win_post;             /**< median filter window length          */
  uint_t win_pre;              /**< median filter window                 */
  uint_t ncand;                /**< maximum number of candidates (combs) */
  uint_t npartials;            /**< maximum number of partials per combs */
  uint_t count;                /**< picked picks                         */
  uint_t goodcandidate;        /**< best candidate                       */
  uint_t spec_partition;       /**< spectrum partition to consider       */
  aubio_spectralpeak_t *peaks; /**< up to length win/spec_partition      */
  /** up to five candidates */
  aubio_spectralcandidate_t **candidates;
  /* some scratch pads */
  fvec_t *newmag;   /**< vec to store mag                     */
  fvec_t *scratch;  /**< vec to store modified mag            */
  fvec_t *scratch2; /**< vec to compute moving median         */
  fvec_t *theta;    /**< vec to store phase                     */
  smpl_t phasediff;
  smpl_t phasefreq;
};

/** spectral peak object */
struct _aubio_spectralpeak_t {
  uint_t bin;  /**< bin [0-(length-1)] */
  smpl_t ebin; /**< estimated bin */
  smpl_t mag;  /**< peak magnitude */
};

/** spectral candidates array object */
struct _aubio_spectralcandidate_t {
  smpl_t ebin;   /**< interpolated bin */
  smpl_t *ecomb; /**< comb */
  smpl_t ene;    /**< candidate energy */
};

void aubio_pitchmcomb_do(aubio_pitchmcomb_t *p, const cvec_t *fftgrain,
                         fvec_t *output) {
  uint_t j;
  smpl_t instfreq;
  fvec_t *newmag = (fvec_t *)p->newmag;
  if (fftgrain->length < p->theta->length) {
    AUBIO_ERR("pitchmcomb: expected a spectrum of at least %d bins, got %d\n",
              p->theta->length, fftgrain->length);
    output->data[0] = 0;
    return;
  }
  AUBIO_ASSERT_LENGTH(fftgrain, p->theta->length);
  /* copy incoming grain to newmag */
  for (j = 0; j < newmag->length; j++)
    newmag->data[j] = fftgrain->norm[j];
  aubio_pitchmcomb_spectral_pp(p, newmag);
  aubio_pitchmcomb_combdet(p, newmag);
  j = (uint_t)ROUND(p->candidates[p->goodcandidate]->ebin);
  instfreq = aubio_unwrap2pi(fftgrain->phas[j] - p->theta->data[j] -
                             (smpl_t)j * p->phasediff);
  instfreq *= p->phasefreq;
  /* store phase for next run */
  for (j = 0; j < p->theta->length; j++) {
    p->theta->data[j] = fftgrain->phas[j];
  }
  output->data[0] = ROUND(p->candidates[p->goodcandidate]->ebin) + instfreq;
}

static void aubio_pitchmcomb_spectral_pp(aubio_pitchmcomb_t *p,
                                         const fvec_t *newmag) {
  fvec_t *mag = (fvec_t *)p->scratch;
  fvec_t *tmp = (fvec_t *)p->scratch2;
  uint_t j;
  uint_t length = mag->length;
  /* copy newmag to mag (scracth) */
  for (j = 0; j < length; j++) {
    mag->data[j] = newmag->data[j];
  }
  fvec_min_removal(mag);               /* min removal          */
  fvec_alpha_normalise(mag, p->alpha); /* alpha normalisation  */
  fvec_adapt_thres(mag, tmp, p->win_post,
                   p->win_pre); /* adaptative threshold */
  fvec_add(mag, -p->threshold); /* fixed threshold      */
  {
    aubio_spectralpeak_t *peaks = (aubio_spectralpeak_t *)p->peaks;
    uint_t count;
    /*  return bin and ebin */
    count = aubio_pitchmcomb_quadpick(peaks, mag);
    for (j = 0; j < count; j++)
      peaks[j].mag = newmag->data[peaks[j].bin];
    /* reset non peaks */
    for (j = count; j < length; j++)
      peaks[j].mag = 0.;
    p->peaks = peaks;
    p->count = count;
  }
}

static void aubio_pitchmcomb_combdet(aubio_pitchmcomb_t *p,
                                     const fvec_t *newmag) {
  aubio_spectralpeak_t *peaks = (aubio_spectralpeak_t *)p->peaks;
  aubio_spectralcandidate_t **candidate =
      (aubio_spectralcandidate_t **)p->candidates;

  /* parms */
  uint_t N = p->npartials; /* maximum number of partials to be considered */
  uint_t M = p->ncand;     /* maximum number of combs to be considered 5 */
  uint_t length = newmag->length;
  uint_t count = p->count;
  uint_t k;
  uint_t l;
  uint_t d;
  uint_t curlen = 0;

  smpl_t delta2;
  smpl_t xx;
  uint_t position = 0;

  uint_t root_peak = 0;
  uint_t tmpl = 0;
  smpl_t tmpene = 0.;

  /* get the biggest peak in the spectrum */
  root_peak = aubio_pitchmcomb_get_root_peak(peaks, count);
  /* the highest notes have few partials: a smaller N could be forced there */
  /* now calculate the energy of each of the 5 combs */
  for (l = 0; l < M; l++) {
    smpl_t scaler = 1 / (smpl_t)(l + 1);
    candidate[l]->ene = 0.; /* reset ene sum */
    candidate[l]->ebin = scaler * peaks[root_peak].ebin;
    /* if less than N peaks available, curlen < N */
    if (candidate[l]->ebin != 0)
      curlen = (uint_t)FLOOR((smpl_t)length / candidate[l]->ebin);
    curlen = (N < curlen) ? N : curlen;
    /* fill candidate[l]->ecomb[k] with (k+1)*candidate[l]->ebin */
    for (k = 0; k < curlen; k++)
      candidate[l]->ecomb[k] = candidate[l]->ebin * (smpl_t)(k + 1);
    for (k = curlen; k < length; k++)
      candidate[l]->ecomb[k] = 0.;
    /* for each in candidate[l]->ecomb[k] */
    for (k = 0; k < curlen; k++) {
      xx = 100000.;
      /** get the candidate->ecomb the closer to peaks.ebin
       * (to cope with the inharmonicity)*/
      for (d = 0; d < count; d++) {
        delta2 = ABS(candidate[l]->ecomb[k] - peaks[d].ebin);
        if (delta2 <= xx) {
          position = d;
          xx = delta2;
        }
      }
      /* for a Q factor of 17, maintaining "constant Q filtering",
       * and sum energy over non null combs */
      if (17 * xx < candidate[l]->ecomb[k]) {
        candidate[l]->ecomb[k] = peaks[position].ebin;
        candidate[l]->ene += /* ecomb rounded to nearest int */
            POW(newmag->data[(uint_t)ROUND(candidate[l]->ecomb[k])],
                (smpl_t)0.25);
      } else
        candidate[l]->ecomb[k] = 0.;
    }
    /* remember best candidate energy (in polyphonic, could check for
     * tmpene*1.1 < candidate->ene to reduce jumps towards low frequencies) */
    if (tmpene < candidate[l]->ene) {
      tmpl = l;
      tmpene = candidate[l]->ene;
    }
  }
  p->goodcandidate = tmpl;
}

/** T=quadpick(X): return indices of elements of X which are peaks and positive
 * exact peak positions are retrieved by quadratic interpolation
 */
static uint_t aubio_pitchmcomb_quadpick(aubio_spectralpeak_t *spectral_peaks,
                                        const fvec_t *X) {
  uint_t j, ispeak, count = 0;
  for (j = 1; j < X->length - 1; j++) {
    ispeak = fvec_peakpick(X, j);
    if (ispeak) {
      count += ispeak;
      spectral_peaks[count - 1].bin = j;
      spectral_peaks[count - 1].ebin = fvec_quadratic_peak_pos(X, j);
    }
  }
  return count;
}

/* get predominant partial */
static uint_t aubio_pitchmcomb_get_root_peak(aubio_spectralpeak_t *peaks,
                                             uint_t length) {
  uint_t i, pos = 0;
  smpl_t tmp = 0.;
  for (i = 0; i < length; i++)
    if (tmp <= peaks[i].mag) {
      pos = i;
      tmp = peaks[i].mag;
    }
  return pos;
}

aubio_pitchmcomb_t *new_aubio_pitchmcomb(uint_t bufsize, uint_t hopsize) {
  aubio_pitchmcomb_t *p;
  uint_t i, j;
  uint_t spec_size;

  if (hopsize < 1) {
    AUBIO_ERR("pitchmcomb: got hop_size %d, but can not be < 1\n", hopsize);
    return NULL;
  }

  p = AUBIO_NEW(aubio_pitchmcomb_t);
  if (!p) {
    return NULL;
  }
  p->spec_partition = 2;
  p->ncand = 5;
  p->npartials = 5;
  p->threshold = (smpl_t)0.01;
  p->win_post = 8;
  p->win_pre = 7;
  p->alpha = 9.;
  p->goodcandidate = 0;
  // phase advance -> bins: bufsize / hopsize / 2pi, not an integer when
  // hopsize doesn't divide bufsize
  p->phasefreq = (smpl_t)((double)bufsize / hopsize / TWO_PI);
  p->phasediff = (smpl_t)(TWO_PI * hopsize / bufsize);
  spec_size = bufsize / p->spec_partition + 1;
  // the adaptive threshold is the median of win_post + win_pre + 1 bins around
  // each bin (fvec_moving_thres): a spectrum shorter than that would be compared
  // with the zeros that stand for the missing bins
  if (spec_size < p->win_post + p->win_pre + 1) {
    AUBIO_ERR("pitchmcomb: got buffer_size %d, but can not be < %d\n", bufsize,
              (p->win_post + p->win_pre) * p->spec_partition);
    AUBIO_FREE(p);
    return NULL;
  }
  /* allocate temp memory */
  p->newmag = new_fvec(spec_size);
  /* array for the modified magnitudes */
  p->scratch = new_fvec(spec_size);
  /* array for phase */
  p->theta = new_fvec(spec_size);
  /* array for adaptative threshold */
  p->scratch2 = new_fvec(p->win_post + p->win_pre + 1);
  /* array of spectral peaks */
  p->peaks = AUBIO_ARRAY(aubio_spectralpeak_t, spec_size);
  /* array of pointers to spectral candidates */
  p->candidates = AUBIO_ARRAY(aubio_spectralcandidate_t *, p->ncand);
  if (!p->newmag || !p->scratch || !p->theta || !p->scratch2 || !p->peaks ||
      !p->candidates)
    goto beach;
  for (i = 0; i < spec_size; i++) {
    p->peaks[i].bin = 0.;
    p->peaks[i].ebin = 0.;
    p->peaks[i].mag = 0.;
  }
  for (i = 0; i < p->ncand; i++) {
    p->candidates[i] = AUBIO_NEW(aubio_spectralcandidate_t);
    if (!p->candidates[i])
      goto beach;
    p->candidates[i]->ecomb = AUBIO_ARRAY(smpl_t, spec_size);
    if (!p->candidates[i]->ecomb)
      goto beach;
    for (j = 0; j < spec_size; j++) {
      p->candidates[i]->ecomb[j] = 0.;
    }
    p->candidates[i]->ene = 0.;
    p->candidates[i]->ebin = 0.;
  }
  return p;

beach:
  del_aubio_pitchmcomb(p);
  return NULL;
}

void aubio_pitchmcomb_reset(aubio_pitchmcomb_t *p) {
  /* a spectrum without a peak reads the first one of the last spectrum */
  p->peaks[0].ebin = 0;
  fvec_zeros(p->theta);
}

void del_aubio_pitchmcomb(aubio_pitchmcomb_t *p) {
  uint_t i;
  if (!p)
    return;
  del_fvec(p->newmag);
  del_fvec(p->scratch);
  del_fvec(p->theta);
  del_fvec(p->scratch2);
  AUBIO_FREE(p->peaks);
  for (i = 0; p->candidates && i < p->ncand; i++) {
    if (p->candidates[i])
      AUBIO_FREE(p->candidates[i]->ecomb);
    AUBIO_FREE(p->candidates[i]);
  }
  AUBIO_FREE(p->candidates);
  AUBIO_FREE(p);
}
