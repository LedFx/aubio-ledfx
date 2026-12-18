/*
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

#include "aubio_priv.h"
#include "fvec.h"
#include "cvec.h"
#include "fmat.h"
#include "spectral/phasevoc.h"
#include "spectral/spectral_priv.h"
#include "spectral/filterbank.h"
#include "spectral/filterbank_mel.h"
#include "tempo/beatnn.h"
#include "tempo/beatnn_weights.h"

/* the network, as trained (python/scripts or the PR that added it):
 *   x[b]  = log (mel[b] + EPS), b < NB
 *   in    = [x - ema(x), max(x - x_prev, 0)], standardised by MU and SD
 *   h     = relu (conv1 (in))          kernel 3, causal
 *   h     = relu (conv_l (h))          kernel 3, dilation BEATNN_DILS[l],
 *                                      causal, for each of BEATNN_NCONV
 *   g     = gru (h)                    PyTorch's gate order: r, z, n
 *   out   = sigmoid (fc (g))           beat, downbeat
 * The convolutions see the current hop and the ones before it, never a
 * later one. */
#define NIN (2 * BEATNN_NB)
#define K1 3
#define K2 3
#define HHIST ((K2 - 1) * BEATNN_DMAX + 1)

static const uint_t beatnn_dils[BEATNN_NCONV] = BEATNN_DILS;

struct _aubio_beatnn_t {
  aubio_pvoc_t *pv;
  cvec_t *grain;
  aubio_filterbank_t *fb;
  fvec_t *mel;
  uint_t hop_size;
  uint_t samplerate;
  smpl_t alpha;                  /* the running mean's pole */
  uint_t started;                /* a hop has been seen */
  smpl_t xprev[BEATNN_NB];
  smpl_t ema[BEATNN_NB];
  smpl_t in[K1][NIN];            /* the last K1 inputs, in[K1 - 1] newest */
  smpl_t hist[BEATNN_NCONV][HHIST][BEATNN_C]; /* each dilated convolution's
                                    last inputs, newest last */
  smpl_t h[BEATNN_H];            /* GRU state */
  smpl_t beat;
  smpl_t downbeat;
};

static void aubio_beatnn_init_state (aubio_beatnn_t *o);

static smpl_t beatnn_sigmoid (smpl_t x)
{
  return (smpl_t)(1. / (1. + exp (-(double)x)));
}

aubio_beatnn_t * new_aubio_beatnn (uint_t hop_size, uint_t samplerate)
{
  aubio_beatnn_t *o;
  uint_t win;
  double fmax;
  if ((sint_t)hop_size < 1 || (sint_t)samplerate < 1) {
    AUBIO_ERR ("beatnn: hop size %d and samplerate %d must be positive\n",
        hop_size, samplerate);
    return NULL;
  }
  o = AUBIO_NEW (aubio_beatnn_t);
  if (!o) return NULL;
  /* the window, about BEATNN_WIN_S long, a power of two */
  win = 2;
  while (win * 1.41421356 < BEATNN_WIN_S * samplerate) win *= 2;
  while (win < hop_size) win *= 2;
  fmax = MIN (BEATNN_FMAX, samplerate / 2.);
  o->hop_size = hop_size;
  o->samplerate = samplerate;
  o->pv = new_aubio_pvoc (win, hop_size);
  o->grain = new_cvec (win);
  o->fb = new_aubio_filterbank (BEATNN_NB, win);
  o->mel = new_fvec (BEATNN_NB);
  if (!o->pv || !o->grain || !o->fb || !o->mel
      || aubio_filterbank_set_mel_coeffs (o->fb, (smpl_t)samplerate,
        (smpl_t)BEATNN_FMIN, (smpl_t)fmax) != AUBIO_OK) {
    AUBIO_ERR ("beatnn: failed creating the beat activation network\n");
    del_aubio_beatnn (o);
    return NULL;
  }
  o->alpha = (smpl_t)exp (-(double)hop_size / (BEATNN_TAU * samplerate));
  aubio_beatnn_init_state (o);
  return o;
}

/* the state of a new network: no input seen, zero history */
static void aubio_beatnn_init_state (aubio_beatnn_t *o)
{
  uint_t i, j, k;
  o->started = 0;
  for (i = 0; i < BEATNN_NB; i++) o->xprev[i] = o->ema[i] = 0.;
  for (i = 0; i < K1; i++) for (j = 0; j < NIN; j++) o->in[i][j] = 0.;
  for (k = 0; k < BEATNN_NCONV; k++)
    for (i = 0; i < HHIST; i++)
      for (j = 0; j < BEATNN_C; j++) o->hist[k][i][j] = 0.;
  for (i = 0; i < BEATNN_H; i++) o->h[i] = 0.;
  o->beat = o->downbeat = 0.;
}

void aubio_beatnn_do (aubio_beatnn_t *o, const fvec_t *input)
{
  uint_t i, j, k, l;
  smpl_t *cur, *h1;
  smpl_t h2[BEATNN_C], gi[3 * BEATNN_H], gh[3 * BEATNN_H];
  aubio_pvoc_do_norm (o->pv, input, o->grain);
  aubio_filterbank_do (o->fb, o->grain, o->mel);
  /* the inputs, newest last */
  for (k = 0; k < K1 - 1; k++)
    for (j = 0; j < NIN; j++) o->in[k][j] = o->in[k + 1][j];
  cur = o->in[K1 - 1];
  for (i = 0; i < BEATNN_NB; i++) {
    smpl_t m = o->mel->data[i], x, d;
    x = (smpl_t)log ((m > 0 ? m : 0) + BEATNN_EPS);
    if (!o->started) {
      o->ema[i] = x;
      o->xprev[i] = x;
    }
    o->ema[i] = o->alpha * o->ema[i] + (1 - o->alpha) * x;
    d = x - o->xprev[i];
    o->xprev[i] = x;
    cur[i] = (x - o->ema[i] - beatnn_mu[i]) / beatnn_sd[i];
    cur[BEATNN_NB + i] = ((d > 0 ? d : 0) - beatnn_mu[BEATNN_NB + i])
      / beatnn_sd[BEATNN_NB + i];
  }
  /* before the first hop, the history holds zeros, as in training */
  o->started = 1;
  /* conv1, into the newest slot of the first dilated convolution's inputs */
  for (k = 0; k < HHIST - 1; k++)
    for (j = 0; j < BEATNN_C; j++) o->hist[0][k][j] = o->hist[0][k + 1][j];
  h1 = o->hist[0][HHIST - 1];
  for (j = 0; j < BEATNN_C; j++) {
    smpl_t s = beatnn_c1_b[j];
    for (k = 0; k < K1; k++) {
      const float *w = beatnn_c1_w + (j * NIN) * K1 + k;
      const smpl_t *x = o->in[k];
      for (i = 0; i < NIN; i++) s += w[i * K1] * x[i];
    }
    h1[j] = s > 0 ? s : 0;
  }
  /* the dilated convolutions: each reads its input now, d and 2 d hops
   * ago, and feeds the next one, or the GRU */
  for (l = 0; l < BEATNN_NCONV; l++) {
    uint_t d = beatnn_dils[l];
    const float *wl = beatnn_cs_w + l * BEATNN_C * BEATNN_C * K2;
    for (j = 0; j < BEATNN_C; j++) {
      smpl_t s = beatnn_cs_b[l * BEATNN_C + j];
      for (k = 0; k < K2; k++) {
        const float *w = wl + (j * BEATNN_C) * K2 + k;
        const smpl_t *x = o->hist[l][HHIST - 1 - (K2 - 1 - k) * d];
        for (i = 0; i < BEATNN_C; i++) s += w[i * K2] * x[i];
      }
      h2[j] = s > 0 ? s : 0;
    }
    if (l + 1 < BEATNN_NCONV) {
      for (k = 0; k < HHIST - 1; k++)
        for (j = 0; j < BEATNN_C; j++)
          o->hist[l + 1][k][j] = o->hist[l + 1][k + 1][j];
      for (j = 0; j < BEATNN_C; j++) o->hist[l + 1][HHIST - 1][j] = h2[j];
    }
  }
  /* GRU */
  for (j = 0; j < 3 * BEATNN_H; j++) {
    smpl_t s = beatnn_gru_bih[j], t = beatnn_gru_bhh[j];
    const float *wi = beatnn_gru_wih + j * BEATNN_C;
    const float *wh = beatnn_gru_whh + j * BEATNN_H;
    for (i = 0; i < BEATNN_C; i++) s += wi[i] * h2[i];
    for (i = 0; i < BEATNN_H; i++) t += wh[i] * o->h[i];
    gi[j] = s;
    gh[j] = t;
  }
  for (j = 0; j < BEATNN_H; j++) {
    smpl_t r = beatnn_sigmoid (gi[j] + gh[j]);
    smpl_t z = beatnn_sigmoid (gi[BEATNN_H + j] + gh[BEATNN_H + j]);
    smpl_t n = (smpl_t)tanh (gi[2 * BEATNN_H + j] + r * gh[2 * BEATNN_H + j]);
    o->h[j] = (1 - z) * n + z * o->h[j];
  }
  {
    smpl_t b = beatnn_fc_b[0], d = beatnn_fc_b[1];
    for (i = 0; i < BEATNN_H; i++) {
      b += beatnn_fc_w[i] * o->h[i];
      d += beatnn_fc_w[BEATNN_H + i] * o->h[i];
    }
    o->beat = beatnn_sigmoid (b);
    o->downbeat = beatnn_sigmoid (d);
  }
}

smpl_t aubio_beatnn_get_beat (const aubio_beatnn_t *o)
{
  return o->beat;
}

smpl_t aubio_beatnn_get_downbeat (const aubio_beatnn_t *o)
{
  return o->downbeat;
}

smpl_t aubio_beatnn_get_latency (const aubio_beatnn_t *o)
{
  (void)o;
  return (smpl_t)BEATNN_LOOK;
}

void del_aubio_beatnn (aubio_beatnn_t *o)
{
  if (!o) return;
  if (o->pv) del_aubio_pvoc (o->pv);
  if (o->grain) del_cvec (o->grain);
  if (o->fb) del_aubio_filterbank (o->fb);
  if (o->mel) del_fvec (o->mel);
  AUBIO_FREE (o);
}
