/*
  Copyright (C) 2003-2017 Paul Brossier <piem@aubio.org>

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
#include "cvec.h"
#include "spectral/fft.h"
#include "pitch/pitchyinfast.h"

/** the difference function has no dip unless it gets below this */
#define PITCHYINFAST_FLAT ((smpl_t)0.99)
/** a difference below this share of the energy is only rounding */
#define PITCHYINFAST_ROUNDING ((smpl_t)3e-6)

struct _aubio_pitchyinfast_t {
  fvec_t *yin;
  smpl_t tol;
  uint_t peak_pos;
  fvec_t *tmpdata;
  fvec_t *sqdiff;
  fvec_t *kernel;
  fvec_t *samples_fft;
  fvec_t *kernel_fft;
  aubio_fft_t *fft;
};

aubio_pitchyinfast_t *new_aubio_pitchyinfast(uint_t bufsize) {
  aubio_pitchyinfast_t *o = AUBIO_NEW(aubio_pitchyinfast_t);

  if (!o) {
    return NULL;
  }
  o->yin = new_fvec(bufsize / 2);
  o->tmpdata = new_fvec(bufsize);
  o->sqdiff = new_fvec(bufsize / 2);
  o->kernel = new_fvec(bufsize);
  o->samples_fft = new_fvec(bufsize);
  o->kernel_fft = new_fvec(bufsize);
  o->fft = new_aubio_fft(bufsize);
  if (!o->yin || !o->tmpdata || !o->sqdiff || !o->kernel || !o->samples_fft ||
      !o->kernel_fft || !o->fft) {
    del_aubio_pitchyinfast(o);
    return NULL;
  }
  o->tol = (smpl_t)0.15;
  o->peak_pos = 0;
  return o;
}

void del_aubio_pitchyinfast(aubio_pitchyinfast_t *o) {
  if (!o)
    return;
  if (o->yin)
    del_fvec(o->yin);
  if (o->tmpdata)
    del_fvec(o->tmpdata);
  if (o->sqdiff)
    del_fvec(o->sqdiff);
  if (o->kernel)
    del_fvec(o->kernel);
  if (o->samples_fft)
    del_fvec(o->samples_fft);
  if (o->kernel_fft)
    del_fvec(o->kernel_fft);
  if (o->fft)
    del_aubio_fft(o->fft);
  AUBIO_FREE(o);
}

/* Give the period at the dip of the difference function in lag pos, or 0 if it
   has none, as aubio_pitchyin_found() does and says why. */
static void aubio_pitchyinfast_found(aubio_pitchyinfast_t *o, uint_t pos,
                                     fvec_t *out) {
  const uint_t found = o->yin->data[pos] < PITCHYINFAST_FLAT;
  o->peak_pos = found ? pos : 0;
  out->data[0] = found ? MAX(fvec_quadratic_peak_pos(o->yin, pos), 2) : 0;
}

void aubio_pitchyinfast_do(aubio_pitchyinfast_t *o, const fvec_t *input,
                           fvec_t *out) {
  // a dip has to be one, whatever the tolerance
  const smpl_t tol = MIN(o->tol, PITCHYINFAST_FLAT);
  fvec_t *yin = o->yin;
  const uint_t length = yin->length;
  uint_t B = o->tmpdata->length;
  uint_t W = o->yin->length; // B / 2
  fvec_t tmp_slice, kernel_ptr;
  uint_t tau;
  sint_t period;
  smpl_t tmp2 = 0., mean, rounding, s0 = 0, s1 = 0, s2 = 0, s3 = 0;
  fvec_t *samples = o->tmpdata;

  if (input->length < B) {
    AUBIO_ERR("pitchyinfast: expected an input of at least %d, got %d\n", B,
              input->length);
    // no period, and no confidence in one
    yin->data[0] = 1;
    o->peak_pos = 0;
    out->data[0] = 0;
    return;
  }
  // An offset changes no difference, but the two sums below, whose difference
  // would then be lost in their rounding. Four sums side by side are faster
  // than one
  for (tau = 0; tau + 4 <= B; tau += 4) {
    s0 += input->data[tau];
    s1 += input->data[tau + 1];
    s2 += input->data[tau + 2];
    s3 += input->data[tau + 3];
  }
  for (; tau < B; tau++) {
    s0 += input->data[tau];
  }
  mean = (s0 + s1 + s2 + s3) / (smpl_t)B;
  for (tau = 0; tau < B; tau++) {
    samples->data[tau] = input->data[tau] - mean;
  }
  // compute r_t(0) + r_t+tau(0)
  s0 = s1 = s2 = s3 = 0;
  for (tau = 0; tau + 4 <= W; tau += 4) {
    s0 += SQR(samples->data[tau]);
    s1 += SQR(samples->data[tau + 1]);
    s2 += SQR(samples->data[tau + 2]);
    s3 += SQR(samples->data[tau + 3]);
  }
  for (; tau < W; tau++) {
    s0 += SQR(samples->data[tau]);
  }
  o->sqdiff->data[0] = s0 + s1 + s2 + s3;
  for (tau = 1; tau < W; tau++) {
    o->sqdiff->data[tau] = o->sqdiff->data[tau - 1];
    o->sqdiff->data[tau] -= SQR(samples->data[tau - 1]);
    o->sqdiff->data[tau] += SQR(samples->data[W + tau - 1]);
  }
  // what the difference of the two sums can be by rounding alone: a share of
  // the energy of the window, which is that of its first half and, from the last
  // lag on, that of the rest
  rounding = o->sqdiff->data[0] + o->sqdiff->data[W - 1];
  for (tau = 2 * W - 1; tau < B; tau++) {
    rounding += SQR(samples->data[tau]);
  }
  rounding *= PITCHYINFAST_ROUNDING;
  fvec_add(o->sqdiff, o->sqdiff->data[0]);
  // compute r_t(tau) = -2.*ifft(fft(samples)*fft(samples[W-1::-1]))
  {
    fvec_t *compmul = o->tmpdata;
    fvec_t *rt_of_tau = o->samples_fft;
    aubio_fft_do_complex(o->fft, samples, o->samples_fft);
    // build kernel, take a copy of first half of samples
    tmp_slice.data = samples->data;
    tmp_slice.length = W;
    kernel_ptr.data = o->kernel->data + 1;
    kernel_ptr.length = W;
    fvec_copy(&tmp_slice, &kernel_ptr);
    // reverse them
    fvec_rev(&kernel_ptr);
    // compute fft(kernel)
    aubio_fft_do_complex(o->fft, o->kernel, o->kernel_fft);
    // compute complex product
    compmul->data[0] = o->kernel_fft->data[0] * o->samples_fft->data[0];
    for (tau = 1; tau < W; tau++) {
      compmul->data[tau] = o->kernel_fft->data[tau] * o->samples_fft->data[tau];
      compmul->data[tau] -=
          o->kernel_fft->data[B - tau] * o->samples_fft->data[B - tau];
    }
    compmul->data[W] = o->kernel_fft->data[W] * o->samples_fft->data[W];
    for (tau = 1; tau < W; tau++) {
      compmul->data[B - tau] =
          o->kernel_fft->data[B - tau] * o->samples_fft->data[tau];
      compmul->data[B - tau] +=
          o->kernel_fft->data[tau] * o->samples_fft->data[B - tau];
    }
    // an odd size has no bin at half the sampling rate: bin W is complex too
    if (B % 2 == 1) {
      compmul->data[W] -=
          o->kernel_fft->data[B - W] * o->samples_fft->data[B - W];
      compmul->data[B - W] =
          o->kernel_fft->data[B - W] * o->samples_fft->data[W];
      compmul->data[B - W] +=
          o->kernel_fft->data[W] * o->samples_fft->data[B - W];
    }
    // compute inverse fft
    aubio_fft_rdo_complex(o->fft, compmul, rt_of_tau);
    // compute square difference r_t(tau) = sqdiff - 2 * r_t_tau[W-1:-1], which
    // rounding can take below zero
    for (tau = 0; tau < W; tau++) {
      const smpl_t diff = o->sqdiff->data[tau] - 2 * rt_of_tau->data[tau + W];
      yin->data[tau] = MAX(diff, 0);
    }
  }

  // now build yin and look for first minimum. As long as the differences are no
  // more than rounding in the mean, as with a tone far too low for the buffer,
  // or before a sound that starts in it, the function is flat
  fvec_zeros(out);
  yin->data[0] = 1.;
  for (tau = 1; tau < length; tau++) {
    tmp2 += yin->data[tau];
    if (tmp2 > (smpl_t)tau * rounding) {
      yin->data[tau] *= (smpl_t)tau / tmp2;
    } else {
      yin->data[tau] = 1.;
    }
    period = (sint_t)(tau - 3);
    if (tau > 4 && (yin->data[period] < tol) &&
        (yin->data[period] < yin->data[period + 1])) {
      aubio_pitchyinfast_found(o, (uint_t)period, out);
      return;
    }
  }
  // use global minimum
  aubio_pitchyinfast_found(o, fvec_min_elem(yin), out);
}

void aubio_pitchyinfast_reset(aubio_pitchyinfast_t *o) {
  /* only for the confidence, 1 before the first sound */
  fvec_zeros(o->yin);
}

smpl_t aubio_pitchyinfast_get_confidence(aubio_pitchyinfast_t *o) {
  return 1 - o->yin->data[o->peak_pos];
}

uint_t aubio_pitchyinfast_set_tolerance(aubio_pitchyinfast_t *o, smpl_t tol) {
  if (!isfinite(tol)) {
    AUBIO_ERR("pitchyinfast: tolerance must be a finite number\n");
    return AUBIO_FAIL;
  }
  o->tol = tol;
  return AUBIO_OK;
}

smpl_t aubio_pitchyinfast_get_tolerance(aubio_pitchyinfast_t *o) {
  return o->tol;
}
