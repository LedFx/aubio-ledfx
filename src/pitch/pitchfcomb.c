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
#include "cvec.h"
#include "mathutils.h"
#include "musicutils.h"
#include "spectral/fft.h"
#include "pitch/pitchfcomb.h"

/** how many of the spectrum's peaks count: the highest ones */
#define FCOMB_PEAKS 12
/** how many of them, the highest ones, are tried as a harmonic of the pitch, and
  as up to which harmonic */
#define FCOMB_TRIED 6
#define FCOMB_HARMONICS 8
/** power of the lowest peak that counts, over that of the highest: -40 dB */
#define FCOMB_FLOOR ((smpl_t)1e-4)
/** power of the highest peak that is only rounding, over that of the offset:
  -100 dB */
#define FCOMB_ROUNDING ((smpl_t)1e-10)
/** power that a peak's neighbour has at least, over that of the highest peak: 0
  has no logarithm */
#define FCOMB_LEAST ((smpl_t)1e-8)
/** how far a peak may be from a harmonic: this many bins, and this share of its
  frequency, as the harmonics of a string lie a little too high */
#define FCOMB_OFF_BINS ((smpl_t)0.35)
#define FCOMB_OFF_SHARE ((smpl_t)0.01)
/** what a comb loses when all its teeth but one find no peak. Without it an
  octave too low would match every peak as well */
#define FCOMB_MISSING ((smpl_t)0.4)
/** what a pitch an octave higher gains: 0.05, over the logarithm of 2 */
#define FCOMB_OCTAVE ((smpl_t)(0.05 / 0.6931471805599453))
/** the lowest pitch, in bins: two harmonics closer than this are one peak */
#define FCOMB_LOWEST ((smpl_t)1.8)

/** the confidence that a tolerance of 0 asks for */
#define FCOMB_STRICTEST ((smpl_t)0.6)
/** the tolerance of a new object */
#define FCOMB_TOLERANCE ((smpl_t)0.5)

/** a peak of the spectrum */
typedef struct {
  smpl_t bin; /**< its place, between the bins */
  smpl_t mag; /**< its power, then its magnitude over that of the highest */
} aubio_fpeak_t;

struct _aubio_pitchfcomb_t {
  fvec_t *winput;    /**< windowed input */
  fvec_t *win;       /**< the window */
  fvec_t *fftout;    /**< Fourier transform, real and imaginary parts */
  fvec_t *power;     /**< squared magnitudes, one for each bin */
  aubio_fft_t *fft;  /**< fft object */
  smpl_t tol;        /**< tolerance */
  smpl_t confidence; /**< confidence */
};

aubio_pitchfcomb_t *new_aubio_pitchfcomb(uint_t bufsize,
                                         uint_t hopsize UNUSED) {
  aubio_pitchfcomb_t *p = AUBIO_NEW(aubio_pitchfcomb_t);

  if (!p) {
    return NULL;
  }
  p->fft = new_aubio_fft(bufsize);
  if (!p->fft)
    goto beach;
  p->winput = new_fvec(bufsize);
  p->fftout = new_fvec(bufsize);
  p->power = new_fvec(bufsize / 2 + 1);
  p->win = new_aubio_window("hanningz", bufsize);
  if (!p->winput || !p->fftout || !p->power || !p->win)
    goto beach;
  p->tol = FCOMB_TOLERANCE;
  return p;

beach:
  del_aubio_pitchfcomb(p);
  return NULL;
}

/** find the highest peaks of the power spectrum.

  \return how many there are, up to FCOMB_PEAKS, in peaks by rising frequency */
static uint_t aubio_pitchfcomb_peaks(const fvec_t *power,
                                     aubio_fpeak_t *peaks) {
  const smpl_t *w = power->data;
  smpl_t top = 0;
  uint_t k, i, n = 0;
  // the first two bins hold the offset of the sound, spread by the window
  for (k = 2; k + 1 < power->length; k++) {
    top = MAX(top, w[k]);
  }
  // nor is the rounding of an offset a sound, some -140 dB below it
  if (!(top > FCOMB_ROUNDING * (w[0] + w[1])) || !isfinite(top))
    return 0;
  // nor is one so faint that this rounds to 0, some -400 dB in single precision
  if (!(top * FCOMB_LEAST > 0))
    return 0;
  for (k = 2; k + 1 < power->length; k++) {
    smpl_t l, m, r, curve;
    if (!(w[k] > top * FCOMB_FLOOR && w[k] > w[k - 1] && w[k] >= w[k + 1]))
      continue;
    if (n == FCOMB_PEAKS) {
      // full: the lowest one goes
      uint_t lowest = 0;
      for (i = 1; i < n; i++) {
        if (peaks[i].mag < peaks[lowest].mag)
          lowest = i;
      }
      if (w[k] <= peaks[lowest].mag)
        continue;
      n--;
      for (i = lowest; i < n; i++) {
        peaks[i] = peaks[i + 1];
      }
    }
    // the parabola through the logarithms of a peak and its neighbours has its
    // vertex where the tone is. They are kept from being 0
    l = LOG(MAX(w[k - 1], top * FCOMB_LEAST));
    m = LOG(w[k]);
    r = LOG(MAX(w[k + 1], top * FCOMB_LEAST));
    curve = l - 2 * m + r;
    // three nearly equal ones can have the same logarithm, and no vertex
    peaks[n].bin = (smpl_t)k + (curve < 0 ? (l - r) / (2 * curve) : 0);
    peaks[n].mag = w[k];
    n++;
  }
  for (i = 0; i < n; i++) {
    peaks[i].mag = SQRT(peaks[i].mag / top);
  }
  return n;
}

/** lay a comb with its first tooth at bin f over the peaks.

  \param total sum of the magnitudes of the peaks
  \param refined gets the pitch that fits the matched peaks best
  \return how well it fits: the share of the magnitudes at its teeth, less for
  the teeth without a peak, at most 1 */
static smpl_t aubio_pitchfcomb_fit(const aubio_fpeak_t *peaks, uint_t n,
                                   smpl_t total, smpl_t f, smpl_t *refined) {
  smpl_t matched = 0, num = 0, den = 0;
  uint_t i, last = 0, found = 0;
  for (i = 0; i < n; i++) {
    const smpl_t bin = peaks[i].bin;
    const uint_t tooth = (uint_t)(bin / f + (smpl_t)0.5);
    const smpl_t off = ABS(bin - (smpl_t)tooth * f);
    if (tooth < 1 || off >= f / 4 ||
        off >= FCOMB_OFF_BINS + FCOMB_OFF_SHARE * bin)
      continue;
    matched += peaks[i].mag * (1 - 2 * off / f);
    num += peaks[i].mag * (smpl_t)tooth * bin;
    den += peaks[i].mag * (smpl_t)tooth * (smpl_t)tooth;
    if (tooth != last)
      found++;
    last = tooth;
  }
  if (!found)
    return 0;
  *refined = num / den;
  return matched / total - FCOMB_MISSING * (1 - (smpl_t)found / (smpl_t)last);
}

/* input holds a window, as long as the object was made for; a shorter one
   replaces only the start of the last window */
void aubio_pitchfcomb_do(aubio_pitchfcomb_t *p, const fvec_t *input,
                         fvec_t *output) {
  const uint_t length = p->winput->length;
  const smpl_t *re_im = p->fftout->data;
  smpl_t *power = p->power->data;
  aubio_fpeak_t peaks[FCOMB_PEAKS];
  uint_t tried[FCOMB_PEAKS] = {0};
  uint_t k, i, n, c, h;
  smpl_t total = 0, best = 0, pitch = 0;

  output->data[0] = 0;
  p->confidence = 0;
  if (input->length > length) {
    AUBIO_ERR("pitchfcomb: expected an input of at most %d, got %d\n", length,
              input->length);
    return;
  }
  for (k = 0; k < input->length; k++) {
    p->winput->data[k] = p->win->data[k] * input->data[k];
  }
  aubio_fft_do_complex(p->fft, p->winput, p->fftout);
  // the imaginary part of bin k is in re_im[length - k]; the first bin and, in
  // an even length, the one at half the sample rate have none
  power[0] = SQR(re_im[0]);
  for (k = 1; 2 * k < length; k++) {
    power[k] = SQR(re_im[k]) + SQR(re_im[length - k]);
  }
  if (length % 2 == 0)
    power[length / 2] = SQR(re_im[length / 2]);

  n = aubio_pitchfcomb_peaks(p->power, peaks);
  for (i = 0; i < n; i++) {
    total += peaks[i].mag;
  }
  // each of the highest peaks may be any of the first harmonics
  for (c = 0; c < MIN(n, FCOMB_TRIED); c++) {
    uint_t highest = n;
    for (i = 0; i < n; i++) {
      if (!tried[i] && (highest == n || peaks[i].mag > peaks[highest].mag))
        highest = i;
    }
    tried[highest] = 1;
    for (h = 1; h <= FCOMB_HARMONICS; h++) {
      const smpl_t f = peaks[highest].bin / (smpl_t)h;
      smpl_t refined = 0, fit, score;
      if (f < FCOMB_LOWEST)
        break;
      fit = aubio_pitchfcomb_fit(peaks, n, total, f, &refined);
      score = fit + FCOMB_OCTAVE * LOG(f);
      if (refined > 0 && (!(pitch > 0) || score > best)) {
        best = score;
        pitch = refined;
        p->confidence = MIN(MAX(fit, 0), 1);
      }
    }
  }
  if (p->confidence > FCOMB_STRICTEST * (1 - p->tol))
    output->data[0] = pitch;
}

smpl_t aubio_pitchfcomb_get_confidence(const aubio_pitchfcomb_t *p) {
  return p->confidence;
}

uint_t aubio_pitchfcomb_set_tolerance(aubio_pitchfcomb_t *p, smpl_t tol) {
  if (!isfinite(tol)) {
    AUBIO_ERR("pitchfcomb: tolerance must be a finite number\n");
    return AUBIO_FAIL;
  }
  p->tol = tol;
  return AUBIO_OK;
}

smpl_t aubio_pitchfcomb_get_tolerance(const aubio_pitchfcomb_t *p) {
  return p->tol;
}

void aubio_pitchfcomb_reset(aubio_pitchfcomb_t *p) {
  fvec_zeros(p->winput);
  p->confidence = 0;
}

void del_aubio_pitchfcomb(aubio_pitchfcomb_t *p) {
  if (!p)
    return;
  del_fvec(p->fftout);
  del_fvec(p->power);
  del_fvec(p->win);
  del_fvec(p->winput);
  del_aubio_fft(p->fft);
  AUBIO_FREE(p);
}
