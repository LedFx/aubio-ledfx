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

/** pitch yinfft structure */
struct _aubio_pitchyinfft_t {
  fvec_t *win;      /**< temporal weighting window */
  fvec_t *winput;   /**< windowed spectrum */
  fvec_t *sqrmag;   /**< square difference function */
  fvec_t *weight;   /**< spectral weighting window (psychoacoustic model) */
  fvec_t *fftout;   /**< Fourier transform output */
  aubio_fft_t *fft; /**< fft object to compute square difference function */
  fvec_t *yinfft;   /**< Yin function */
  fvec_t *sqrraw;   /**< unweighted squared magnitude, for the refinement */
  fvec_t *wacf;     /**< autocorrelation of win, wacf[0] = 1 */
  fvec_t *yinraw;   /**< unweighted, window-corrected yin function */
  smpl_t tol;       /**< Yin tolerance */
  uint_t peak_pos;  /**< currently selected peak pos*/
  /** shortest period under which to check for octave error */
  uint_t short_period;
};

// clang-format off
static const double freqs[] = {
     0.,    20.,    25.,   31.5,    40.,    50.,    63.,    80.,   100.,   125.,
   160.,   200.,   250.,   315.,   400.,   500.,   630.,   800.,  1000.,  1250.,
  1600.,  2000.,  2500.,  3150.,  4000.,  5000.,  6300.,  8000.,  9000., 10000.,
 12500., 15000., 20000., 25100., -1.
};

static const double weight[] = {
  -75.8,  -70.1,  -60.8,  -52.1,  -44.2,  -37.5,  -31.3,  -25.6,  -20.9,  -16.5,
  -12.6,  -9.60,  -7.00,  -4.70,  -3.00,  -1.80,  -0.80,  -0.20,  -0.00,   0.50,
   1.60,   3.20,   5.40,   7.80,   8.10,   5.30,  -2.40,  -11.1,  -12.8,  -12.2,
  -7.40,  -17.8,  -17.8,  -17.8
};
// clang-format on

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
  const smpl_t *acf = p->fftout->data;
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
  aubio_fft_do_complex(p->fft, p->sqrraw, p->fftout);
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
  // last entry of the weighting table (freqs has an extra -1 terminator)
  const uint_t last = sizeof(weight) / sizeof(weight[0]) - 1;
  uint_t i = 0, j = 1;
  double freq = 0, a0 = 0, a1 = 0, f0 = 0, f1 = 0, w;
  aubio_pitchyinfft_t *p = AUBIO_NEW(aubio_pitchyinfft_t);

  if (!p) {
    return NULL;
  }
  p->winput = new_fvec(bufsize);
  p->fft = new_aubio_fft(bufsize);
  if (!p->fft)
    goto beach;
  p->fftout = new_fvec(bufsize);
  p->sqrmag = new_fvec(bufsize);
  p->yinfft = new_fvec(bufsize / 2 + 1);
  p->tol = (smpl_t)0.85;
  p->peak_pos = 0;
  p->win = new_aubio_window("hanningz", bufsize);
  p->sqrraw = new_fvec(bufsize);
  p->yinraw = new_fvec(bufsize / 2 + 1);
  if (!p->winput || !p->fftout || !p->sqrmag || !p->yinfft || !p->win ||
      !p->sqrraw || !p->yinraw)
    goto beach;
  p->wacf = new_aubio_pitchyinfft_window_acf(p->win);
  if (!p->wacf)
    goto beach;
  p->weight = new_fvec(bufsize / 2 + 1);
  if (!p->weight)
    goto beach;
  for (i = 0; i < p->weight->length; i++) {
    freq = (double)i / bufsize * samplerate;
    // find the table segment [j - 1, j] holding freq, staying in the table
    while (j < last && freq > freqs[j]) {
      j += 1;
    }
    if (freq >= freqs[last]) {
      // above the table (samplerate > 2 * 25.1kHz): hold its last weight
      w = weight[last];
    } else {
      a0 = weight[j - 1];
      f0 = freqs[j - 1];
      a1 = weight[j];
      f1 = freqs[j];
      if (f0 == f1) { // just in case
        w = a0;
      } else if (f0 == 0) { // y = ax+b
        w = (a1 - a0) / f1 * freq + a0;
      } else {
        w = (a1 - a0) / (f1 - f0) * freq + (a0 - (a1 - a0) / (f1 / f0 - 1.));
      }
    }
    // from dB to linear
    p->weight->data[i] = (smpl_t)pow(10., w * 0.05);
  }
  // check for octave errors above 1300 Hz
  p->short_period = (uint_t)floor(samplerate / 1300. + .5);
  return p;

beach:
  del_aubio_pitchyinfft(p);
  return NULL;
}

void aubio_pitchyinfft_do(aubio_pitchyinfft_t *p, const fvec_t *input,
                          fvec_t *output) {
  uint_t tau, l;
  uint_t length = p->fftout->length;
  uint_t halfperiod;
  fvec_t *fftout = p->fftout;
  fvec_t *yin = p->yinfft;
  smpl_t tmp = 0., sum = 0.;
  // window the input
  fvec_weighted_copy(input, p->win, p->winput);
  // get the real / imag parts of its fft
  aubio_fft_do_complex(p->fft, p->winput, fftout);
  // get the squared magnitude spectrum, applying some weight
  p->sqrmag->data[0] = SQR(fftout->data[0]);
  p->sqrraw->data[0] = p->sqrmag->data[0];
  p->sqrmag->data[0] *= p->weight->data[0];
  for (l = 1; l < length / 2; l++) {
    p->sqrmag->data[l] = SQR(fftout->data[l]) + SQR(fftout->data[length - l]);
    p->sqrraw->data[l] = p->sqrmag->data[l];
    p->sqrraw->data[length - l] = p->sqrmag->data[l];
    p->sqrmag->data[l] *= p->weight->data[l];
    p->sqrmag->data[length - l] = p->sqrmag->data[l];
  }
  p->sqrmag->data[length / 2] = SQR(fftout->data[length / 2]);
  p->sqrraw->data[length / 2] = p->sqrmag->data[length / 2];
  p->sqrmag->data[length / 2] *= p->weight->data[length / 2];
  // get sum of weighted squared mags
  for (l = 0; l < length / 2 + 1; l++) {
    sum += p->sqrmag->data[l];
  }
  sum *= 2;
  // get the real / imag parts of the fft of the squared magnitude
  aubio_fft_do_complex(p->fft, p->sqrmag, fftout);
  yin->data[0] = 1.;
  for (tau = 1; tau < yin->length; tau++) {
    // compute the square differences
    yin->data[tau] = sum - fftout->data[tau];
    // and the cumulative mean normalized difference function
    tmp += yin->data[tau];
    if (tmp != 0) {
      yin->data[tau] *= (smpl_t)tau / tmp;
    } else {
      yin->data[tau] = 1.;
    }
  }
  // find best candidates
  tau = fvec_min_elem(yin);
  if (yin->data[tau] < p->tol) {
    // no interpolation, directly return the period as an integer
    // output->data[0] = tau;
    // return;

    // 3 point quadratic interpolation
    // return fvec_quadratic_peak_pos (yin,tau,1);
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
  if (p->win)
    del_fvec(p->win);
  if (p->fft)
    del_aubio_fft(p->fft);
  if (p->yinfft)
    del_fvec(p->yinfft);
  if (p->sqrmag)
    del_fvec(p->sqrmag);
  if (p->fftout)
    del_fvec(p->fftout);
  if (p->winput)
    del_fvec(p->winput);
  if (p->weight)
    del_fvec(p->weight);
  if (p->sqrraw)
    del_fvec(p->sqrraw);
  if (p->yinraw)
    del_fvec(p->yinraw);
  if (p->wacf)
    del_fvec(p->wacf);
  AUBIO_FREE(p);
}

smpl_t aubio_pitchyinfft_get_confidence(aubio_pitchyinfft_t *o) {
  return 1 - o->yinfft->data[o->peak_pos];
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
