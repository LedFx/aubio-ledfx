/*
  Copyright (C) 2013 Paul Brossier <piem@aubio.org>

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
#include "pitch/pitchspecacf.h"

/** how close to the highest peak of the autocorrelation an earlier one has to
  be to give the period: higher, and noise makes a multiple of the period win;
  lower, and a strong harmonic does */
#define SPECACF_PEAK_RATIO 0.85

/** pitch specacf structure */
struct _aubio_pitchspecacf_t {
  fvec_t *win;       /**< temporal weighting window */
  smpl_t winsum;     /**< sum of the window */
  fvec_t *winput;    /**< windowed input, then as many zeros */
  aubio_fft_t *fft;  /**< fft object to compute*/
  fvec_t *fftout;    /**< Fourier transform output */
  fvec_t *sqrmag;    /**< square magnitudes */
  fvec_t *winacf;    /**< auto correlation function of the window */
  fvec_t *acf;       /**< auto correlation function, without the window's */
  smpl_t tol;        /**< tolerance */
  smpl_t confidence; /**< confidence */
};

/** put the autocorrelation of winput in the first half of fftout. The zeros
  that fill the second half of winput keep its end from wrapping around to its
  start */
static void aubio_pitchspecacf_autocorrelate(aubio_pitchspecacf_t *p) {
  uint_t l, length = p->winput->length;
  const smpl_t *re_im = p->fftout->data;
  smpl_t *sqrmag = p->sqrmag->data;
  // get the real / imag parts of its fft
  aubio_fft_do_complex(p->fft, p->winput, p->fftout);
  // the imaginary part of bin l is in data[length - l]; the first bin and the
  // one at half the sample rate have none. The upper half mirrors the lower, so
  // that the transform below sees the whole, symmetric power spectrum
  sqrmag[0] = SQR(re_im[0]);
  sqrmag[length / 2] = SQR(re_im[length / 2]);
  for (l = 1; l < length / 2; l++) {
    sqrmag[l] = SQR(re_im[l]) + SQR(re_im[length - l]);
    sqrmag[length - l] = sqrmag[l];
  }
  aubio_fft_do_complex(p->fft, p->sqrmag, p->fftout);
}

aubio_pitchspecacf_t *new_aubio_pitchspecacf(uint_t bufsize) {
  aubio_pitchspecacf_t *p;
  uint_t l;

  if (bufsize < 2) {
    AUBIO_ERR("pitchspecacf: got buffer_size %d, but can not be < 2\n",
              bufsize);
    return NULL;
  }
  p = AUBIO_NEW(aubio_pitchspecacf_t);
  if (!p) {
    return NULL;
  }
  p->fft = new_aubio_fft(2 * bufsize);
  if (!p->fft)
    goto beach;
  p->win = new_aubio_window("hanningz", bufsize);
  p->winput = new_fvec(2 * bufsize);
  p->fftout = new_fvec(2 * bufsize);
  p->sqrmag = new_fvec(2 * bufsize);
  // at longer lags less than a tenth of the window's own autocorrelation is
  // left, and dividing by it would mostly raise the noise
  p->winacf = new_fvec((uint_t)(bufsize * 9. / 16.));
  p->acf = new_fvec((uint_t)(bufsize * 9. / 16.));
  if (!p->win || !p->winput || !p->fftout || !p->sqrmag || !p->winacf ||
      !p->acf)
    goto beach;
  for (l = 0; l < bufsize; l++) {
    p->winput->data[l] = p->win->data[l];
  }
  p->winsum = fvec_sum(p->win);
  aubio_pitchspecacf_autocorrelate(p);
  for (l = 0; l < p->winacf->length; l++) {
    p->winacf->data[l] = p->fftout->data[l] / p->fftout->data[0];
  }
  p->tol = 1.;
  p->confidence = 0.;
  return p;

beach:
  del_aubio_pitchspecacf(p);
  return NULL;
}

/** find the highest point of the next stretch above zero that has its peak
  before the end, looking from lag *l on, and leave *l behind that stretch.
  Noise puts more local maxima on the flanks of a peak, so only the highest one
  counts.

  \return its lag, or 0 when there is none */
static uint_t aubio_pitchspecacf_next_peak(const fvec_t *acf, uint_t *l) {
  uint_t best = 0;
  while (*l < acf->length && !(acf->data[*l] > 0))
    (*l)++;
  for (; *l < acf->length && acf->data[*l] > 0; (*l)++) {
    if (!best || acf->data[*l] > acf->data[best])
      best = *l;
  }
  // still rising at the last lag: the peak is somewhere behind it
  return best + 1 < acf->length ? best : 0;
}

void aubio_pitchspecacf_do(aubio_pitchspecacf_t *p, const fvec_t *input,
                           fvec_t *output) {
  uint_t l, start, peak;
  smpl_t mean = 0., energy, height, highest = 0.;
  fvec_t *acf = p->acf;
  output->data[0] = 0.;
  p->confidence = 0.;
  AUBIO_ASSERT_LENGTH(input, p->win->length);
  // a constant offset would lift the whole autocorrelation above zero
  for (l = 0; l < input->length; l++) {
    mean += p->win->data[l] * input->data[l];
  }
  mean /= p->winsum;
  // window the input
  for (l = 0; l < input->length; l++) {
    p->winput->data[l] = p->win->data[l] * (input->data[l] - mean);
  }
  aubio_pitchspecacf_autocorrelate(p);
  energy = p->fftout->data[0];
  if (!(energy > 0))
    return;
  // the window makes the autocorrelation fall with the lag, which moves its
  // peaks to shorter lags: divide by the window's own. Now a sound that repeats
  // has a peak of height 1 at its period
  for (l = 0; l < acf->length; l++) {
    acf->data[l] = p->fftout->data[l] / energy / p->winacf->data[l];
  }
  // leave the peak at lag 0
  for (start = 1; start < acf->length && acf->data[start] > 0; start++)
    ;
  // the multiples of the period have peaks as high as its own, and strong
  // harmonics have lower ones before it: take the first of the high ones
  for (l = start; (peak = aubio_pitchspecacf_next_peak(acf, &l));) {
    height = fvec_quadratic_peak_mag(acf, fvec_quadratic_peak_pos(acf, peak));
    highest = MAX(highest, height);
  }
  for (l = start; (peak = aubio_pitchspecacf_next_peak(acf, &l));) {
    smpl_t period = fvec_quadratic_peak_pos(acf, peak);
    height = fvec_quadratic_peak_mag(acf, period);
    if (height >= (smpl_t)SPECACF_PEAK_RATIO * highest) {
      output->data[0] = period;
      p->confidence = MIN(height, 1);
      return;
    }
  }
}

void del_aubio_pitchspecacf(aubio_pitchspecacf_t *p) {
  if (!p)
    return;
  del_fvec(p->win);
  del_fvec(p->winput);
  del_aubio_fft(p->fft);
  del_fvec(p->sqrmag);
  del_fvec(p->fftout);
  del_fvec(p->winacf);
  del_fvec(p->acf);
  AUBIO_FREE(p);
}

smpl_t aubio_pitchspecacf_get_confidence(const aubio_pitchspecacf_t *o) {
  return o->confidence;
}

void aubio_pitchspecacf_reset(aubio_pitchspecacf_t *p) { p->confidence = 0; }

uint_t aubio_pitchspecacf_set_tolerance(aubio_pitchspecacf_t *p, smpl_t tol) {
  if (!isfinite(tol)) {
    AUBIO_ERR("pitchspecacf: tolerance must be a finite number\n");
    return AUBIO_FAIL;
  }
  p->tol = tol;
  return AUBIO_OK;
}

smpl_t aubio_pitchspecacf_get_tolerance(const aubio_pitchspecacf_t *p) {
  return p->tol;
}
