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
#include "nn/nn.h"
#include "tempo/beatnn.h"
#include "tempo/beatnn_weights.h"

/* the network, as trained (scripts/beatnn/export_model.py writes its
 * weights), run by the layers of src/nn/nn.c:
 *   x[b]  = log (mel[b] + EPS), b < NB
 *   h     = [x - ema(x), max(x - x_prev, 0)], standardised
 *   h     = relu (conv_l (h))          causal, for each of BEATNN_NCONV
 *   g     = gru (h)
 *   out   = sigmoid (fc (g))           beat, downbeat
 * The convolutions see the current hop and the ones before it, never a
 * later one. */
#define NIN (2 * BEATNN_NB)

struct _aubio_beatnn_t {
  aubio_pvoc_t *pv;
  cvec_t *grain;
  aubio_filterbank_t *fb;
  fvec_t *mel;
  smpl_t alpha;   /* the running mean's pole */
  uint_t started; /* a hop has been seen */
  smpl_t xprev[BEATNN_NB];
  smpl_t ema[BEATNN_NB];
  float hist[BEATNN_HIST];  /* the convolutions' last inputs, one after
                               the other */
  uint_t pos[BEATNN_NCONV]; /* where each one's next input goes */
  float h[BEATNN_H];        /* GRU state */
  smpl_t beat;
  smpl_t downbeat;
};

static void aubio_beatnn_init_state(aubio_beatnn_t *o);

aubio_beatnn_t *new_aubio_beatnn(uint_t hop_size, uint_t samplerate) {
  aubio_beatnn_t *o;
  uint_t win;
  double fmax;
  if ((sint_t)hop_size < 1 || (sint_t)samplerate < 1) {
    AUBIO_ERR("beatnn: hop size %d and samplerate %d must be positive\n",
              hop_size, samplerate);
    return NULL;
  }
  o = AUBIO_NEW(aubio_beatnn_t);
  if (!o)
    return NULL;
  /* the window, about BEATNN_WIN_S long, a power of two */
  win = 2;
  while (win * 1.41421356 < BEATNN_WIN_S * samplerate)
    win *= 2;
  while (win < hop_size)
    win *= 2;
  fmax = MIN(BEATNN_FMAX, samplerate / 2.);
  o->pv = new_aubio_pvoc(win, hop_size);
  o->grain = new_cvec(win);
  o->fb = new_aubio_filterbank(BEATNN_NB, win);
  o->mel = new_fvec(BEATNN_NB);
  if (!o->pv || !o->grain || !o->fb || !o->mel ||
      aubio_filterbank_set_mel_coeffs(o->fb, (smpl_t)samplerate,
                                      (smpl_t)BEATNN_FMIN,
                                      (smpl_t)fmax) != AUBIO_OK) {
    AUBIO_ERR("beatnn: failed creating the beat activation network\n");
    del_aubio_beatnn(o);
    return NULL;
  }
  o->alpha = (smpl_t)exp(-(double)hop_size / (BEATNN_TAU * samplerate));
  aubio_beatnn_init_state(o);
  return o;
}

/* the state of a new network: no input seen, zero history */
static void aubio_beatnn_init_state(aubio_beatnn_t *o) {
  uint_t i;
  o->started = 0;
  for (i = 0; i < BEATNN_NB; i++)
    o->xprev[i] = o->ema[i] = 0.;
  for (i = 0; i < BEATNN_HIST; i++)
    o->hist[i] = 0.f;
  for (i = 0; i < BEATNN_NCONV; i++)
    o->pos[i] = 0;
  for (i = 0; i < BEATNN_H; i++)
    o->h[i] = 0.f;
  o->beat = o->downbeat = 0.;
}

void aubio_beatnn_reset(aubio_beatnn_t *o) {
  aubio_pvoc_reset(o->pv);
  aubio_beatnn_init_state(o);
}

void aubio_beatnn_do(aubio_beatnn_t *o, const fvec_t *input) {
  uint_t i, l;
  float x[NIN], y[BEATNN_C], out[2];
  float scratch[AUBIO_NN_GRU_SCRATCH(BEATNN_H)];
  float *hist = o->hist;
  aubio_pvoc_do_norm(o->pv, input, o->grain);
  aubio_filterbank_do(o->fb, o->grain, o->mel);
  for (i = 0; i < BEATNN_NB; i++) {
    smpl_t m = o->mel->data[i], v, d;
    v = (smpl_t)log((double)(m > 0 ? m : 0) + BEATNN_EPS);
    if (!o->started) {
      o->ema[i] = v;
      o->xprev[i] = v;
    }
    o->ema[i] = o->alpha * o->ema[i] + (1 - o->alpha) * v;
    d = v - o->xprev[i];
    o->xprev[i] = v;
    x[i] = (float)(v - o->ema[i]);
    x[BEATNN_NB + i] = (float)(d > 0 ? d : 0);
  }
  /* before the first hop, the history holds zeros, as in training */
  o->started = 1;
  aubio_nn_scale(&beatnn_scale, x, x);
  for (l = 0; l < BEATNN_NCONV; l++) {
    const aubio_nn_conv_t *c = &beatnn_conv[l];
    aubio_nn_conv_step(c, l == 0 ? x : y, hist, &o->pos[l], y);
    aubio_nn_relu(y, c->nout);
    hist += AUBIO_NN_CONV_SPAN(c->ksize, c->dilation) * c->nin;
  }
  aubio_nn_gru_step(&beatnn_gru, y, o->h, scratch);
  aubio_nn_dense(&beatnn_out, o->h, out);
  o->beat = (smpl_t)aubio_nn_sigmoidf(out[0]);
  o->downbeat = (smpl_t)aubio_nn_sigmoidf(out[1]);
}

smpl_t aubio_beatnn_get_beat(const aubio_beatnn_t *o) { return o->beat; }

smpl_t aubio_beatnn_get_downbeat(const aubio_beatnn_t *o) {
  return o->downbeat;
}

smpl_t aubio_beatnn_get_latency(const aubio_beatnn_t *o) {
  (void)o;
  return (smpl_t)BEATNN_LOOK;
}

void del_aubio_beatnn(aubio_beatnn_t *o) {
  if (!o)
    return;
  if (o->pv)
    del_aubio_pvoc(o->pv);
  if (o->grain)
    del_cvec(o->grain);
  if (o->fb)
    del_aubio_filterbank(o->fb);
  if (o->mel)
    del_fvec(o->mel);
  AUBIO_FREE(o);
}
