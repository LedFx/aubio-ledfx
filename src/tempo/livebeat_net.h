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

/** \file

  Private: the network of Beat This! Live Zero, written out for one frame a
  call, and compiled once for each instruction set (livebeat_base.c,
  livebeat_avx2.c, livebeat_avx512.c), which defines LIVEBEAT_NET first.

  The network (Foscarin, Schlueter and Widmer's Beat This!, in its live form,
  github.com/CPJKU/beat_this_live, code and weights MIT): a convolution, three
  blocks of attention over the frequencies, attention over the last 256 frames
  and a convolution, then six layers of attention over the last 256 frames.

  What makes it quick:
  - A weight matrix lies in panels of 16 outputs: [panel][input][16]. A kernel
    keeps the sums of a panel in registers, for several tokens at once.
  - The keys and values of the last 256 frames are rings that a frame writes
    one row of. Attention doesn't ask in which order the rows are.
  - These rings, about 8 MB as floats, are read whole in each frame: half
    floats halve the time that memory takes.

*/

#include "nn/simd.h"
#include "tempo/livebeat_priv.h"
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#define WIN ((ptrdiff_t)256)
#define HD ((ptrdiff_t)32)
#define NR 16
#define NV (NR / VN)
#define PP                                                                     \
  (8 / NV > 0 ? 8 / NV                                                         \
              : 1) /* panels at once for a single token: 8 sums in flight */
typedef struct {
  ptrdiff_t d, h;
  const float *g, *gw, *gb;
  const half_t *qkv, *o;
} attn_t;
typedef struct {
  ptrdiff_t d;
  const float *g, *b1, *b2;
  const half_t *w1, *w2;
} ff_t;
typedef struct {
  ptrdiff_t ni, no, kf, nf;
  const half_t *w[3];
  const float *b;
  float *hist;
} conv_t;
typedef struct {
  attn_t aF, aT;
  ff_t fF, fT;
  conv_t c;
  half_t *k, *v;
  ptrdiff_t nf;
} block_t;
typedef struct {
  attn_t a;
  ff_t f;
  half_t *k, *v;
} layer_t;
typedef struct {
  void *mem; /* what a reset clears */
  size_t bytes;
  void *weights;
  const float *in_s, *in_b;
  conv_t stem;
  block_t b[3];
  const half_t *lw;
  const float *lb;
  layer_t l[6];
  const float *ng, *hw, *hb, *freq;
  float rc[32][16], rs[32][16];
  long long fr; /* a long would end after 497 days on Windows */
} live_t;
NN_INLINE vf vexp(vf x) {
  vf n, t, p;
  x = vmax(x, vset(-87.f));
  n = vround(vmul(x, vset(1.44269504088896f)));
  t = vfma(n, vset(-.693359375f), x);
  t = vfma(n, vset(2.12194440e-4f), t);
  p = vfma(vset(1.9875691500e-4f), t, vset(1.3981999507e-3f));
  p = vfma(p, t, vset(8.3334519073e-3f));
  p = vfma(p, t, vset(4.1665795894e-2f));
  p = vfma(p, t, vset(1.6666665459e-1f));
  p = vfma(p, t, vset(5.0000001201e-1f));
  p = vfma(vmul(p, t), t, vadd(t, vset(1.f)));
  return vmul(p, vpow2(n));
}
static void gelu(float *x, ptrdiff_t n) {
  ptrdiff_t i;
  for (i = 0; i < n; i += VN) {
    vf a = vload(x + i), b = vabs(a), z = vmul(b, vset(.70710678f)),
       t = vdiv(vset(1.f), vfma(z, vset(.3275911f), vset(1.f))), e;
    e = vfma(vset(1.061405429f), t, vset(-1.453152027f));
    e = vfma(e, t, vset(1.421413741f));
    e = vfma(e, t, vset(-.284496736f));
    e = vfma(e, t, vset(.254829592f));
    e = vmul(vmul(e, t), vexp(vsub(vset(0.f), vmul(z, z))));
    vstore(x + i, vmul(vset(.5f), vfma(b, vsub(vset(1.f), e), a)));
  }
}
/* the weights W are half floats, or floats: a constant for the compiler */
#define WEIGHT(at)                                                             \
  (half ? vloadh((const half_t *)W + (at)) : vload((const float *)W + (at)))
/* M tokens, one panel */
NN_INLINE void kern_t(int half, ptrdiff_t M, const void *NN_RESTRICT W,
                      ptrdiff_t nin, const float *NN_RESTRICT x, ptrdiff_t xs,
                      float *NN_RESTRICT y, ptrdiff_t ys) {
  vf a[MR > 1 ? MR : 1][NV];
  ptrdiff_t j, m, v;
  NN_UNROLL for (m = 0; m < M; m++) NN_UNROLL for (v = 0; v < NV; v++) a[m][v] =
      vload(y + m * ys + v * VN);
  for (j = 0; j < nin; j++) {
    vf w[NV];
    NN_UNROLL for (v = 0; v < NV; v++) w[v] = WEIGHT(j * NR + v * VN);
    NN_UNROLL for (m = 0; m < M; m++) {
      vf b = vset(x[m * xs + j]);
      NN_UNROLL for (v = 0; v < NV; v++) a[m][v] = vfma(b, w[v], a[m][v]);
    }
  }
  NN_UNROLL for (m = 0; m < M; m++) NN_UNROLL for (v = 0; v < NV; v++)
      vstore(y + m * ys + v * VN, a[m][v]);
}
/* one token, P panels */
NN_INLINE void kern_p(int half, ptrdiff_t P, const void *NN_RESTRICT W,
                      ptrdiff_t nin, const float *NN_RESTRICT x,
                      float *NN_RESTRICT y) {
  vf a[PP][NV];
  ptrdiff_t j, p, v;
  const ptrdiff_t st = nin * NR;
  NN_UNROLL for (p = 0; p < P; p++) NN_UNROLL for (v = 0; v < NV; v++) a[p][v] =
      vload(y + p * NR + v * VN);
  for (j = 0; j < nin; j++) {
    vf b = vset(x[j]);
    NN_UNROLL for (p = 0; p < P; p++) NN_UNROLL for (v = 0; v < NV; v++)
        a[p][v] = vfma(b, WEIGHT(j * NR + p * st + v * VN), a[p][v]);
  }
  NN_UNROLL for (p = 0; p < P; p++) NN_UNROLL for (v = 0; v < NV; v++)
      vstore(y + p * NR + v * VN, a[p][v]);
}
#define PANEL(p)                                                               \
  ((const char *)W +                                                           \
   (size_t)((p) * nin * NR) * (half ? sizeof(half_t) : sizeof(float)))
/* y[t] += W x[t] for nt tokens */
NN_INLINE void mm_any(int half, const void *W, ptrdiff_t nin, ptrdiff_t nout,
                      ptrdiff_t nt, const float *x, ptrdiff_t xs, float *y,
                      ptrdiff_t ys) {
  ptrdiff_t p, t = 0, np = nout / NR, big = nt / MR * MR;
  if (MR > 1 && big)
    for (p = 0; p < np; p++)
      for (t = 0; t < big; t += MR)
        kern_t(half, MR, PANEL(p), nin, x + t * xs, xs, y + t * ys + p * NR,
               ys);
#if MR > 4
  if (nt - t >= 4) {
    for (p = 0; p < np; p++)
      kern_t(half, 4, PANEL(p), nin, x + t * xs, xs, y + t * ys + p * NR, ys);
    t += 4;
  }
#endif
  for (; t < nt; t++) {
    for (p = 0; p + PP <= np; p += PP)
      kern_p(half, PP, PANEL(p), nin, x + t * xs, y + t * ys + p * NR);
    for (; p < np; p++)
      kern_p(half, 1, PANEL(p), nin, x + t * xs, y + t * ys + p * NR);
  }
}
static void mm(const float *W, ptrdiff_t nin, ptrdiff_t nout, ptrdiff_t nt,
               const float *x, ptrdiff_t xs, float *y, ptrdiff_t ys) {
  mm_any(0, W, nin, nout, nt, x, xs, y, ys);
}
static void mm_half(const half_t *W, ptrdiff_t nin, ptrdiff_t nout,
                    ptrdiff_t nt, const float *x, ptrdiff_t xs, float *y,
                    ptrdiff_t ys) {
  mm_any(1, W, nin, nout, nt, x, xs, y, ys);
}
static void copy(float *to, const float *from, ptrdiff_t n) {
  memcpy(to, from, (size_t)n * sizeof *to);
}
static void dense(const half_t *W, const float *b, ptrdiff_t nin,
                  ptrdiff_t nout, ptrdiff_t nt, const float *x, ptrdiff_t xs,
                  float *y, ptrdiff_t ys) {
  ptrdiff_t t;
  for (t = 0; t < nt; t++)
    if (b)
      copy(y + t * ys, b, nout);
    else
      memset(y + t * ys, 0, (size_t)nout * sizeof *y);
  mm_half(W, nin, nout, nt, x, xs, y, ys);
}
static void norm(const float *g, ptrdiff_t d, const float *x, float *y) {
  vf s = vset(0.f), k;
  float q;
  ptrdiff_t i;
  for (i = 0; i < d; i += VN) {
    vf a = vload(x + i);
    s = vfma(a, a, s);
  }
  q = sqrtf(vsum(s));
  k = vset(sqrtf((float)d) / (q > 1e-12f ? q : 1e-12f));
  for (i = 0; i < d; i += VN)
    vstore(y + i, vmul(vmul(vload(x + i), k), vload(g + i)));
}
static float dot(const float *a, const float *b, ptrdiff_t n) {
  vf s = vset(0.f);
  ptrdiff_t i;
  for (i = 0; i < n; i += VN)
    s = vfma(vload(a + i), vload(b + i), s);
  return vsum(s);
}
static void add(float *x, const float *y, ptrdiff_t n) {
  ptrdiff_t i;
  for (i = 0; i < n; i += VN)
    vstore(x + i, vadd(vload(x + i), vload(y + i)));
}
static void rope(float *q, const float *c, const float *s) {
  ptrdiff_t i;
  for (i = 0; i < 16; i++) {
    float a = q[2 * i], b = q[2 * i + 1];
    q[2 * i] = a * c[i] - b * s[i];
    q[2 * i + 1] = b * c[i] + a * s[i];
  }
}
static void softmax(float *w, ptrdiff_t n) {
  vf m = vload(w), s = vset(0.f);
  ptrdiff_t i;
  for (i = VN; i < n; i += VN)
    m = vmax(m, vload(w + i));
  m = vset(vhmax(m));
  for (i = 0; i < n; i += VN) {
    vf e = vexp(vsub(vload(w + i), m));
    s = vadd(s, e);
    vstore(w + i, e);
  }
  m = vset(1.f / vsum(s));
  for (i = 0; i < n; i += VN)
    vstore(w + i, vmul(vload(w + i), m));
}
static void ff_step(const ff_t *f, ptrdiff_t nt, float *x) {
  float n[1024] = {0}, h[4096], y[1024];
  ptrdiff_t t, d = f->d;
  for (t = 0; t < nt; t++)
    norm(f->g, d, x + t * d, n + t * d);
  dense(f->w1, f->b1, d, 4 * d, nt, n, d, h, 4 * d);
  gelu(h, nt * 4 * d);
  dense(f->w2, f->b2, 4 * d, d, nt, h, 4 * d, y, d);
  add(x, y, nt * d);
}
static void out_step(const attn_t *a, ptrdiff_t nt, const float *n, float *o,
                     float *x) {
  float y[1024];
  ptrdiff_t t, h, i, d = a->d;
  for (t = 0; t < nt; t++)
    for (h = 0; h < a->h; h++) {
      float *q = o + t * d + h * HD;
      vf s = vset(1.f /
                  (1.f + expf(-(dot(a->gw + h * d, n + t * d, d) + a->gb[h]))));
      for (i = 0; i < HD; i += VN)
        vstore(q + i, vmul(vload(q + i), s));
    }
  dense(a->o, 0, d, d, nt, o, d, y, d);
  add(x, y, nt * d);
}
/* a query against the ring: K [16 panels][HD][16 slots], V [256 slots][HD] */
#define VW (HD / VN)
#define UN (8 / VW > 0 ? 8 / VW : 1)
static void recall(const float *q, const half_t *NN_RESTRICT K,
                   const half_t *NN_RESTRICT V, ptrdiff_t n, const float *ks,
                   const float *vs, float *o) {
  float w[272];
  ptrdiff_t p, i, j, u, v, np = (n + 15) / 16;
  vf a[UN][VW];
  for (p = 0; p < np; p++) {
    vf s[NV];
    const half_t *k = K + p * HD * 16;
    NN_UNROLL for (v = 0; v < NV; v++) s[v] = vset(0.f);
    for (j = 0; j < HD; j++, k += 16) {
      vf b = vset(q[j]);
      NN_UNROLL for (v = 0; v < NV; v++) s[v] =
          vfma(b, vloadh(k + v * VN), s[v]);
    }
    NN_UNROLL for (v = 0; v < NV; v++) vstore(w + p * 16 + v * VN, s[v]);
  }
  for (i = n; i < 272; i++)
    w[i] = -1e9f;
  w[256] = dot(q, ks, HD);
  softmax(w, 272);
  NN_UNROLL for (u = 0; u < UN; u++) NN_UNROLL for (v = 0; v < VW; v++)
      a[u][v] = vset(0.f);
  for (i = 0; i < np * 16; i += UN)
    NN_UNROLL for (u = 0; u < UN; u++) {
      vf b = vset(w[i + u]);
      NN_UNROLL for (v = 0; v < VW; v++) a[u][v] =
          vfma(b, vloadh(V + (i + u) * HD + v * VN), a[u][v]);
    }
  NN_UNROLL for (v = 0; v < VW; v++) {
    vf s = vmul(vset(w[256]), vload(vs + v * VN));
    NN_UNROLL for (u = 0; u < UN; u++) s = vadd(s, a[u][v]);
    vstore(o + v * VN, s);
  }
}
static void time_step(const attn_t *a, ptrdiff_t nt, half_t *K, half_t *V,
                      long long fr, const float *c, const float *s, float *x) {
  float n[1024] = {0}, p[3072], o[1024];
  ptrdiff_t t, h, i, d = a->d, m = fr < WIN ? (ptrdiff_t)fr : WIN,
                     at = (ptrdiff_t)(fr % WIN);
  for (t = 0; t < nt; t++)
    norm(a->g, d, x + t * d, n + t * d);
  dense(a->qkv, 0, d, 3 * d, nt, n, d, p, 3 * d);
  for (t = 0; t < nt; t++)
    for (h = 0; h < a->h; h++, K += HD * WIN, V += HD * WIN) {
      float *q = p + t * 3 * d + h * HD, *k = q + d, *v = k + d;
      half_t kh[HD];
      rope(q, c, s);
      rope(k, c, s);
      for (i = 0; i < HD; i += VN)
        vstoreh(kh + i, vload(k + i));
      for (i = 0; i < HD; i += VN)
        vstore(q + i, vmul(vload(q + i), vset(.1767766953f)));
      recall(q, K, V, m, k, v, o + t * d + h * HD);
      for (i = 0; i < HD; i++)
        K[(at / 16) * HD * 16 + i * 16 + at % 16] = kh[i];
      for (i = 0; i < HD; i += VN)
        vstoreh(V + at * HD + i, vload(v + i));
    }
  out_step(a, nt, n, o, x);
}
static void freq_step(const live_t *l, const attn_t *a, ptrdiff_t nf,
                      float *x) {
  float n[1024] = {0}, p[3072], K[HD * 32], V[HD * 32], w[32 * 32], o[1024],
        q[32 * HD], r[32 * HD];
  ptrdiff_t f, h, i, d = a->d, n16 = nf > 16 ? 32 : 16;
  for (f = 0; f < nf; f++)
    norm(a->g, d, x + f * d, n + f * d);
  dense(a->qkv, 0, d, 3 * d, nf, n, d, p, 3 * d);
  for (h = 0; h < a->h; h++) {
    for (f = 0; f < nf; f++) {
      float *z = p + f * 3 * d + h * HD;
      rope(z, l->rc[f], l->rs[f]);
      rope(z + d, l->rc[f], l->rs[f]);
      for (i = 0; i < HD; i++) {
        q[f * HD + i] = z[i] * .1767766953f;
        K[(f / 16) * HD * 16 + i * 16 + f % 16] = z[d + i];
        V[(i / 16) * nf * 16 + f * 16 + i % 16] = z[2 * d + i];
      }
    }
    if (nf < 16)
      for (i = 0; i < HD; i++)
        for (f = nf; f < 16; f++)
          K[i * 16 + f] = 0.f;
    memset(w, 0, sizeof w);
    mm(K, HD, n16, nf, q, HD, w, 32);
    for (f = 0; f < nf; f++) {
      for (i = nf; i < n16; i++)
        w[f * 32 + i] = -1e9f;
      softmax(w + f * 32, n16);
    }
    memset(r, 0, sizeof r);
    mm(V, nf, HD, nf, w, 32, r, HD);
    for (f = 0; f < nf; f++)
      copy(o + f * d + h * HD, r + f * HD, HD);
  }
  out_step(a, nf, n, o, x);
}
static void conv_step(conv_t *c, long long fr, const float *x, float *y) {
  ptrdiff_t f, t, sz = c->nf * c->ni, seg = c->kf * c->ni, n = c->nf / c->kf;
  copy(c->hist + (fr % 3) * sz, x, sz);
  for (f = 0; f < n; f++)
    copy(y + f * c->no, c->b, c->no);
  for (t = 0; t < 3; t++)
    mm_half(c->w[t], seg, c->no, n, c->hist + ((fr + 1 + t) % 3) * sz, seg, y,
            c->no);
  gelu(y, n * c->no);
}
/* The weights in the order of the file. A first round, without f and h, only
   counts them; the second one copies them: the vectors as floats, the matrices
   as half floats, if this instruction set has them */
typedef struct {
  const float *p;
  float *f;
  half_t *h;
  size_t nf, nh;
} weights_t;
static const float *take(weights_t *w, ptrdiff_t count) {
  float *r = NULL;
  size_t n = ((size_t)count + 15) / 16 * 16;
  if (w->f) {
    r = w->f + w->nf;
    memcpy(r, w->p, n * sizeof *r);
    w->p += n;
  }
  w->nf += n;
  return r;
}
static const half_t *take_m(weights_t *w, ptrdiff_t count) {
  half_t *r = NULL;
  size_t i, n = ((size_t)count + 15) / 16 * 16;
  if (w->h) {
    r = w->h + w->nh;
    for (i = 0; i < n; i += VN)
      vstoreh(r + i, vload(w->p + i));
    w->p += n;
  }
  w->nh += n;
  return r;
}
static void a_init(attn_t *a, weights_t *p, ptrdiff_t d) {
  a->d = d;
  a->h = d / HD;
  a->g = take(p, d);
  a->qkv = take_m(p, 3 * d * d);
  a->gw = take(p, d * a->h);
  a->gb = take(p, a->h);
  a->o = take_m(p, d * d);
}
static void f_init(ff_t *f, weights_t *p, ptrdiff_t d) {
  f->d = d;
  f->g = take(p, d);
  f->w1 = take_m(p, 4 * d * d);
  f->b1 = take(p, 4 * d);
  f->w2 = take_m(p, 4 * d * d);
  f->b2 = take(p, d);
}
static void c_init(conv_t *c, weights_t *p, float **m, ptrdiff_t ni,
                   ptrdiff_t no, ptrdiff_t kf, ptrdiff_t nf) {
  ptrdiff_t t;
  c->ni = ni;
  c->no = no;
  c->kf = kf;
  c->nf = nf;
  for (t = 0; t < 3; t++)
    c->w[t] = take_m(p, kf * ni * no);
  c->b = take(p, no);
  c->hist = *m;
  *m += 3 * nf * ni;
}
static void live_map(live_t *l, weights_t *p, half_t *m, float *hs) {
  ptrdiff_t i, d = 32, nf = 32;
  l->in_s = take(p, 128);
  l->in_b = take(p, 128);
  c_init(&l->stem, p, &hs, 1, 32, 4, 128);
  for (i = 0; i < 3; i++) {
    block_t *b = l->b + i;
    ptrdiff_t n;
    b->nf = nf;
    a_init(&b->aF, p, d);
    f_init(&b->fF, p, d);
    a_init(&b->aT, p, d);
    f_init(&b->fT, p, d);
    c_init(&b->c, p, &hs, d, 2 * d, 2, b->nf);
    n = b->nf * b->aT.h * HD * WIN;
    b->k = m;
    m += n;
    b->v = m;
    m += n;
    d *= 2;
    nf /= 2;
  }
  l->lw = take_m(p, 131072); /* 1024 by 128 */
  l->lb = take(p, 128);
  for (i = 0; i < 6; i++) {
    a_init(&l->l[i].a, p, 128);
    f_init(&l->l[i].f, p, 128);
    l->l[i].k = m;
    m += 4 * HD * WIN;
    l->l[i].v = m;
    m += 4 * HD * WIN;
  }
  l->ng = take(p, 128);
  l->hw = take(p, 256);
  l->hb = take(p, 2);
  l->freq = take(p, 16);
}
static void live_del(void *net) {
  live_t *l = (live_t *)net;
  if (l) {
    free(l->mem);
    free(l->weights);
  }
  free(l);
}
static char *aligned(void *p) {
  return (char *)p + (64 - (uintptr_t)p % 64) % 64;
}
static void *live_new(const float *w, size_t n, size_t *used) {
  live_t *l = (live_t *)calloc(1, sizeof *l);
  size_t kv = 120 * HD * WIN * 2, hist = 3 * 128 + 3 * 3 * 1024;
  weights_t p = {NULL, NULL, NULL, 0, 0};
  ptrdiff_t i, f;
  *used = n;
  if (!l)
    return NULL;
  l->bytes = kv * sizeof(half_t) + hist * sizeof(float) + 64;
  l->mem = calloc(1, l->bytes);
  if (!l->mem) {
    live_del(l);
    return NULL;
  }
  live_map(l, &p, (half_t *)aligned(l->mem),
           (float *)(aligned(l->mem) + kv * sizeof(half_t)));
  *used = p.nf + p.nh;
  if (*used != n) {
    live_del(l);
    return NULL;
  }
  l->weights = malloc(p.nf * sizeof(float) + p.nh * sizeof(half_t) + 64);
  if (!l->weights) {
    live_del(l);
    return NULL;
  }
  p.p = w;
  p.f = (float *)aligned(l->weights);
  p.h = (half_t *)(p.f + p.nf);
  p.nf = p.nh = 0;
  live_map(l, &p, (half_t *)aligned(l->mem),
           (float *)(aligned(l->mem) + kv * sizeof(half_t)));
  for (f = 0; f < 32; f++)
    for (i = 0; i < 16; i++) {
      l->rc[f][i] = cosf((float)f * l->freq[i]);
      l->rs[f][i] = sinf((float)f * l->freq[i]);
    }
  return l;
}
static void live_step(void *net, const float *mel, float *out) {
  live_t *l = (live_t *)net;
  float x[1024], y[1024], c[16], s[16], z[128];
  long long fr = l->fr;
  ptrdiff_t i;
  for (i = 0; i < 16; i++) {
    double a = fmod((double)fr * (double)l->freq[i], 6.283185307179586);
    c[i] = (float)cos(a);
    s[i] = (float)sin(a);
  }
  for (i = 0; i < 128; i++)
    y[i] = mel[i] * l->in_s[i] + l->in_b[i];
  conv_step(&l->stem, fr, y, x);
  for (i = 0; i < 3; i++) {
    block_t *b = l->b + i;
    freq_step(l, &b->aF, b->nf, x);
    ff_step(&b->fF, b->nf, x);
    time_step(&b->aT, b->nf, b->k, b->v, fr, c, s, x);
    ff_step(&b->fT, b->nf, x);
    conv_step(&b->c, fr, x, y);
    memcpy(x, y, sizeof x);
  }
  dense(l->lw, l->lb, 1024, 128, 1, x, 1024, z, 128);
  for (i = 0; i < 6; i++) {
    time_step(&l->l[i].a, 1, l->l[i].k, l->l[i].v, fr, c, s, z);
    ff_step(&l->l[i].f, 1, z);
  }
  norm(l->ng, 128, z, y);
  l->fr++;
  out[1] = dot(l->hw + 128, y, 128) + l->hb[1];
  out[0] = dot(l->hw, y, 128) + l->hb[0] + out[1];
}

static void live_reset(void *net) {
  live_t *l = (live_t *)net;
  memset(l->mem, 0, l->bytes);
  l->fr = 0;
}
const aubio_livebeat_net_t LIVEBEAT_NET = {NN_ISA,     live_new, live_step,
                                           live_reset, live_del, dot};
