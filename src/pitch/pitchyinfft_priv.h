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
  // last entry of the weighting table (the frequencies have an extra -1 terminator)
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
   c->yin. sqrraw, unless NULL, gets the unweighted squared magnitude. */
static void aubio_yinfft_core_do(aubio_yinfft_core_t *c, const fvec_t *input,
                                 fvec_t *sqrraw) {
  uint_t tau, l;
  uint_t length = c->fftout->length;
  fvec_t *fftout = c->fftout;
  fvec_t *yin = c->yin;
  smpl_t tmp = 0., sum = 0.;
  // window the input
  fvec_weighted_copy(input, c->win, c->winput);
  // get the real / imag parts of its fft
  aubio_fft_do_complex(c->fft, c->winput, fftout);
  // get the squared magnitude spectrum, applying some weight
  c->sqrmag->data[0] = SQR(fftout->data[0]);
  if (sqrraw)
    sqrraw->data[0] = c->sqrmag->data[0];
  c->sqrmag->data[0] *= c->weight->data[0];
  for (l = 1; l < length / 2; l++) {
    c->sqrmag->data[l] = SQR(fftout->data[l]) + SQR(fftout->data[length - l]);
    if (sqrraw) {
      sqrraw->data[l] = c->sqrmag->data[l];
      sqrraw->data[length - l] = c->sqrmag->data[l];
    }
    c->sqrmag->data[l] *= c->weight->data[l];
    c->sqrmag->data[length - l] = c->sqrmag->data[l];
  }
  c->sqrmag->data[length / 2] = SQR(fftout->data[length / 2]);
  if (sqrraw)
    sqrraw->data[length / 2] = c->sqrmag->data[length / 2];
  c->sqrmag->data[length / 2] *= c->weight->data[length / 2];
  // get sum of weighted squared mags
  for (l = 0; l < length / 2 + 1; l++) {
    sum += c->sqrmag->data[l];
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

#endif /* AUBIO_PITCHYINFFT_PRIV_H */
