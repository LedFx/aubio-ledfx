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
#include "nn/nn.h"

/* the arithmetic of each function is the order the models were exported
   and checked with (scripts/nn/reference.py): float32 sums in index
   order, from the bias */

static float nn_sigmoidf(float x) { return 1.f / (1.f + expf(-x)); }

float aubio_nn_sigmoidf(float x) { return nn_sigmoidf(x); }

double aubio_nn_sigmoid(double x) { return 1. / (1. + exp(-x)); }

void aubio_nn_dense(const aubio_nn_dense_t *l, const float *x, float *y) {
  uint_t i, j, nin = l->nin;
  for (i = 0; i < l->nout; i++) {
    const float *w = l->w + i * nin;
    float a = l->b[i];
    for (j = 0; j < nin; j++)
      a += w[j] * x[j];
    y[i] = a;
  }
}

void aubio_nn_conv_step(const aubio_nn_conv_t *c, const float *x, float *hist,
                        uint_t *pos, float *y) {
  uint_t i, j, k, nin = c->nin;
  uint_t span = AUBIO_NN_CONV_SPAN(c->ksize, c->dilation);
  uint_t oldest = *pos + 1 < span ? *pos + 1 : 0;
  const float *w = c->w;
  for (i = 0; i < nin; i++)
    hist[*pos * nin + i] = x[i];
  for (j = 0; j < c->nout; j++) {
    float a = c->b[j];
    uint_t slot = oldest;
    for (k = 0; k < c->ksize; k++) {
      const float *h = hist + slot * nin;
      for (i = 0; i < nin; i++)
        a += w[i] * h[i];
      w += nin;
      slot += c->dilation;
      if (slot >= span)
        slot -= span;
    }
    y[j] = a;
  }
  *pos = oldest;
}

void aubio_nn_gru_step(const aubio_nn_gru_t *g, const float *x, float *h,
                       float *scratch) {
  uint_t i, H = g->nh;
  float *gi = scratch, *gh = scratch + 3 * H;
  const aubio_nn_dense_t li = {g->nin, 3 * H, g->wih, g->bih};
  const aubio_nn_dense_t lh = {H, 3 * H, g->whh, g->bhh};
  aubio_nn_dense(&li, x, gi);
  aubio_nn_dense(&lh, h, gh);
  for (i = 0; i < H; i++) {
    float r = nn_sigmoidf(gi[i] + gh[i]);
    float u = nn_sigmoidf(gi[H + i] + gh[H + i]);
    float n = tanhf(gi[2 * H + i] + r * gh[2 * H + i]);
    h[i] = (1.f - u) * n + u * h[i];
  }
}

void aubio_nn_scale(const aubio_nn_scale_t *s, const float *x, float *y) {
  uint_t i;
  for (i = 0; i < s->n; i++) {
    float v = x[i];
    if (!(v == v))
      v = 0.f; /* NaN */
    y[i] = (v - s->mu[i]) * s->isd[i];
  }
}

/* the leaf tree i of t reaches on x */
#define NN_LEAF(i)                                                             \
  do {                                                                         \
    n = root[i];                                                               \
    while (n >= 0)                                                             \
      n = x[feat[n]] <= thr[n] ? left[n] : right[n];                           \
  } while (0)

void aubio_nn_trees_sum(const aubio_nn_trees_t *t, const float *x,
                        double *score) {
  const short *root = t->root, *left = t->left, *right = t->right;
  const unsigned char *feat = t->feat;
  const float *thr = t->thr, *leaf = t->leaf;
  uint_t i, c = 0, nt = t->ntrees, nc = t->nclass;
  sint_t n;
  if (nc == 1) {
    /* one class: the sum stays in a register */
    double s = 0.;
    for (i = 0; i < nt; i++) {
      NN_LEAF(i);
      s += (double)leaf[~n];
    }
    score[0] = s;
    return;
  }
  for (i = 0; i < nc; i++)
    score[i] = 0.;
  for (i = 0; i < nt; i++) {
    NN_LEAF(i);
    score[c] += (double)leaf[~n];
    if (++c == nc)
      c = 0;
  }
}

#undef NN_LEAF

void aubio_nn_tanh(float *v, uint_t n) {
  uint_t i;
  for (i = 0; i < n; i++)
    v[i] = tanhf(v[i]);
}

void aubio_nn_relu(float *v, uint_t n) {
  uint_t i;
  for (i = 0; i < n; i++)
    v[i] = v[i] > 0.f ? v[i] : 0.f;
}

void aubio_nn_softmax(double *v, uint_t n) {
  uint_t i;
  double mx = v[0], s = 0.;
  for (i = 1; i < n; i++)
    if (v[i] > mx)
      mx = v[i];
  for (i = 0; i < n; i++) {
    v[i] = exp(v[i] - mx);
    s += v[i];
  }
  for (i = 0; i < n; i++)
    v[i] /= s;
}
