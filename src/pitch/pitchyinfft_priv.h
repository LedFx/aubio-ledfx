/*
  Copyright (C) 2003-2013 Paul Brossier <piem@aubio.org>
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

  Private: the spectrally weighted yin function that pitchyinfft and
  pitchpyinfft share. Not installed (see src/meson.build). All of it is
  static: a function in a .c file would become an export of the library.

*/

#ifndef AUBIO_PITCHYINFFT_PRIV_H
#define AUBIO_PITCHYINFFT_PRIV_H

#include "aubio_priv.h"
#include "fvec.h"
#include "cvec.h"
#include "mathutils.h"
#include "spectral/fft.h"

/** buffers of the yin function */
typedef struct {
  fvec_t *win;      /**< temporal weighting window */
  fvec_t *winput;   /**< windowed input */
  fvec_t *sqrmag;   /**< weighted squared magnitude spectrum */
  fvec_t *weight;   /**< spectral weighting window (psychoacoustic model) */
  fvec_t *fftout;   /**< Fourier transform output */
  aubio_fft_t *fft; /**< fft object to compute square difference function */
  fvec_t *yin;      /**< Yin function */
} aubio_yinfft_core_t;

/* the spectral weighting, in dB at each frequency */
// clang-format off
static const double aubio_yinfft_weight_freqs[] = {
     0.,    20.,    25.,   31.5,    40.,    50.,    63.,    80.,   100.,   125.,
   160.,   200.,   250.,   315.,   400.,   500.,   630.,   800.,  1000.,  1250.,
  1600.,  2000.,  2500.,  3150.,  4000.,  5000.,  6300.,  8000.,  9000., 10000.,
 12500., 15000., 20000., 25100., -1.
};

static const double aubio_yinfft_weight_db[] = {
  -75.8,  -70.1,  -60.8,  -52.1,  -44.2,  -37.5,  -31.3,  -25.6,  -20.9,  -16.5,
  -12.6,  -9.60,  -7.00,  -4.70,  -3.00,  -1.80,  -0.80,  -0.20,  -0.00,   0.50,
   1.60,   3.20,   5.40,   7.80,   8.10,   5.30,  -2.40,  -11.1,  -12.8,  -12.2,
  -7.40,  -17.8,  -17.8,  -17.8
};
// clang-format on

/* Create the members of a zeroed c and fill the weighting. On AUBIO_FAIL,
   aubio_yinfft_core_del frees what was made. */
static uint_t aubio_yinfft_core_init(aubio_yinfft_core_t *c, uint_t samplerate,
                                     uint_t bufsize) {
  // last entry of the table (the frequencies have an extra -1 at the end)
  const uint_t last =
      sizeof(aubio_yinfft_weight_db) / sizeof(aubio_yinfft_weight_db[0]) - 1;
  uint_t i, j = 1;
  double freq, a0, a1, f0, f1, w;
  c->fft = new_aubio_fft(bufsize);
  if (!c->fft)
    return AUBIO_FAIL;
  c->win = new_aubio_window("hanningz", bufsize);
  c->winput = new_fvec(bufsize);
  c->fftout = new_fvec(bufsize);
  c->sqrmag = new_fvec(bufsize);
  c->yin = new_fvec(bufsize / 2 + 1);
  c->weight = new_fvec(bufsize / 2 + 1);
  if (!c->win || !c->winput || !c->fftout || !c->sqrmag || !c->yin ||
      !c->weight)
    return AUBIO_FAIL;
  for (i = 0; i < c->weight->length; i++) {
    freq = (double)i / bufsize * samplerate;
    // find the table segment [j - 1, j] holding freq, staying in the table
    while (j < last && freq > aubio_yinfft_weight_freqs[j]) {
      j += 1;
    }
    if (freq >= aubio_yinfft_weight_freqs[last]) {
      // above the table (samplerate > 2 * 25.1kHz): hold its last weight
      w = aubio_yinfft_weight_db[last];
    } else {
      a0 = aubio_yinfft_weight_db[j - 1];
      f0 = aubio_yinfft_weight_freqs[j - 1];
      a1 = aubio_yinfft_weight_db[j];
      f1 = aubio_yinfft_weight_freqs[j];
      if (f0 == f1) { // just in case
        w = a0;
      } else if (f0 == 0) { // y = ax+b
        w = (a1 - a0) / f1 * freq + a0;
      } else {
        w = (a1 - a0) / (f1 - f0) * freq + (a0 - (a1 - a0) / (f1 / f0 - 1.));
      }
    }
    // from dB to linear
    c->weight->data[i] = (smpl_t)pow(10., w * 0.05);
  }
  return AUBIO_OK;
}

/* delete the members of c, any of which may be NULL */
static void aubio_yinfft_core_del(aubio_yinfft_core_t *c) {
  del_fvec(c->win);
  del_aubio_fft(c->fft);
  del_fvec(c->yin);
  del_fvec(c->sqrmag);
  del_fvec(c->fftout);
  del_fvec(c->winput);
  del_fvec(c->weight);
}

/* Compute the cumulative mean normalized difference function of input into
   c->yin. sqrraw gets the unweighted squared magnitude. */
static void aubio_yinfft_core_do(aubio_yinfft_core_t *c, const fvec_t *input,
                                 fvec_t *sqrraw) {
  uint_t tau, l;
  uint_t length = c->fftout->length;
  fvec_t *fftout = c->fftout;
  fvec_t *yin = c->yin;
  const smpl_t *re_im = fftout->data, *weight = c->weight->data;
  smpl_t *raw = sqrraw->data, *sqrmag = c->sqrmag->data;
  smpl_t tmp = 0., sum = 0.;
  // window the input
  fvec_weighted_copy(input, c->win, c->winput);
  // get the real / imag parts of its fft
  aubio_fft_do_complex(c->fft, c->winput, fftout);
  // get the squared magnitude spectrum, and apply some weight to it. The upper
  // halves mirror the lower. One loop for each step, as the compiler can't use
  // vector instructions when they are in one
  raw[0] = SQR(re_im[0]);
  for (l = 1; l < length / 2; l++) {
    raw[l] = SQR(re_im[l]) + SQR(re_im[length - l]);
  }
  raw[length / 2] = SQR(re_im[length / 2]);
  for (l = 0; l < length / 2 + 1; l++) {
    sqrmag[l] = raw[l] * weight[l];
  }
  for (l = 1; l < length / 2; l++) {
    raw[length - l] = raw[l];
  }
  for (l = 1; l < length / 2; l++) {
    sqrmag[length - l] = sqrmag[l];
  }
  // get sum of weighted squared mags
  for (l = 0; l < length / 2 + 1; l++) {
    sum += sqrmag[l];
  }
  sum *= 2;
  // get the real / imag parts of the fft of the squared magnitude
  aubio_fft_do_complex(c->fft, c->sqrmag, fftout);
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
}

/** what finds the exact period of a low note, see aubio_yinfft_refiner_do() */
typedef struct {
  fvec_t *sqrraw; /**< unweighted squared magnitude spectrum of the last input,
                     which aubio_yinfft_core_do() fills */
  fvec_t *yinraw; /**< yin function without the spectral weighting */
  fvec_t *wacf;   /**< autocorrelation of the window */
} aubio_yinfft_refiner_t;

// the highest value of the unweighted yin function at a dip that the
// refinement below uses (see aubio_yinfft_refiner_do)
#define YINFFT_REFINE_THRESHOLD ((smpl_t)0.3)

// The linear autocorrelation of the window, normalised to 1 at lag 0, for
// lags 0 to win->length / 2, computed with a zero-padded FFT.
static fvec_t *new_aubio_yinfft_window_acf(const fvec_t *win) {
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

/* Create the members of a zeroed r, for an initialised c. On AUBIO_FAIL,
   aubio_yinfft_refiner_del frees what was made. */
static uint_t aubio_yinfft_refiner_init(aubio_yinfft_refiner_t *r,
                                        const aubio_yinfft_core_t *c) {
  r->sqrraw = new_fvec(c->win->length);
  r->yinraw = new_fvec(c->win->length / 2 + 1);
  if (!r->sqrraw || !r->yinraw)
    return AUBIO_FAIL;
  r->wacf = new_aubio_yinfft_window_acf(c->win);
  return r->wacf ? AUBIO_OK : AUBIO_FAIL;
}

/* delete the members of r, any of which may be NULL */
static void aubio_yinfft_refiner_del(aubio_yinfft_refiner_t *r) {
  del_fvec(r->sqrraw);
  del_fvec(r->yinraw);
  del_fvec(r->wacf);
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
static smpl_t aubio_yinfft_refiner_do(aubio_yinfft_refiner_t *r,
                                      aubio_yinfft_core_t *c, uint_t tau,
                                      smpl_t period) {
  fvec_t *yin = r->yinraw;
  smpl_t *spec = r->sqrraw->data;
  const smpl_t *acf = c->fftout->data;
  const uint_t length = r->sqrraw->length;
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
  aubio_fft_do_complex(c->fft, r->sqrraw, c->fftout);
  // cumulative mean normalised difference, up to hi + 1
  yin->data[0] = 1.;
  for (l = 1; l <= hi + 1; l++) {
    d = acf[0] - acf[l] / r->wacf->data[l];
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

#endif /* AUBIO_PITCHYINFFT_PRIV_H */
