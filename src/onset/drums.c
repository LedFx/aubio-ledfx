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
#include "onset/drums.h"

#if !HAVE_AUBIO_DOUBLE
#define DRUMS_LOG1P log1pf
#define DRUMS_SQRT sqrtf
#else
#define DRUMS_LOG1P log1p
#define DRUMS_SQRT sqrt
#endif

/* the band functions: kick, snare body, snare rattle, hi-hat */
#define DRUMS_NFUNC 4
#define DRUMS_NCLASS 3
static const double drums_lo[DRUMS_NFUNC] = { 30., 150., 2000., 8000. };
static const double drums_hi[DRUMS_NFUNC] = { 120., 400., 6000., 15000. };
/* log compression, for magnitudes of a 1024-point window */
static const double drums_lambda[DRUMS_NFUNC] = { 1., 1., 1., 100. };
/* peak picking, per class: alpha, delta, minimum gap in seconds
   (tuned on E-GMD, 2026-12-18) */
static const double drums_alpha[DRUMS_NCLASS] = { 2.2, 1.5, 1.2 };
static const double drums_delta[DRUMS_NCLASS] = { 0.05, 0., 0.02 };
static const double drums_gap[DRUMS_NCLASS] = { 0.08, 0.08, 0.05 };
#define DRUMS_MEAN_S 0.4
#define DRUMS_NORM_EPS ((smpl_t)1e-3)

struct _aubio_drums_t {
  uint_t buf_size, hop_size, samplerate;
  uint_t lo[DRUMS_NFUNC], hi[DRUMS_NFUNC];  /* bins, hi excluded */
  smpl_t lambda[DRUMS_NFUNC];
  fvec_t *prev;            /* log magnitudes of the previous frame */
  uint_t has_prev;
  uint_t nmean;            /* frames in the means */
  /* running means over the last nmean frames, kept as ring sums */
  fvec_t *hist[DRUMS_NFUNC + DRUMS_NCLASS];
  double sum[DRUMS_NFUNC + DRUMS_NCLASS];
  uint_t pos, filled;
  smpl_t last_odf[DRUMS_NCLASS], last_thr[DRUMS_NCLASS];
  uint_t since[DRUMS_NCLASS];   /* frames since the last hit */
  uint_t gap[DRUMS_NCLASS];     /* minimum frames between hits */
  smpl_t sensitivity;
};

aubio_drums_t *
new_aubio_drums (uint_t buf_size, uint_t hop_size, uint_t samplerate)
{
  aubio_drums_t *o;
  uint_t i, nbins;
  if ((sint_t)buf_size < 2) {
    AUBIO_ERR ("drums: got buf_size %d, but can not be < 2\n", buf_size);
    return NULL;
  }
  if ((sint_t)hop_size < 1) {
    AUBIO_ERR ("drums: got hop_size %d, but can not be < 1\n", hop_size);
    return NULL;
  }
  if ((sint_t)samplerate < 1) {
    AUBIO_ERR ("drums: got samplerate %d, but can not be < 1\n",
        samplerate);
    return NULL;
  }
  o = AUBIO_NEW (aubio_drums_t);
  if (!o) return NULL;
  nbins = buf_size / 2 + 1;
  o->buf_size = buf_size;
  o->hop_size = hop_size;
  o->samplerate = samplerate;
  o->sensitivity = 1.;
  o->nmean = (uint_t)floor (DRUMS_MEAN_S * samplerate / hop_size + .5);
  if (o->nmean < 1) o->nmean = 1;
  o->prev = new_fvec (nbins);
  if (!o->prev) goto beach;
  for (i = 0; i < DRUMS_NFUNC + DRUMS_NCLASS; i++) {
    o->hist[i] = new_fvec (o->nmean);
    if (!o->hist[i]) goto beach;
  }
  for (i = 0; i < DRUMS_NFUNC; i++) {
    double df = (double)samplerate / buf_size;
    uint_t lo = (uint_t)ceil (drums_lo[i] / df);
    uint_t hi = (uint_t)floor (drums_hi[i] / df) + 1;
    if (lo < 1) lo = 1;
    if (hi > nbins) hi = nbins;
    if (lo >= hi) {   /* a band narrower than a bin, or above Nyquist */
      lo = MIN (lo, nbins - 1);
      hi = lo + 1;
    }
    o->lo[i] = lo;
    o->hi[i] = hi;
    /* the same compression whatever the window: magnitudes grow with it */
    o->lambda[i] = (smpl_t)(drums_lambda[i] * 1024. / buf_size);
  }
  for (i = 0; i < DRUMS_NCLASS; i++) {
    uint_t g = (uint_t)floor (drums_gap[i] * samplerate / hop_size + .5);
    o->gap[i] = g;
  }
  aubio_drums_reset (o);
  return o;
beach:
  del_aubio_drums (o);
  return NULL;
}

void
del_aubio_drums (aubio_drums_t *o)
{
  uint_t i;
  if (!o) return;
  if (o->prev) del_fvec (o->prev);
  for (i = 0; i < DRUMS_NFUNC + DRUMS_NCLASS; i++)
    if (o->hist[i]) del_fvec (o->hist[i]);
  AUBIO_FREE (o);
}

void
aubio_drums_reset (aubio_drums_t *o)
{
  uint_t i;
  fvec_zeros (o->prev);
  o->has_prev = 0;
  for (i = 0; i < DRUMS_NFUNC + DRUMS_NCLASS; i++) {
    fvec_zeros (o->hist[i]);
    o->sum[i] = 0.;
  }
  o->pos = 0;
  o->filled = 0;
  for (i = 0; i < DRUMS_NCLASS; i++) {
    o->last_odf[i] = 0.;
    o->last_thr[i] = 0.;
    o->since[i] = UINT_MAX / 2;
  }
}

/* the band flux of function f on this frame, from the previous frame's log
   magnitudes; the caller updates prev afterwards */
static smpl_t
drums_flux (aubio_drums_t *o, const cvec_t *g, uint_t f)
{
  uint_t j, last = g->length - 1;
  smpl_t lam = o->lambda[f], acc = 0.;
  for (j = o->lo[f]; j < o->hi[f]; j++) {
    smpl_t m = g->norm[j], l, p;
    if (!(m > 0)) m = 0.;   /* also NaN */
    l = DRUMS_LOG1P (lam * m);
    /* the largest of the three neighbours in the previous frame */
    p = o->prev->data[j];
    if (j > 0 && o->prev->data[j - 1] > p) p = o->prev->data[j - 1];
    if (j < last && o->prev->data[j + 1] > p) p = o->prev->data[j + 1];
    if (l > p) acc += l - p;
  }
  return acc / (smpl_t)(o->hi[f] - o->lo[f]);
}

/* mean of the ring of series i, before this frame is added */
static smpl_t
drums_mean (const aubio_drums_t *o, uint_t i)
{
  return o->filled ? (smpl_t)(o->sum[i] / o->filled) : (smpl_t)0.;
}

void
aubio_drums_do (aubio_drums_t *o, const cvec_t *fftgrain, fvec_t *out)
{
  smpl_t flux[DRUMS_NFUNC], odf[DRUMS_NCLASS], mean[DRUMS_NFUNC + DRUMS_NCLASS];
  uint_t i, j;
  if (fftgrain->length != o->buf_size / 2 + 1 || out->length != 6) {
    AUBIO_ERR ("drums: expected a spectrum of %d bins and an output of 6,"
        " got %d and %d\n", o->buf_size / 2 + 1, fftgrain->length,
        out->length);
    return;
  }
  for (i = 0; i < DRUMS_NFUNC; i++)
    flux[i] = o->has_prev ? drums_flux (o, fftgrain, i) : (smpl_t)0.;
  /* keep this frame's log magnitudes for the next; only the bands' bins
     and their neighbours are read */
  for (i = 0; i < DRUMS_NFUNC; i++) {
    uint_t a = o->lo[i] > 0 ? o->lo[i] - 1 : 0;
    uint_t b = MIN (o->hi[i] + 1, fftgrain->length);
    for (j = a; j < b; j++) {
      smpl_t m = fftgrain->norm[j];
      if (!(m > 0)) m = 0.;
      o->prev->data[j] = DRUMS_LOG1P (o->lambda[i] * m);
    }
  }
  o->has_prev = 1;
  for (i = 0; i < DRUMS_NFUNC + DRUMS_NCLASS; i++) mean[i] = drums_mean (o, i);
  odf[0] = flux[0];
  odf[1] = DRUMS_SQRT ((flux[1] / (mean[1] + DRUMS_NORM_EPS))
      * (flux[2] / (mean[2] + DRUMS_NORM_EPS)));
  odf[2] = flux[3];
  for (i = 0; i < DRUMS_NCLASS; i++) {
    /* the threshold from the mean of the frames before this one */
    smpl_t m = mean[DRUMS_NFUNC + i];
    smpl_t thr = (smpl_t)drums_delta[i]
      + (smpl_t)drums_alpha[i] * o->sensitivity * m;
    uint_t hit = o->filled > 0 && odf[i] > thr
      && !(o->last_odf[i] > o->last_thr[i]) && o->since[i] >= o->gap[i];
    if (o->since[i] < UINT_MAX / 2) o->since[i]++;
    if (hit) {
      out->data[i] = thr > 0 ? MAX (odf[i] / thr, (smpl_t)1.) : (smpl_t)1.;
      o->since[i] = 0;
    } else {
      out->data[i] = 0.;
    }
    out->data[3 + i] = odf[i] / (m + DRUMS_NORM_EPS);
    o->last_odf[i] = odf[i];
    o->last_thr[i] = thr;
  }
  /* push this frame into the means */
  for (i = 0; i < DRUMS_NFUNC + DRUMS_NCLASS; i++) {
    smpl_t v = i < DRUMS_NFUNC ? flux[i] : odf[i - DRUMS_NFUNC];
    if (o->filled == o->nmean) o->sum[i] -= o->hist[i]->data[o->pos];
    o->hist[i]->data[o->pos] = v;
    o->sum[i] += v;
  }
  o->pos = (o->pos + 1) % o->nmean;
  if (o->filled < o->nmean) o->filled++;
}

uint_t
aubio_drums_set_threshold (aubio_drums_t *o, smpl_t sensitivity)
{
  if (!(sensitivity >= 0.25) || !(sensitivity <= 4.)) {
    AUBIO_ERR ("drums: threshold factor %f is not between 0.25 and 4\n",
        sensitivity);
    return AUBIO_FAIL;
  }
  o->sensitivity = sensitivity;
  return AUBIO_OK;
}

smpl_t
aubio_drums_get_threshold (const aubio_drums_t *o)
{
  return o->sensitivity;
}
