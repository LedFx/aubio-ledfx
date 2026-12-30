/*
  Copyright (C) 2007-2009 Paul Brossier <piem@aubio.org>
                      and Amaury Hazan <ahazan@iua.upf.edu>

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
#include "fmat.h"
#include "fvec.h"
#include "cvec.h"
#include "spectral/filterbank.h"
#include "spectral/filterbank_mel.h"
#include "spectral/filterbank_priv.h"
#include "mathutils.h"

static uint_t aubio_filterbank_check_rate(smpl_t samplerate) {
  if (!isfinite(samplerate) || samplerate <= 0) {
    AUBIO_ERR("filterbank: samplerate should be > 0 and finite, got %g\n",
              (double)samplerate);
    return AUBIO_FAIL;
  }
  return AUBIO_OK;
}

/* refuse what no band can be made of, before anything is changed */
static uint_t aubio_filterbank_check_bands(const fvec_t *freqs,
                                           smpl_t samplerate) {
  uint_t fn;
  if (aubio_filterbank_check_rate(samplerate)) {
    return AUBIO_FAIL;
  }
  for (fn = 0; fn < freqs->length; fn++) {
    const smpl_t freq = freqs->data[fn];
    if (!isfinite(freq) || freq < 0) {
      AUBIO_ERR("filterbank: freqs should be >= 0 and finite, but freqs[%d]"
                " is %g\n",
                fn, (double)freq);
      return AUBIO_FAIL;
    }
    if (fn > 0 && freq < freqs->data[fn - 1]) {
      AUBIO_ERR("filterbank: freqs should be sorted from low to high, but"
                " freqs[%d] is %g, after %g\n",
                fn, (double)freq, (double)freqs->data[fn - 1]);
      return AUBIO_FAIL;
    }
  }
  return AUBIO_OK;
}

static void aubio_filterbank_warn_of_bands(const fvec_t *freqs,
                                           smpl_t samplerate) {
  const smpl_t half = samplerate / 2;
  uint_t fn, above = 0, equal = 0;
  smpl_t first_equal = 0;
  for (fn = 0; fn < freqs->length; fn++) {
    const smpl_t freq = freqs->data[fn];
    if (freq > half) {
      /* half the samplerate, to mel and back, may come out a little higher */
      above += freq > half * (smpl_t)(1 + 1e-5);
    } else if (fn > 0 && freq == freqs->data[fn - 1]) {
      if (!equal) {
        first_equal = freq;
      }
      equal++;
    }
  }
  if (equal) {
    AUBIO_WRN("filterbank: %d of the %d band edges are the same as the one"
              " before, the first at %g Hz\n",
              equal, freqs->length, (double)first_equal);
  }
  if (above) {
    AUBIO_WRN("filterbank: %d of the %d band edges are above samplerate / 2,"
              " %g Hz: the highest is at %g Hz\n",
              above, freqs->length, (double)half,
              (double)freqs->data[freqs->length - 1]);
  }
}

uint_t aubio_filterbank_set_triangle_bands(aubio_filterbank_t *fb,
                                           const fvec_t *freqs,
                                           smpl_t samplerate) {

  fmat_t *filters;
  uint_t n_filters, win_s;
  fvec_t *edges, *fft_freqs;

  uint_t fn;      /* filter counter */
  uint_t bin;     /* bin counter */
  uint_t n_bands; /* number of triangles freqs defines */
  uint_t n_edges; /* number of frequencies that are used */

  smpl_t lower, center, upper, freq;
  smpl_t norm, height, riseInc, downInc;

  if (!fb || !freqs) {
    return AUBIO_FAIL;
  }
  if (aubio_filterbank_check_bands(freqs, samplerate)) {
    return AUBIO_FAIL;
  }
  filters = aubio_filterbank_coeffs_to_update(fb);
  n_filters = filters->height;
  win_s = filters->length;

  /* freqs define the bands of triangular overlapping windows: n frequencies
     give n - 2 triangles. Only the filters freqs has a lower, center and upper
     frequency for are computed; the remaining ones are left to zero */
  n_bands = (freqs->length >= 2) ? freqs->length - 2 : 0;
  n_edges = MIN(n_bands, n_filters) + 2;

  /* before the warnings: without memory, one of them would be taken for the
     reason */
  /* the edges of the bands: a copy, as freqs may be a row of filters, which
     are cleared below */
  edges = new_fvec(n_edges);
  /* lookup table of each bin frequency in hz */
  fft_freqs = new_fvec(win_s);
  if (!edges || !fft_freqs) {
    del_fvec(edges);
    del_fvec(fft_freqs);
    return AUBIO_FAIL;
  }

  /* throw a warning if filterbank object fb is too
     short, or if freqs is too short to fill all of its filters. */
  if (n_bands > n_filters) {
    AUBIO_WRN("not enough filters, %d allocated but %d requested\n", n_filters,
              n_bands);
  }

  if (n_bands < n_filters) {
    AUBIO_WRN("too many filters, %d allocated but %d requested\n", n_filters,
              n_bands);
  }

  aubio_filterbank_warn_of_bands(freqs, samplerate);

  for (fn = 0; fn < n_edges && fn < freqs->length; fn++) {
    edges->data[fn] = freqs->data[fn];
  }

  /* fill fft_freqs lookup table, which assigns the frequency in hz to each bin */
  for (bin = 0; bin < win_s; bin++) {
    fft_freqs->data[bin] =
        aubio_bintofreq((smpl_t)bin, samplerate, (smpl_t)((win_s - 1) * 2));
  }

  /* zeroing of all filters */
  fmat_zeros(filters);

  norm = aubio_filterbank_get_norm(fb);

  /* building each filter table: each bin takes the value of the edge of the
     triangle it lies on, and stays zero outside of the band. Deciding per
     bin, as librosa.filters.mel does (librosa, ISC License, Copyright (c)
     2013--2023, librosa development team), keeps a narrow band right: the
     former loop walked the bins from the lower edge, and gave the first bin
     above it a rising-edge value even when that bin was past the centre or
     past the upper edge, up to several times the height of the triangle.
     The rising and falling values are computed as they were, so wider bands
     keep their exact coefficients. */
  for (fn = 0; fn < n_edges - 2; fn++) {
    lower = edges->data[fn];
    center = edges->data[fn + 1];
    upper = edges->data[fn + 2];

    /* with a norm, each triangle has unit area; an empty band
       (lower == upper) has no bin, and no height */
    if (norm == 0) {
      height = 1;
    } else if (upper > lower) {
      height = 2 / (upper - lower);
    } else {
      height = 0;
    }

    /* slope step sizes; an edge of zero width has no bin on it */
    riseInc = (center > lower) ? height / (center - lower) : 0;
    downInc = (upper > center) ? height / (upper - center) : 0;

    for (bin = 0; bin < win_s; bin++) {
      freq = fft_freqs->data[bin];
      if (freq <= lower || freq >= upper) {
        continue;
      } else if (freq < center) {
        filters->data[fn][bin] = (freq - lower) * riseInc;
      } else {
        filters->data[fn][bin] = (upper - freq) * downInc;
      }
    }
  }

  del_fvec(edges);
  del_fvec(fft_freqs);

  return AUBIO_OK;
}

uint_t aubio_filterbank_set_mel_coeffs_slaney(aubio_filterbank_t *fb,
                                              smpl_t samplerate) {
  /* Malcolm Slaney parameters */
  const double lowestFrequency = 133.3333;
  const double linearSpacing = 66.66666666;
  const double logSpacing = 1.0711703;

  const uint_t linearFilters = 13;
  const uint_t logFilters = 27;
  const uint_t n_filters = linearFilters + logFilters;

  uint_t fn, retval;
  double lastlinearCF;

  /* buffers to compute filter frequencies */
  fvec_t *freqs;

  if (aubio_filterbank_check_rate(samplerate)) {
    return AUBIO_FAIL;
  }

  freqs = new_fvec(n_filters + 2);
  if (!freqs) {
    return AUBIO_FAIL;
  }

  /* first step: fill all the linear filter frequencies */
  for (fn = 0; fn < linearFilters; fn++) {
    freqs->data[fn] = (smpl_t)(lowestFrequency + fn * linearSpacing);
  }
  lastlinearCF = lowestFrequency + (fn - 1) * linearSpacing;

  /* second step: fill all the log filter frequencies */
  for (fn = 0; fn < logFilters + 2; fn++) {
    freqs->data[fn + linearFilters] =
        (smpl_t)(lastlinearCF * pow(logSpacing, fn + 1));
  }

  /* now compute the actual coefficients */
  retval = aubio_filterbank_set_triangle_bands(fb, freqs, samplerate);

  /* destroy vector used to store frequency limits */
  del_fvec(freqs);

  return retval;
}

static uint_t aubio_mel_check_freq(const char_t *who, const char_t *name,
                                   smpl_t freq) {
  if (!isfinite(freq) || freq < 0) {
    AUBIO_ERR("%s: %s should be >= 0 and finite, got %g\n", who, name,
              (double)freq);
    return AUBIO_FAIL;
  }
  return AUBIO_OK;
}

static uint_t aubio_mel_check_range(const char_t *who, smpl_t fmin,
                                    smpl_t fmax) {
  if (fmin >= fmax) {
    AUBIO_ERR("%s: fmin (%g) should be lower than fmax (%g)\n", who,
              (double)fmin, (double)fmax);
    return AUBIO_FAIL;
  }
  return AUBIO_OK;
}

/* the HTK mel scale, mel = 1127 ln(1 + f / 700), in double precision with
   log1p and expm1: aubio_hztomel_htk() and aubio_meltohz_htk() compute it in
   smpl_t, which put the band edges about 1e-5 (relative) away from the exact
   scale (librosa.filters.mel with htk=True) */
static double aubio_filterbank_hztomel_htk(double freq) {
  return 1127. * log1p(freq / 700.);
}

static double aubio_filterbank_meltohz_htk(double mel) {
  return 700. * expm1(mel / 1127.);
}

/* frequencies from fmin to fmax with the same step in mel from each to the
   next. Slaney's scale is computed in smpl_t: in double, the coefficients made
   from it would change */
static void aubio_mel_fill(fvec_t *freqs, smpl_t fmin, smpl_t fmax,
                           uint_t htk) {
  const uint_t steps = MAX(freqs->length - 1, 1);
  uint_t m;
  if (htk) {
    const double start = aubio_filterbank_hztomel_htk((double)fmin);
    const double end = aubio_filterbank_hztomel_htk((double)fmax);
    const double step = (end - start) / (double)steps;
    for (m = 0; m < freqs->length; m++) {
      freqs->data[m] =
          (smpl_t)aubio_filterbank_meltohz_htk(start + step * (double)m);
    }
  } else {
    const smpl_t start = aubio_hztomel(fmin);
    const smpl_t end = aubio_hztomel(fmax);
    const smpl_t step = (end - start) / (smpl_t)steps;
    for (m = 0; m < freqs->length; m++) {
      freqs->data[m] = aubio_meltohz(start + step * (smpl_t)m);
    }
  }
}

uint_t aubio_mel_frequencies(fvec_t *freqs, smpl_t fmin, smpl_t fmax,
                             uint_t htk) {
  if (aubio_mel_check_freq("mel_frequencies", "fmin", fmin) ||
      aubio_mel_check_freq("mel_frequencies", "fmax", fmax) ||
      aubio_mel_check_range("mel_frequencies", fmin, fmax)) {
    return AUBIO_FAIL;
  }
  aubio_mel_fill(freqs, fmin, fmax, htk);
  return AUBIO_OK;
}

static uint_t aubio_filterbank_set_mel(aubio_filterbank_t *fb,
                                       smpl_t samplerate, smpl_t fmin,
                                       smpl_t fmax, uint_t htk) {
  uint_t m, retval;
  fvec_t *freqs;

  if (aubio_filterbank_check_rate(samplerate) ||
      aubio_mel_check_freq("filterbank", "fmin", fmin) ||
      aubio_mel_check_freq("filterbank", "fmax", fmax)) {
    return AUBIO_FAIL;
  }
  if (fmax == 0) {
    fmax = samplerate / 2;
  }
  if (aubio_mel_check_range("filterbank", fmin, fmax)) {
    return AUBIO_FAIL;
  }

  /* the lower edge, the centre and the upper edge of each band */
  freqs = new_fvec(aubio_filterbank_peek_coeffs(fb)->height + 2);
  if (!freqs) {
    return AUBIO_FAIL;
  }
  aubio_mel_fill(freqs, fmin, fmax, htk);
  for (m = 0; m < freqs->length; m++) {
    freqs->data[m] = MIN(freqs->data[m], samplerate / 2);
  }

  retval = aubio_filterbank_set_triangle_bands(fb, freqs, samplerate);

  /* destroy vector used to store frequency limits */
  del_fvec(freqs);
  return retval;
}

uint_t aubio_filterbank_set_mel_coeffs(aubio_filterbank_t *fb,
                                       smpl_t samplerate, smpl_t freq_min,
                                       smpl_t freq_max) {
  return aubio_filterbank_set_mel(fb, samplerate, freq_min, freq_max, 0);
}

uint_t aubio_filterbank_set_mel_coeffs_htk(aubio_filterbank_t *fb,
                                           smpl_t samplerate, smpl_t freq_min,
                                           smpl_t freq_max) {
  return aubio_filterbank_set_mel(fb, samplerate, freq_min, freq_max, 1);
}
