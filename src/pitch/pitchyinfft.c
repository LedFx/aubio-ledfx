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
  aubio_yinfft_core_t core; /**< the weighted yin function */
  fvec_t *sqrraw;  /**< unweighted squared magnitude, for the refinement */
  fvec_t *wacf;    /**< autocorrelation of win, wacf[0] = 1 */
  fvec_t *yinraw;  /**< unweighted, window-corrected yin function */
  smpl_t tol;      /**< Yin tolerance */
  uint_t peak_pos; /**< currently selected peak pos*/
  /** shortest period under which to check for octave error */
  uint_t short_period;
};

// how far above the global minimum of the yin function a shorter period's
// dips may be, for that period to be preferred (see shortest_period below)
#define YINFFT_SUBMULTIPLE_MARGIN ((smpl_t)0.1)

// the highest value of the unweighted yin function at a dip that the
// refinement below uses (see aubio_pitchyinfft_refine)
#define YINFFT_REFINE_THRESHOLD ((smpl_t)0.3)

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

// The linear autocorrelation of the window, normalised to 1 at lag 0, for
// lags 0 to win->length / 2, computed with a zero-padded FFT.
static fvec_t *new_aubio_pitchyinfft_window_acf(const fvec_t *win) {
  uint_t n = win->length, l;
  fvec_t *acf = new_fvec(n / 2 + 1);
  fvec_t *pad = new_fvec(2 * n);
  fvec_t *spec = new_fvec(2 * n);
  aubio_fft_t *fft = new_aubio_fft(2 * n);
  if (!acf || !pad || !spec || !fft)
    goto beach;
  for (l = 0; l < n; l++)
    pad->data[l] = win->data[l];
  aubio_fft_do_complex(fft, pad, spec);
  // squared magnitude, kept symmetric so its FFT is the autocorrelation
  pad->data[0] = SQR(spec->data[0]);
  for (l = 1; l < n; l++) {
    pad->data[l] = SQR(spec->data[l]) + SQR(spec->data[2 * n - l]);
    pad->data[2 * n - l] = pad->data[l];
  }
  pad->data[n] = SQR(spec->data[n]);
  aubio_fft_do_complex(fft, pad, spec);
  if (!(spec->data[0] > 0))
    goto beach;
  for (l = 0; l < acf->length; l++) {
    acf->data[l] = spec->data[l] / spec->data[0];
  }
  del_aubio_fft(fft);
  del_fvec(spec);
  del_fvec(pad);
  return acf;
beach:
  if (fft)
    del_aubio_fft(fft);
  if (spec)
    del_fvec(spec);
  if (pad)
    del_fvec(pad);
  if (acf)
    del_fvec(acf);
  return NULL;
}

// The spectral weighting falls by 23 dB from 100 Hz down to 40 Hz, which
// tilts the peak of a low fundamental towards higher frequencies, the Hann
// window tapers the autocorrelation, and both move the minimum of the yin
// function to a shorter lag: a 42 Hz sine read 82 cents sharp at
// 4096/500/30000. The weighted function stays best for choosing the period
// (it keeps octave errors down), so the lag it chose is refined within 10%
// on a yin function computed without the weighting, from the autocorrelation
// divided by the window's own (Boersma 1993). Bins below half the candidate
// frequency can not be part of a tone with this period; without the weighting
// to hold them down, a bass under a melody would pull the minimum, so they are
// left out. When the lowest point is at either end of the range, or above
// YINFFT_REFINE_THRESHOLD, there is no clear dip to refine on (the true
// period is further than 10% away, or the frame is noise or a dense mix),
// and the weighted estimate is kept.
static smpl_t aubio_pitchyinfft_refine(aubio_pitchyinfft_t *p, uint_t tau,
                                       smpl_t period) {
  fvec_t *yin = p->yinraw;
  smpl_t *spec = p->sqrraw->data;
  const smpl_t *acf = p->core.fftout->data;
  const uint_t length = p->sqrraw->length;
  // 0.9 * tau, rounded down, to 1.1 * tau, rounded up
  uint_t lo = 9 * tau / 10, hi = (11 * tau + 9) / 10, cut, l, best;
  smpl_t d, sum = 0.;
  // tau is 0 when the tolerance is above 1 and yin[0] passes it
  if (tau < 2 || yin->length < 4)
    return period;
  if (lo < 2)
    lo = 2;
  // keep hi + 1 inside yin, and so inside the real half of fftout
  if (hi + 2 > yin->length)
    hi = yin->length - 2;
  if (hi <= lo + 1)
    return period;
  cut = length / (2 * tau);
  for (l = 0; l < cut; l++) {
    spec[l] = 0.;
    if (l > 0)
      spec[length - l] = 0.;
  }
  aubio_fft_do_complex(p->core.fft, p->sqrraw, p->core.fftout);
  // cumulative mean normalised difference, up to hi + 1
  yin->data[0] = 1.;
  for (l = 1; l <= hi + 1; l++) {
    d = acf[0] - acf[l] / p->wacf->data[l];
    sum += d;
    yin->data[l] = (sum != 0) ? d * (smpl_t)l / sum : (smpl_t)1.;
  }
  best = lo;
  for (l = lo + 1; l <= hi; l++) {
    if (yin->data[l] < yin->data[best])
      best = l;
  }
  if (best == lo || best == hi)
    return period;
  // no clear dip, as in noise or a dense mix: keep the weighted estimate
  if (yin->data[best] > YINFFT_REFINE_THRESHOLD)
    return period;
  // best is the first lowest point and not at either end: the parabola
  // through it and its neighbours has its vertex within half a lag
  return fvec_quadratic_peak_pos(yin, best);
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
  p->sqrraw = new_fvec(bufsize);
  p->yinraw = new_fvec(bufsize / 2 + 1);
  if (!p->sqrraw || !p->yinraw)
    goto beach;
  p->wacf = new_aubio_pitchyinfft_window_acf(p->core.win);
  if (!p->wacf)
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
  aubio_yinfft_core_do(&p->core, input, p->sqrraw);
  // find best candidates
  tau = fvec_min_elem(yin);
  if (yin->data[tau] < p->tol) {
    /* additional check for (unlikely) octave doubling in higher frequencies */
    if (tau > p->short_period) {
      // prefer the period itself to a multiple of it
      tau = aubio_pitchyinfft_shortest_period(yin, tau);
      // keep the selected lag for aubio_pitchyinfft_get_confidence
      p->peak_pos = tau;
      output->data[0] =
          aubio_pitchyinfft_refine(p, tau, fvec_quadratic_peak_pos(yin, tau));
    } else {
      /* should compare the minimum value of each interpolated peaks */
      halfperiod = tau / 2;
      if (yin->data[halfperiod] < p->tol)
        p->peak_pos = halfperiod;
      else
        p->peak_pos = tau;
      output->data[0] = aubio_pitchyinfft_refine(
          p, p->peak_pos, fvec_quadratic_peak_pos(yin, p->peak_pos));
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
  if (p->sqrraw)
    del_fvec(p->sqrraw);
  if (p->yinraw)
    del_fvec(p->yinraw);
  if (p->wacf)
    del_fvec(p->wacf);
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
