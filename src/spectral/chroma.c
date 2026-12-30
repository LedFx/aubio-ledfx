/*
  Copyright (C) 2026 the aubio-ledfx contributors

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
#include "spectral/chroma.h"

/* 80 Hz to 1 kHz: of 55-2000, 80-1000, 100-3000 and 40-5000 Hz, the best
   for triad matching on 12 excerpts of RWC Popular (2026-12-18) */
#define AUBIO_CHROMA_DEFAULT_FMIN ((smpl_t)80.)
#define AUBIO_CHROMA_DEFAULT_FMAX ((smpl_t)1000.)
#define AUBIO_CHROMA_DEFAULT_A4 ((smpl_t)440.)

struct _aubio_chroma_t {
  uint_t buf_size;
  uint_t samplerate;
  smpl_t fmin, fmax, a4;
  uint_t first, last; /* bins in the range, last excluded */
  uint_t *cls;        /* lower pitch class of each bin in the range */
  smpl_t *w;          /* weight of that class; 1 - w goes to the next */
};

static void aubio_chroma_weights(aubio_chroma_t *o) {
  uint_t j;
  smpl_t df = (smpl_t)o->samplerate / (smpl_t)o->buf_size;
  uint_t nbins = o->buf_size / 2 + 1;
  o->first = (uint_t)CEIL(o->fmin / df);
  if (o->first < 1)
    o->first = 1;
  o->last = (uint_t)FLOOR(o->fmax / df) + 1;
  if (o->last > nbins)
    o->last = nbins;
  if (o->last < o->first)
    o->last = o->first;
  for (j = o->first; j < o->last; j++) {
    /* semitones above C0, a4 at 57 semitones */
    double s = 57. + 12. * log2((double)j * (double)df / (double)o->a4);
    double fl = floor(s);
    sint_t c = (sint_t)fl % 12;
    if (c < 0)
      c += 12;
    o->cls[j - o->first] = (uint_t)c;
    /* triangle one semitone wide: the bin sits between class c (at fl)
       and class c + 1 (at fl + 1) */
    o->w[j - o->first] = (smpl_t)(1. - (s - fl));
  }
}

aubio_chroma_t *new_aubio_chroma(uint_t buf_size, uint_t samplerate) {
  aubio_chroma_t *o;
  uint_t nbins;
  if ((sint_t)buf_size < 2) {
    AUBIO_ERR("chroma: got buf_size %d, but can not be < 2\n", buf_size);
    return NULL;
  }
  if ((sint_t)samplerate < 1) {
    AUBIO_ERR("chroma: got samplerate %d, but can not be < 1\n", samplerate);
    return NULL;
  }
  o = AUBIO_NEW(aubio_chroma_t);
  if (!o)
    return NULL;
  nbins = buf_size / 2 + 1;
  o->cls = AUBIO_ARRAY(uint_t, nbins);
  o->w = AUBIO_ARRAY(smpl_t, nbins);
  if (!o->cls || !o->w) {
    del_aubio_chroma(o);
    return NULL;
  }
  o->buf_size = buf_size;
  o->samplerate = samplerate;
  o->a4 = AUBIO_CHROMA_DEFAULT_A4;
  o->fmin = AUBIO_CHROMA_DEFAULT_FMIN;
  o->fmax = MIN(AUBIO_CHROMA_DEFAULT_FMAX, (smpl_t)samplerate / 2);
  if (o->fmax <= o->fmin)
    o->fmin = o->fmax / 2;
  aubio_chroma_weights(o);
  return o;
}

void del_aubio_chroma(aubio_chroma_t *o) {
  if (!o)
    return;
  if (o->cls)
    AUBIO_FREE(o->cls);
  if (o->w)
    AUBIO_FREE(o->w);
  AUBIO_FREE(o);
}

void aubio_chroma_do(aubio_chroma_t *o, const cvec_t *fftgrain, fvec_t *out) {
  uint_t j, c;
  smpl_t sum[13], peak = 0., mmax = 0.;
  if (fftgrain->length != o->buf_size / 2 + 1 || out->length != 12) {
    AUBIO_ERR("chroma: expected a spectrum of %d bins and an output of 12,"
              " got %d and %d\n",
              o->buf_size / 2 + 1, fftgrain->length, out->length);
    return;
  }
  for (c = 0; c < 13; c++)
    sum[c] = 0.;
  /* the magnitudes are divided by the largest before squaring, so a large
     finite magnitude can not overflow; the output is divided by its own
     peak, so the scale does not change it. NaN, infinite and negative
     magnitudes are left out. */
  for (j = o->first; j < o->last; j++) {
    smpl_t m = fftgrain->norm[j];
    if (m > mmax && isfinite(m))
      mmax = m;
  }
  if (!(mmax > 0)) {
    fvec_zeros(out);
    return;
  }
  for (j = o->first; j < o->last; j++) {
    smpl_t m = fftgrain->norm[j];
    smpl_t p, w;
    if (!(m > 0) || !isfinite(m))
      continue;
    m /= mmax;
    p = m * m;
    c = o->cls[j - o->first];
    w = o->w[j - o->first];
    sum[c] += w * p;
    sum[c + 1] += (1 - w) * p;
  }
  sum[0] += sum[12]; /* B to C wraps */
  for (c = 0; c < 12; c++)
    if (sum[c] > peak)
      peak = sum[c];
  for (c = 0; c < 12; c++)
    out->data[c] = peak > 0 ? sum[c] / peak : (smpl_t)0.;
}

uint_t aubio_chroma_set_range(aubio_chroma_t *o, smpl_t fmin, smpl_t fmax) {
  if (!(fmin > 0) || !(fmax > fmin) || fmax > (smpl_t)o->samplerate / 2) {
    AUBIO_ERR("chroma: range should be 0 < fmin < fmax <= %g Hz, got %g and"
              " %g\n",
              o->samplerate / 2., (double)fmin, (double)fmax);
    return AUBIO_FAIL;
  }
  o->fmin = fmin;
  o->fmax = fmax;
  aubio_chroma_weights(o);
  return AUBIO_OK;
}

smpl_t aubio_chroma_get_fmin(const aubio_chroma_t *o) { return o->fmin; }

smpl_t aubio_chroma_get_fmax(const aubio_chroma_t *o) { return o->fmax; }

uint_t aubio_chroma_set_tuning(aubio_chroma_t *o, smpl_t a4) {
  if (!(a4 >= 400) || !(a4 <= 480)) {
    AUBIO_ERR("chroma: tuning %f Hz is not between 400 and 480\n", (double)a4);
    return AUBIO_FAIL;
  }
  o->a4 = a4;
  aubio_chroma_weights(o);
  return AUBIO_OK;
}

smpl_t aubio_chroma_get_tuning(const aubio_chroma_t *o) { return o->a4; }
