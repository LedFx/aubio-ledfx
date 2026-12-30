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

/* The note finding (folded octave, circular blur, peaks with a fractional
   position, notes held from frame to frame) follows ColorChord's
   notefinder.c and embeddednf.c (Charles Lohr et al.,
   https://github.com/cnlohr/colorchord, CC0, MIT or NewBSD). No code was
   copied: this is a new implementation on aubio's FFT. */

#include "aubio_priv.h"
#include "fvec.h"
#include "cvec.h"
#include "notes/notefinder.h"
#include "notes/notefinder_nn_weights.h"

#define NB AUBIO_NOTEFINDER_NBANDS
#define BPO AUBIO_NOTEFINDER_BPO
#define MAXN AUBIO_NOTEFINDER_MAXNOTES
#define NCLASS 12
/* band 90 is A4: 45 semitones above C1, 2 bands a semitone */
#define BAND_A4 90
#define DB_RANGE 80.
#define MIN_AMP ((smpl_t)0.02)

#define FRONTEND_DSP 0
#define FRONTEND_NN 1

/* the network's inputs: linear bins, NFNN_DLIN Hz apart, and their level */
#define NLIN (NFNN_NIN - 1)
/* a spectral magnitude over this, or not finite, is left out: its square
   would overflow. Audio within aubio_pvoc's own limit stays far below */
#define NORM_MAX ((smpl_t)1e15)

struct _aubio_notefinder_t {
  uint_t buf_size;
  uint_t samplerate;
  smpl_t a4, fmin, fmax;
  uint_t kmin, kmax; /* bands folded, kmax excluded */
  /* each band's weights over the FFT bins: w[woff[k] .. + wlen[k]] from
     bin wstart[k] */
  uint_t wstart[NB], wlen[NB], woff[NB];
  smpl_t *w;
  smpl_t pnorm;       /* divides the power: a full scale sine
                         reads about 1 */
  smpl_t p[NB];       /* band power */
  smpl_t spec[NB];    /* relative dB, 0 to 1 */
  smpl_t level;       /* loudest band, dB */
  smpl_t fstate[BPO]; /* smoothed folded octave */
  smpl_t g[BPO];      /* blurred */
  smpl_t folded[BPO]; /* g / max */
  smpl_t act[NCLASS];
  uint_t frontend;
  uint_t started;
  /* the network's linear bins: weights over the FFT bins, as for the
     bands */
  uint_t lstart[NLIN], llen[NLIN], loff[NLIN];
  smpl_t *lw;
  float nn_g[NFNN_LAYERS][NFNN_G]; /* the network's state */
  /* parameters */
  smpl_t threshold, release, attack, smoothing, blur, contrast, exponent, jump,
      combine, slow, silence;
  /* notes */
  smpl_t pos[MAXN], amp[MAXN], samp[MAXN];
  uint_t id[MAXN];
  uint_t next_id;
  uint_t count;
};

static double nf_band_freq(const aubio_notefinder_t *o, double k) {
  return (double)o->a4 * pow(2., (k - BAND_A4) / (double)BPO);
}

/* the band weights: a triangle one band wide on each side of the band's
   centre, in log frequency, over the FFT bins under it, summing to 1; a
   band with fewer than two bins under its triangle takes the power at its
   centre, interpolated between the two nearest bins. Returns new weights, and
   where each band's are in start, len and off, or NULL without memory */
static smpl_t *nf_weights(const aubio_notefinder_t *o, uint_t *start,
                          uint_t *len, uint_t *off) {
  uint_t k, j, nbins = o->buf_size / 2 + 1, total = 0;
  double df = (double)o->samplerate / (double)o->buf_size;
  uint_t interp[NB];
  smpl_t *w;
  for (k = 0; k < NB; k++) {
    double fc = nf_band_freq(o, k), fl = nf_band_freq(o, k - 1.),
           fh = nf_band_freq(o, k + 1.);
    /* the bins strictly inside (fl, fh) */
    /* limited before the conversion: with a window of many seconds a bin
       number does not fit a uint_t */
    uint_t j0 = (uint_t)MIN(floor(fl / df), (double)nbins) + 1;
    uint_t j1 = (uint_t)MIN(ceil(fh / df), (double)nbins) - 1;
    interp[k] = 0;
    if (fc / df + 1 >= (double)(nbins - 1)) {
      start[k] = 0;
      len[k] = 0;
    } else if (j1 >= j0 + 1) {
      if (j1 > nbins - 1)
        j1 = nbins - 1;
      start[k] = j0;
      len[k] = j1 - j0 + 1;
    } else {
      start[k] = (uint_t)floor(fc / df);
      len[k] = 2;
      interp[k] = 1;
    }
    off[k] = total;
    total += len[k];
  }
  w = AUBIO_ARRAY(smpl_t, total > 0 ? total : 1);
  if (!w)
    return NULL;
  for (k = 0; k < NB; k++) {
    double fc = nf_band_freq(o, k), sum = 0.;
    smpl_t *wk = w + off[k];
    if (len[k] == 0)
      continue;
    if (interp[k]) {
      double t = fc / df - (double)start[k];
      wk[0] = (smpl_t)(1. - t);
      wk[1] = (smpl_t)t;
      continue;
    }
    for (j = 0; j < len[k]; j++) {
      double f = (double)(start[k] + j) * df;
      double v = f > 0 ? 1. - fabs(BPO * log2(f / fc)) : 0.;
      wk[j] = (smpl_t)(v > 0 ? v : 0);
      sum += (double)wk[j];
    }
    if (sum > 0)
      for (j = 0; j < len[k]; j++)
        wk[j] /= (smpl_t)sum;
  }
  return w;
}

/* the linear bins' weights: a triangle one step wide on each side of the
   bin's centre over the FFT bins under it, summing to 1. The step is
   NFNN_DLIN Hz at A4 = 440 Hz and follows the tuning, so that the network
   finds a note where it learned it (scripts/notefinder/inputs.py) */
static smpl_t *nf_lin_weights(const aubio_notefinder_t *o, uint_t *start,
                              uint_t *len, uint_t *off) {
  uint_t j, i, nbins = o->buf_size / 2 + 1, total = 0;
  double df = (double)o->samplerate / (double)o->buf_size;
  double step = NFNN_DLIN * ((double)o->a4 / 440.);
  smpl_t *w;
  for (j = 0; j < NLIN; j++) {
    double lo = ceil(j * step / df), hi = floor((j + 2) * step / df);
    if (hi > nbins - 1)
      hi = nbins - 1;
    start[j] = hi >= lo ? (uint_t)lo : 0;
    len[j] = hi >= lo ? (uint_t)(hi - lo) + 1 : 0;
    off[j] = total;
    total += len[j];
  }
  w = AUBIO_ARRAY(smpl_t, total > 0 ? total : 1);
  if (!w)
    return NULL;
  for (j = 0; j < NLIN; j++) {
    double sum = 0.;
    smpl_t *wj = w + off[j];
    for (i = 0; i < len[j]; i++) {
      double v = 1. - fabs((start[j] + i) * df / step - (j + 1));
      wj[i] = (smpl_t)(v > 0 ? v : 0);
      sum += (double)wj[i];
    }
    if (sum > 0)
      for (i = 0; i < len[j]; i++)
        wj[i] /= (smpl_t)sum;
  }
  return w;
}

/* the weights of both front ends for a tuning. Without the memory for both,
   the old weights, their places and the old tuning all stay */
static uint_t nf_tune(aubio_notefinder_t *o, smpl_t a4) {
  uint_t wstart[NB], wlen[NB], woff[NB];
  uint_t lstart[NLIN], llen[NLIN], loff[NLIN];
  smpl_t *w, *lw, old = o->a4;
  o->a4 = a4;
  w = nf_weights(o, wstart, wlen, woff);
  lw = nf_lin_weights(o, lstart, llen, loff);
  if (!w || !lw) {
    if (w)
      AUBIO_FREE(w);
    if (lw)
      AUBIO_FREE(lw);
    o->a4 = old;
    return AUBIO_FAIL;
  }
  if (o->w)
    AUBIO_FREE(o->w);
  if (o->lw)
    AUBIO_FREE(o->lw);
  o->w = w;
  o->lw = lw;
  memcpy(o->wstart, wstart, sizeof(wstart));
  memcpy(o->wlen, wlen, sizeof(wlen));
  memcpy(o->woff, woff, sizeof(woff));
  memcpy(o->lstart, lstart, sizeof(lstart));
  memcpy(o->llen, llen, sizeof(llen));
  memcpy(o->loff, loff, sizeof(loff));
  return AUBIO_OK;
}

static void nf_range_bands(aubio_notefinder_t *o) {
  double kmin = BAND_A4 + BPO * log2((double)o->fmin / (double)o->a4);
  double kmax = BAND_A4 + BPO * log2((double)o->fmax / (double)o->a4);
  sint_t a = (sint_t)ceil(kmin - 1e-9), b = (sint_t)floor(kmax + 1e-9) + 1;
  /* at least one band: the first at or above fmin, or the last of all */
  if (a < 0)
    a = 0;
  if (a > NB - 1)
    a = NB - 1;
  if (b > NB)
    b = NB;
  if (b < a + 1)
    b = a + 1;
  o->kmin = (uint_t)a;
  o->kmax = (uint_t)b;
}

/* a front end, and the tracker's parameters chosen with it on the
   validation sets (see the pull request that added them) */
static void nf_frontend_defaults(aubio_notefinder_t *o, uint_t frontend) {
  o->frontend = frontend;
  if (frontend == FRONTEND_NN) {
    o->threshold = (smpl_t)0.1;
    o->attack = (smpl_t)0.3;
    o->release = (smpl_t)0.6;
    o->jump = 0.75;
    o->silence = -90.;
  } else {
    o->threshold = (smpl_t)0.05;
    o->attack = (smpl_t)0.7;
    o->release = (smpl_t)0.4;
    o->jump = 1.;
    o->silence = -80.;
  }
}

aubio_notefinder_t *new_aubio_notefinder(uint_t buf_size, uint_t samplerate) {
  aubio_notefinder_t *o;
  if ((sint_t)buf_size < 2) {
    AUBIO_ERR("notefinder: got buf_size %d, but can not be < 2\n", buf_size);
    return NULL;
  }
  if ((sint_t)samplerate < 1) {
    AUBIO_ERR("notefinder: got samplerate %d, but can not be < 1\n",
              samplerate);
    return NULL;
  }
  o = AUBIO_NEW(aubio_notefinder_t);
  if (!o)
    return NULL;
  o->buf_size = buf_size;
  o->samplerate = samplerate;
  o->fmin = 100.;
  o->fmax = MIN((smpl_t)1500., (smpl_t)samplerate / 2);
  if (o->fmax <= o->fmin)
    o->fmin = o->fmax / 2;
  o->smoothing = 0.5;
  o->blur = (smpl_t)0.3;
  o->contrast = 2.;
  o->exponent = 0.5;
  o->combine = 0.5;
  o->slow = (smpl_t)0.1;
  nf_frontend_defaults(o, FRONTEND_NN);
  o->pnorm = (smpl_t)(1. / ((double)buf_size * buf_size / 16.));
  if (nf_tune(o, 440.) != AUBIO_OK) {
    del_aubio_notefinder(o);
    return NULL;
  }
  nf_range_bands(o);
  aubio_notefinder_reset(o);
  return o;
}

void aubio_notefinder_reset(aubio_notefinder_t *o) {
  uint_t i;
  for (i = 0; i < NB; i++)
    o->p[i] = o->spec[i] = 0.;
  for (i = 0; i < BPO; i++)
    o->fstate[i] = o->g[i] = o->folded[i] = 0.;
  for (i = 0; i < NCLASS; i++)
    o->act[i] = 0.;
  for (i = 0; i < MAXN; i++) {
    o->pos[i] = -1.;
    o->amp[i] = o->samp[i] = 0.;
    o->id[i] = 0;
  }
  for (i = 0; i < NFNN_LAYERS * NFNN_G; i++)
    o->nn_g[i / NFNN_G][i % NFNN_G] = 0.f;
  o->next_id = 1;
  o->count = 0;
  o->started = 0;
  o->level = -200.;
}

void del_aubio_notefinder(aubio_notefinder_t *o) {
  if (!o)
    return;
  if (o->w)
    AUBIO_FREE(o->w);
  if (o->lw)
    AUBIO_FREE(o->lw);
  AUBIO_FREE(o);
}

/* the power p of n bands or bins, each the weighted sum over the FFT bins
   w[off[k] .. + len[k]] from bin start[k], and in relative dB, 0 to 1;
   returns the loudest in dB */
static smpl_t nf_rel_db(const aubio_notefinder_t *o, const cvec_t *fftgrain,
                        uint_t n, const uint_t *start, const uint_t *len,
                        const uint_t *off, const smpl_t *w, smpl_t *p,
                        smpl_t *rel) {
  uint_t k, j;
  smpl_t pmax = 0.;
  double lmax;
  for (k = 0; k < n; k++) {
    smpl_t s = 0.;
    const smpl_t *wk = w + off[k], *x = fftgrain->norm + start[k];
    for (j = 0; j < len[k]; j++) {
      smpl_t m = x[j];
      if (!(m > 0 && m < NORM_MAX))
        continue; /* NaN too */
      s += wk[j] * m * m;
    }
    s *= o->pnorm;
    p[k] = s;
    if (s > pmax)
      pmax = s;
  }
  lmax = 10. * log10((double)pmax + 1e-30);
  for (k = 0; k < n; k++) {
    double db = 10. * log10((double)p[k] + 1e-30) - lmax;
    double v = (db + DB_RANGE) / DB_RANGE;
    rel[k] = (smpl_t)(pmax > 0 ? (v < 0 ? 0 : (v > 1 ? 1 : v)) : 0);
  }
  return (smpl_t)(lmax < -200. ? -200. : lmax);
}

/* bands, relative dB and the folded octave */
static void nf_bands(aubio_notefinder_t *o, const cvec_t *fftgrain) {
  uint_t k, b;
  smpl_t f[BPO], gmax = 0.;
  smpl_t half = o->exponent / 2;
  uint_t nfold = o->kmax - o->kmin;
  o->level = nf_rel_db(o, fftgrain, NB, o->wstart, o->wlen, o->woff, o->w, o->p,
                       o->spec);
  if (o->level < o->silence) {
    /* nothing to fold, and the sound before is forgotten: divided by the
       largest band, what the smoothing keeps would show it at full scale
       until it is 0, which rounding can put off for good */
    for (b = 0; b < BPO; b++)
      o->fstate[b] = o->g[b] = o->folded[b] = 0;
    o->started = 0;
    return;
  }
  /* fold, with the first and last octave of the range tapered */
  for (b = 0; b < BPO; b++)
    f[b] = 0.;
  for (k = o->kmin; k < o->kmax; k++) {
    smpl_t t = 1., q;
    uint_t from = k - o->kmin, to = o->kmax - 1 - k;
    if (nfold >= 2 * BPO) {
      if (from < BPO)
        t = (smpl_t)(from + 1) / BPO;
      if (to < BPO)
        t = (smpl_t)(to + 1) / BPO;
    }
    q = o->p[k] > 0 ? POW(o->p[k], half) : 0;
    f[k % BPO] += t * q;
  }
  for (b = 0; b < BPO; b++) {
    o->fstate[b] = o->started
                       ? o->smoothing * o->fstate[b] + (1 - o->smoothing) * f[b]
                       : f[b];
  }
  for (b = 0; b < BPO; b++) {
    smpl_t l = o->fstate[(b + BPO - 1) % BPO], r = o->fstate[(b + 1) % BPO];
    o->g[b] = (1 - o->blur) * o->fstate[b] + o->blur * (l + r) / 2;
    if (o->g[b] > gmax)
      gmax = o->g[b];
  }
  for (b = 0; b < BPO; b++)
    o->folded[b] = gmax > 0 ? o->g[b] / gmax : 0;
  o->started = 1;
}

/* the fractional offset of the peak at band b of g, -0.5 to 0.5 bands */
static smpl_t nf_offset(const smpl_t *g, uint_t b) {
  smpl_t l = g[(b + BPO - 1) % BPO], c = g[b], r = g[(b + 1) % BPO];
  smpl_t d = l - 2 * c + r, off;
  if (!(d < 0))
    return 0.;
  off = (smpl_t)0.5 * (l - r) / d;
  if ((double)off > 0.5)
    off = 0.5;
  if ((double)off < -0.5)
    off = -0.5;
  return off;
}

static smpl_t nf_wrap(smpl_t x) {
  while (x >= NCLASS)
    x -= NCLASS;
  while (x < 0)
    x += NCLASS;
  return x;
}

/* signed distance from a to b on the circle of 12 */
static smpl_t nf_cdiff(smpl_t a, smpl_t b) {
  smpl_t d = b - a;
  while (d > NCLASS / 2)
    d -= NCLASS;
  while (d < -NCLASS / 2)
    d += NCLASS;
  return d;
}

/* follow the notes from up to 12 candidates: position, strength */
static void nf_track(aubio_notefinder_t *o, uint_t nc, const smpl_t *cpos,
                     const smpl_t *cstr, fvec_t *out) {
  uint_t i, j, order[NCLASS], hit[MAXN];
  for (i = 0; i < MAXN; i++)
    hit[i] = 0;
  /* strongest first */
  for (i = 0; i < nc; i++)
    order[i] = i;
  for (i = 1; i < nc; i++) {
    uint_t v = order[i];
    j = i;
    while (j > 0 && cstr[order[j - 1]] < cstr[v]) {
      order[j] = order[j - 1];
      j--;
    }
    order[j] = v;
  }
  for (i = 0; i < nc; i++) {
    uint_t c = order[i];
    sint_t best = -1, freeslot = -1;
    smpl_t bestd = o->jump;
    for (j = 0; j < MAXN; j++) {
      smpl_t d;
      if (o->id[j] == 0) {
        if (freeslot < 0)
          freeslot = (sint_t)j;
        continue;
      }
      if (hit[j])
        continue;
      d = ABS(nf_cdiff(o->pos[j], cpos[c]));
      if (d <= bestd) {
        bestd = d;
        best = (sint_t)j;
      }
    }
    if (best >= 0) {
      o->pos[best] =
          nf_wrap(o->pos[best] + o->attack * nf_cdiff(o->pos[best], cpos[c]));
      o->amp[best] += o->attack * (cstr[c] - o->amp[best]);
      hit[best] = 1;
    } else if (freeslot >= 0) {
      o->pos[freeslot] = cpos[c];
      o->amp[freeslot] = o->attack * cstr[c];
      o->samp[freeslot] = 0.;
      o->id[freeslot] = o->next_id++;
      if (o->next_id == 0)
        o->next_id = 1;
      hit[freeslot] = 1;
    }
  }
  for (j = 0; j < MAXN; j++) {
    if (o->id[j] != 0 && !hit[j])
      o->amp[j] *= 1 - o->release;
  }
  /* join notes closer than the combine distance into the stronger */
  for (i = 0; i < MAXN; i++) {
    if (o->id[i] == 0)
      continue;
    for (j = i + 1; j < MAXN; j++) {
      uint_t a, b;
      smpl_t wa, wb;
      if (o->id[j] == 0)
        continue;
      if (ABS(nf_cdiff(o->pos[i], o->pos[j])) > o->combine)
        continue;
      a = o->amp[i] >= o->amp[j] ? i : j;
      b = a == i ? j : i;
      wa = o->amp[a];
      wb = o->amp[b];
      if (wa + wb > 0)
        o->pos[a] = nf_wrap(o->pos[a] +
                            wb / (wa + wb) * nf_cdiff(o->pos[a], o->pos[b]));
      if (o->samp[b] > o->samp[a])
        o->samp[a] = o->samp[b];
      o->pos[b] = -1.;
      o->amp[b] = o->samp[b] = 0.;
      o->id[b] = 0;
      if (b == i)
        break;
    }
  }
  o->count = 0;
  fvec_zeros(out);
  for (j = 0; j < MAXN; j++) {
    uint_t c;
    if (o->id[j] == 0)
      continue;
    o->samp[j] += o->slow * (o->amp[j] - o->samp[j]);
    if (o->amp[j] < MIN_AMP) {
      o->pos[j] = -1.;
      o->amp[j] = o->samp[j] = 0.;
      o->id[j] = 0;
      continue;
    }
    o->count++;
    c = (uint_t)FLOOR(o->pos[j] + (smpl_t)0.5) % NCLASS;
    if (o->amp[j] > out->data[c])
      out->data[c] = o->amp[j];
  }
}

static uint_t nf_check(const aubio_notefinder_t *o, const cvec_t *fftgrain,
                       const fvec_t *out) {
  if (fftgrain->length != o->buf_size / 2 + 1 || out->length != NCLASS) {
    AUBIO_ERR("notefinder: expected a spectrum of %d bins and an output"
              " of 12, got %d and %d\n",
              o->buf_size / 2 + 1, fftgrain->length, out->length);
    return 0;
  }
  return 1;
}

/* the candidates of the dsp front end: peaks of the folded octave */
static uint_t nf_dsp_candidates(aubio_notefinder_t *o, smpl_t *cpos,
                                smpl_t *cstr) {
  uint_t b, nc = 0;
  smpl_t mean = 0.;
  for (b = 0; b < NCLASS; b++)
    o->act[b] = 0.;
  for (b = 0; b < BPO; b++)
    mean += o->g[b];
  mean /= BPO;
  if (!(mean > 0) || o->level < o->silence)
    return 0;
  for (b = 0; b < BPO; b++) {
    smpl_t c = o->g[b], l = o->g[(b + BPO - 1) % BPO], r = o->g[(b + 1) % BPO],
           s, p;
    uint_t cls;
    if (!(c > l && c >= r))
      continue;
    s = (c / mean - 1) / (o->contrast - 1);
    if (s > 1)
      s = 1;
    if (!(s > 0))
      continue;
    p = nf_wrap(((smpl_t)b + nf_offset(o->g, b)) / 2);
    cls = (uint_t)FLOOR(p + (smpl_t)0.5) % NCLASS;
    if (s > o->act[cls])
      o->act[cls] = s;
    if (s < o->threshold || nc >= NCLASS)
      continue;
    cpos[nc] = p;
    cstr[nc] = s;
    nc++;
  }
  return nc;
}

/* the candidates from 12 activations: each class over the threshold, at
   the folded octave's peak near it */
static uint_t nf_act_candidates(aubio_notefinder_t *o, const smpl_t *act,
                                smpl_t *cpos, smpl_t *cstr) {
  uint_t c, nc = 0;
  for (c = 0; c < NCLASS; c++) {
    smpl_t a = act[c], off = 0.;
    uint_t b = 2 * c;
    if (!(a >= 0))
      a = 0;
    if (a > 1)
      a = 1;
    o->act[c] = a;
    if (a < o->threshold || o->level < o->silence)
      continue;
    if (o->g[b] >= o->g[(b + BPO - 1) % BPO] && o->g[b] >= o->g[(b + 1) % BPO])
      off = nf_offset(o->g, b) / 2;
    cpos[nc] = nf_wrap((smpl_t)c + off);
    cstr[nc] = a;
    nc++;
  }
  return nc;
}

/* the network, one hop (src/nn, its tables in notefinder_nn_weights.h):
   the linear bins and their level, standardised, a ReLU layer, the GRU
   layers and 12 sigmoids */
static void nf_nn(aubio_notefinder_t *o, const cvec_t *fftgrain, smpl_t *act) {
  uint_t i;
  smpl_t p[NLIN], rel[NLIN], level;
  float x[NFNN_NIN], h1[NFNN_H], y[NCLASS];
  float scratch[AUBIO_NN_GRU_SCRATCH(NFNN_G)];
  const float *h = h1;
  level =
      nf_rel_db(o, fftgrain, NLIN, o->lstart, o->llen, o->loff, o->lw, p, rel);
  for (i = 0; i < NLIN; i++)
    x[i] = (float)rel[i];
  x[NLIN] = level < -100 ? -100.f : (level > 0 ? 0.f : (float)level);
  aubio_nn_scale(&nfnn_scale, x, x);
  aubio_nn_dense(&nfnn_fc1, x, h1);
  aubio_nn_relu(h1, NFNN_H);
  for (i = 0; i < NFNN_LAYERS; i++) {
    aubio_nn_gru_step(&nfnn_gru[i], h, o->nn_g[i], scratch);
    h = o->nn_g[i];
  }
  aubio_nn_dense(&nfnn_out, h, y);
  for (i = 0; i < NCLASS; i++)
    act[i] = (smpl_t)aubio_nn_sigmoidf(y[i]);
}

void aubio_notefinder_do(aubio_notefinder_t *o, const cvec_t *fftgrain,
                         fvec_t *out) {
  smpl_t cpos[NCLASS], cstr[NCLASS];
  uint_t nc;
  if (!nf_check(o, fftgrain, out))
    return;
  nf_bands(o, fftgrain);
  if (o->frontend == FRONTEND_NN) {
    smpl_t act[NCLASS];
    nf_nn(o, fftgrain, act);
    nc = nf_act_candidates(o, act, cpos, cstr);
  } else {
    nc = nf_dsp_candidates(o, cpos, cstr);
  }
  nf_track(o, nc, cpos, cstr, out);
}

void aubio_notefinder_do_activations(aubio_notefinder_t *o,
                                     const cvec_t *fftgrain,
                                     const fvec_t *activations, fvec_t *out) {
  smpl_t cpos[NCLASS], cstr[NCLASS];
  uint_t nc;
  if (!nf_check(o, fftgrain, out))
    return;
  if (activations->length != NCLASS) {
    AUBIO_ERR("notefinder: expected 12 activations, got %d\n",
              activations->length);
    return;
  }
  nf_bands(o, fftgrain);
  nc = nf_act_candidates(o, activations->data, cpos, cstr);
  nf_track(o, nc, cpos, cstr, out);
}

smpl_t aubio_notefinder_get_level(const aubio_notefinder_t *o) {
  return o->level;
}

uint_t aubio_notefinder_get_count(const aubio_notefinder_t *o) {
  return o->count;
}

static void nf_copy(const smpl_t *src, uint_t n, fvec_t *out) {
  uint_t i;
  if (out->length != n) {
    AUBIO_ERR("notefinder: expected an output of %d, got %d\n", n, out->length);
    return;
  }
  for (i = 0; i < n; i++)
    out->data[i] = src[i];
}

void aubio_notefinder_get_positions(const aubio_notefinder_t *o, fvec_t *out) {
  nf_copy(o->pos, MAXN, out);
}

void aubio_notefinder_get_amplitudes(const aubio_notefinder_t *o, fvec_t *out) {
  nf_copy(o->amp, MAXN, out);
}

void aubio_notefinder_get_slow_amplitudes(const aubio_notefinder_t *o,
                                          fvec_t *out) {
  nf_copy(o->samp, MAXN, out);
}

void aubio_notefinder_get_ids(const aubio_notefinder_t *o, fvec_t *out) {
  uint_t i;
  if (out->length != MAXN) {
    AUBIO_ERR("notefinder: expected an output of %d, got %d\n", MAXN,
              out->length);
    return;
  }
  for (i = 0; i < MAXN; i++)
    out->data[i] = (smpl_t)o->id[i];
}

void aubio_notefinder_get_activations(const aubio_notefinder_t *o,
                                      fvec_t *out) {
  nf_copy(o->act, NCLASS, out);
}

void aubio_notefinder_get_spectrum(const aubio_notefinder_t *o, fvec_t *out) {
  nf_copy(o->spec, NB, out);
}

void aubio_notefinder_get_folded(const aubio_notefinder_t *o, fvec_t *out) {
  nf_copy(o->folded, BPO, out);
}

uint_t aubio_notefinder_set_frontend(aubio_notefinder_t *o,
                                     const char_t *frontend) {
  if (frontend && strcmp(frontend, "dsp") == 0) {
    nf_frontend_defaults(o, FRONTEND_DSP);
    return AUBIO_OK;
  }
  if (frontend && strcmp(frontend, "nn") == 0) {
    nf_frontend_defaults(o, FRONTEND_NN);
    return AUBIO_OK;
  }
  AUBIO_ERR("notefinder: unknown front end '%s', should be dsp or nn\n",
            frontend ? frontend : "(null)");
  return AUBIO_FAIL;
}

const char_t *aubio_notefinder_get_frontend(const aubio_notefinder_t *o) {
  return o->frontend == FRONTEND_NN ? "nn" : "dsp";
}

uint_t aubio_notefinder_set_range(aubio_notefinder_t *o, smpl_t fmin,
                                  smpl_t fmax) {
  const smpl_t most = MIN(4200, (smpl_t)o->samplerate / 2);
  if (!(fmin >= 30) || !(fmax > fmin) || fmax > most) {
    AUBIO_ERR("notefinder: range should be 30 <= fmin < fmax <= %g Hz, got %g"
              " and %g\n",
              (double)most, (double)fmin, (double)fmax);
    return AUBIO_FAIL;
  }
  o->fmin = fmin;
  o->fmax = fmax;
  nf_range_bands(o);
  return AUBIO_OK;
}

smpl_t aubio_notefinder_get_fmin(const aubio_notefinder_t *o) {
  return o->fmin;
}

smpl_t aubio_notefinder_get_fmax(const aubio_notefinder_t *o) {
  return o->fmax;
}

uint_t aubio_notefinder_set_tuning(aubio_notefinder_t *o, smpl_t a4) {
  if (!(a4 >= 400) || !(a4 <= 480)) {
    AUBIO_ERR("notefinder: tuning should be from 400 to 480 Hz, got %g\n",
              (double)a4);
    return AUBIO_FAIL;
  }
  if (nf_tune(o, a4) != AUBIO_OK)
    return AUBIO_FAIL;
  nf_range_bands(o);
  return AUBIO_OK;
}

smpl_t aubio_notefinder_get_tuning(const aubio_notefinder_t *o) {
  return o->a4;
}

#define NF_PARAM(name, lo, hi, lo_open)                                        \
  uint_t aubio_notefinder_set_##name(aubio_notefinder_t *o, smpl_t v) {        \
    /* as smpl_t: the float nearest 0.99 is above the double 0.99 */           \
    if (!((lo_open) ? v > (smpl_t)(lo) : v >= (smpl_t)(lo)) ||                 \
        !(v <= (smpl_t)(hi))) {                                                \
      AUBIO_ERR("notefinder: " #name " should be %s %g and <= %g, got %g\n",   \
                (lo_open) ? ">" : ">=", (double)(lo), (double)(hi),            \
                (double)v);                                                    \
      return AUBIO_FAIL;                                                       \
    }                                                                          \
    o->name = v;                                                               \
    return AUBIO_OK;                                                           \
  }                                                                            \
  smpl_t aubio_notefinder_get_##name(const aubio_notefinder_t *o) {            \
    return o->name;                                                            \
  }

NF_PARAM(threshold, 0, 1, 0)
NF_PARAM(release, 0, 1, 0)
NF_PARAM(attack, 0, 1, 1)
NF_PARAM(smoothing, 0, 0.99, 0)
NF_PARAM(blur, 0, 1, 0)
NF_PARAM(contrast, 1, 100, 1)
NF_PARAM(exponent, 0.25, 2, 0)
NF_PARAM(jump, 0.1, 3, 0)
NF_PARAM(silence, -150, 0, 0)
