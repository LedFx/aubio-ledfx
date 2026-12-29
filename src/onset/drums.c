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
#include "onset/drums_priv.h"
#include "nn/nn.h"
#include "onset/drums_kick_model.h"

#if !HAVE_AUBIO_DOUBLE
#define DRUMS_LOG1P log1pf
#define DRUMS_SQRT sqrtf
#else
#define DRUMS_LOG1P log1p
#define DRUMS_SQRT sqrt
#endif

#if DRUMS_KICK_NFEAT2 != AUBIO_DRUMS_KICK_NFEAT
#error "drums_kick_model.h and drums.h disagree on the number of features"
#endif

/* the band functions: kick, snare body, snare rattle, hi-hat */
#define DRUMS_NFUNC 4
#define DRUMS_NCLASS 3
static const double drums_lo[DRUMS_NFUNC] = {30., 150., 2000., 8000.};
static const double drums_hi[DRUMS_NFUNC] = {120., 400., 6000., 15000.};
/* log compression, for magnitudes of a 1024-point window */
static const double drums_lambda[DRUMS_NFUNC] = {1., 1., 1., 100.};
/* peak picking, per class: alpha, delta, minimum gap in seconds
   (tuned on E-GMD, 2026-12-18) */
static const double drums_alpha[DRUMS_NCLASS] = {2.2, 1.5, 1.2};
static const double drums_delta[DRUMS_NCLASS] = {0.05, 0., 0.02};
static const double drums_gap[DRUMS_NCLASS] = {0.08, 0.08, 0.05};
#define DRUMS_MEAN_S 0.4
/* the snare's function is a ratio to its own recent mean, so steady noise
   crosses its threshold whatever its level. A snare hit also needs a rattle
   flux that is not steady: over the last DRUMS_STEADY_S its standard
   deviation is over DRUMS_STEADY_SPREAD / sqrt (bins) times its mean. In
   white, pink and brown noise it is 2.9 to 3.4 / sqrt (bins) on average (22
   to 96 kHz, 60 and 120 frames a second, windows of 512 to 4096), and 8 of
   450 minutes of noise had a snare once it had started. What still has false
   snares:
   - noise, for DRUMS_STEADY_S after any louder sound, a clap or a song;
   - a mains buzz, whose harmonics rise out of the hiss in the rattle band and
     beat against the frames: 504 to 600 a minute for a 50 Hz sawtooth with
     hiss 20 dB below it and a 1024-point window, as without the test.
   Of the snares in 22 mixes of MDB Drums it leaves 72.6 of 73.2 % found at
   30000 Hz, hop 500, window 1024, where one song loses over 3 points (90 to
   67 %), and 78.8 of 79.9 % at 44100, 512, 1024, where four do (the worst 90
   to 43 %) (2026-12-27). */
#define DRUMS_STEADY_S 0.75
#define DRUMS_STEADY_SPREAD 4.5
#define DRUMS_NORM_EPS ((smpl_t)1e-3)
/* larger magnitudes, infinity included, are read as this one: an infinity
   would stay in the running means */
#define DRUMS_MAGNITUDE_MAX 1e30

/* kick or bass: the features of a kick hit, each frame's own measures kept
   for the frames from 2 before a hit to DRUMS_KICK_DELAY after it. The
   frequencies, times and sizes are those the classifier was trained at: a
   1024-point window, a hop of 500 at 30 kHz. */
#define DRUMS_KICK_DELAY 2 /* frames after the hit it is decided on */
#define DRUMS_KICK_NFRAMES (DRUMS_KICK_DELAY + 3)
#define DRUMS_KICK_NBANDS 9
#define DRUMS_KICK_NLOW 10 /* low bins, every 30000 / 1024 Hz */
#define DRUMS_KICK_NCENT 8 /* the first 8 of them make the centroid */
#define DRUMS_KICK_LOW_DF (30000. / 1024.)
#define DRUMS_KICK_REF_S 2.  /* the level reference, an average of 2 s */
#define DRUMS_KICK_ODF_S 0.4 /* the onset functions' recent mean */
#define DRUMS_KICK_BLOCK_S (25. / 30000.) /* the envelope's blocks */
#define DRUMS_KICK_LP_HZ 150.
#define DRUMS_KICK_HP_HZ 3000.
#define DRUMS_KICK_THRESHOLD 0.3
static const double drums_kick_edges[DRUMS_KICK_NBANDS + 1] = {
    20., 60., 120., 250., 500., 1000., 2000., 4000., 8000., 15000.};

/* a second order Butterworth section, transposed direct form II */
typedef struct {
  double b0, b1, b2, a1, a2, z1, z2;
} drums_biquad_t;

/* one frame's measures, in dB where they are levels */
typedef struct {
  double band[DRUMS_KICK_NBANDS];
  double ref; /* the level reference at this frame */
  double low[DRUMS_KICK_NLOW];
  double lowc;                 /* low band centroid, Hz */
  double lpmax, pkpos, rise;   /* 150 Hz low-passed envelope */
  double hpe;                  /* energy above 3 kHz */
  double odfrel[DRUMS_NCLASS]; /* onset functions against their mean */
  smpl_t hit[DRUMS_NCLASS];    /* hits of this frame (aubio_drums_do), the
                                  snare's untested, as in training */
} drums_kick_frame_t;

struct _aubio_drums_t {
  uint_t buf_size, hop_size, samplerate;
  uint_t lo[DRUMS_NFUNC], hi[DRUMS_NFUNC]; /* bins, hi excluded */
  smpl_t lambda[DRUMS_NFUNC];
  fvec_t *prev; /* log magnitudes of the previous frame */
  uint_t has_prev;
  uint_t nmean; /* frames in the means */
  /* running means over the last nmean frames, kept as ring sums */
  fvec_t *hist[DRUMS_NFUNC + DRUMS_NCLASS];
  double sum[DRUMS_NFUNC + DRUMS_NCLASS];
  uint_t pos, filled;
  fvec_t *rattle; /* the snare rattle's flux, DRUMS_STEADY_S of it */
  uint_t rattle_pos, rattle_filled;
  uint_t over[DRUMS_NCLASS];  /* over the threshold on the last frame */
  uint_t since[DRUMS_NCLASS]; /* frames since the last hit */
  /* the snare without the test for steady noise, see drums_priv.h: its hit on
     the last frame, and the same state as above */
  uint_t untested, untested_over, untested_since;
  uint_t gap[DRUMS_NCLASS]; /* minimum frames between hits */
  smpl_t sensitivity;
  /* kick or bass */
  uint_t kband_lo[DRUMS_KICK_NBANDS], kband_hi[DRUMS_KICK_NBANDS];
  uint_t klow_bin[DRUMS_KICK_NLOW]; /* interpolate between it and +1 */
  double klow_frac[DRUMS_KICK_NLOW], klow_hz[DRUMS_KICK_NLOW];
  double pscale;    /* powers as with a 1024-point window */
  double ref_alpha; /* the level reference's step a frame */
  double ref_level;
  uint_t nblocks; /* envelope blocks a hop */
  drums_biquad_t lp, hp;
  uint_t nodf; /* frames in the onset functions' recent mean */
  fvec_t *odf_hist[DRUMS_NCLASS];
  double odf_sum[DRUMS_NCLASS];
  uint_t odf_pos, odf_filled;
  drums_kick_frame_t frames[DRUMS_KICK_NFRAMES];
  uint_t kpos;  /* where the next frame goes */
  uint_t kseen; /* frames since the reset, up to NFRAMES */
  smpl_t kick_threshold;
  smpl_t kfeat[AUBIO_DRUMS_KICK_NFEAT];
  /* the kick template: an average of the earlier hits stage 1 found likely
     kicks, over the features of DRUMS_KICK_TMPL_COLS */
  smpl_t tmpl[DRUMS_KICK_NTMPL];
  uint_t tmpl_count; /* updates since the reset */
  double tmpl_last;  /* the frame of the last update */
  double kframe;     /* frames since the reset */
};

static uint_t drums_kick_setup(aubio_drums_t *o);

aubio_drums_t *new_aubio_drums(uint_t buf_size, uint_t hop_size,
                               uint_t samplerate) {
  aubio_drums_t *o;
  uint_t i, nbins;
  if ((sint_t)buf_size < 2) {
    AUBIO_ERR("drums: got buf_size %d, but can not be < 2\n", buf_size);
    return NULL;
  }
  if ((sint_t)hop_size < 1) {
    AUBIO_ERR("drums: got hop_size %d, but can not be < 1\n", hop_size);
    return NULL;
  }
  if ((sint_t)samplerate < 1) {
    AUBIO_ERR("drums: got samplerate %d, but can not be < 1\n", samplerate);
    return NULL;
  }
  o = AUBIO_NEW(aubio_drums_t);
  if (!o)
    return NULL;
  nbins = buf_size / 2 + 1;
  o->buf_size = buf_size;
  o->hop_size = hop_size;
  o->samplerate = samplerate;
  o->sensitivity = 1.;
  o->nmean = (uint_t)floor(DRUMS_MEAN_S * samplerate / hop_size + .5);
  if (o->nmean < 1)
    o->nmean = 1;
  o->prev = new_fvec(nbins);
  if (!o->prev)
    goto beach;
  for (i = 0; i < DRUMS_NFUNC + DRUMS_NCLASS; i++) {
    o->hist[i] = new_fvec(o->nmean);
    if (!o->hist[i])
      goto beach;
  }
  o->rattle = new_fvec(
      MAX(2, (uint_t)floor(DRUMS_STEADY_S * samplerate / hop_size + .5)));
  if (!o->rattle)
    goto beach;
  for (i = 0; i < DRUMS_NFUNC; i++) {
    double df = (double)samplerate / buf_size;
    /* limited before they are converted: with a window of many seconds a
       bin number does not fit a uint_t */
    uint_t lo = (uint_t)MIN(ceil(drums_lo[i] / df), (double)nbins);
    uint_t hi = (uint_t)MIN(floor(drums_hi[i] / df), (double)nbins) + 1;
    if (lo < 1)
      lo = 1;
    if (hi > nbins)
      hi = nbins;
    if (lo >= hi) { /* a band narrower than a bin, or above Nyquist */
      lo = MIN(lo, nbins - 1);
      hi = lo + 1;
    }
    o->lo[i] = lo;
    o->hi[i] = hi;
    /* the same compression whatever the window: magnitudes grow with it */
    o->lambda[i] = (smpl_t)(drums_lambda[i] * 1024. / buf_size);
  }
  for (i = 0; i < DRUMS_NCLASS; i++) {
    uint_t g = (uint_t)floor(drums_gap[i] * samplerate / hop_size + .5);
    o->gap[i] = g;
  }
  if (drums_kick_setup(o) != AUBIO_OK)
    goto beach;
  aubio_drums_reset(o);
  return o;
beach:
  del_aubio_drums(o);
  return NULL;
}

void del_aubio_drums(aubio_drums_t *o) {
  uint_t i;
  if (!o)
    return;
  if (o->prev)
    del_fvec(o->prev);
  for (i = 0; i < DRUMS_NFUNC + DRUMS_NCLASS; i++)
    if (o->hist[i])
      del_fvec(o->hist[i]);
  if (o->rattle)
    del_fvec(o->rattle);
  for (i = 0; i < DRUMS_NCLASS; i++)
    if (o->odf_hist[i])
      del_fvec(o->odf_hist[i]);
  AUBIO_FREE(o);
}

void aubio_drums_reset(aubio_drums_t *o) {
  uint_t i;
  fvec_zeros(o->prev);
  o->has_prev = 0;
  for (i = 0; i < DRUMS_NFUNC + DRUMS_NCLASS; i++) {
    fvec_zeros(o->hist[i]);
    o->sum[i] = 0.;
  }
  o->pos = 0;
  o->filled = 0;
  fvec_zeros(o->rattle);
  o->rattle_pos = 0;
  o->rattle_filled = 0;
  for (i = 0; i < DRUMS_NCLASS; i++) {
    o->over[i] = 0;
    o->since[i] = UINT_MAX / 2;
  }
  o->untested = 0;
  o->untested_over = 0;
  o->untested_since = UINT_MAX / 2;
  for (i = 0; i < DRUMS_NCLASS; i++) {
    fvec_zeros(o->odf_hist[i]);
    o->odf_sum[i] = 0.;
  }
  o->odf_pos = 0;
  o->odf_filled = 0;
  o->lp.z1 = o->lp.z2 = o->hp.z1 = o->hp.z2 = 0.;
  AUBIO_MEMSET(o->frames, 0, sizeof(o->frames));
  o->kpos = 0;
  o->kseen = 0;
  AUBIO_MEMSET(o->kfeat, 0, sizeof(o->kfeat));
  AUBIO_MEMSET(o->tmpl, 0, sizeof(o->tmpl));
  o->tmpl_count = 0;
  o->tmpl_last = 0.;
  o->kframe = 0.;
}

/* a bin's power, scaled, at least 1e-12 */
static double drums_pow(smpl_t m, double scale) {
  double v = (double)m;
  if (!(v > 0.))
    v = 0.; /* also NaN */
  if (!(v < DRUMS_MAGNITUDE_MAX))
    v = DRUMS_MAGNITUDE_MAX;
  return v * v * scale + 1e-12;
}

/* a bin's magnitude, compressed */
static smpl_t drums_log_magnitude(smpl_t m, smpl_t lambda) {
  if (!(m > 0))
    m = 0.; /* also NaN */
  if (m > (smpl_t)DRUMS_MAGNITUDE_MAX)
    m = (smpl_t)DRUMS_MAGNITUDE_MAX;
  return DRUMS_LOG1P(lambda * m);
}

/* the band flux of function f on this frame, from the previous frame's log
   magnitudes; the caller updates prev afterwards */
static smpl_t drums_flux(aubio_drums_t *o, const cvec_t *g, uint_t f) {
  uint_t j, last = g->length - 1;
  smpl_t lam = o->lambda[f], acc = 0.;
  for (j = o->lo[f]; j < o->hi[f]; j++) {
    smpl_t l = drums_log_magnitude(g->norm[j], lam), p;
    /* the largest of the three neighbours in the previous frame */
    p = o->prev->data[j];
    if (j > 0 && o->prev->data[j - 1] > p)
      p = o->prev->data[j - 1];
    if (j < last && o->prev->data[j + 1] > p)
      p = o->prev->data[j + 1];
    if (l > p)
      acc += l - p;
  }
  return acc / (smpl_t)(o->hi[f] - o->lo[f]);
}

/* mean of the ring of series i, before this frame is added */
static smpl_t drums_mean(const aubio_drums_t *o, uint_t i) {
  return o->filled ? (smpl_t)(o->sum[i] / o->filled) : (smpl_t)0.;
}

/* whether the rattle's flux, this frame's included, varies more than that of
   steady noise */
static uint_t drums_rattle_moves(const aubio_drums_t *o) {
  double s = 0., s2 = 0., c = DRUMS_STEADY_SPREAD;
  uint_t j, n = o->rattle_filled, bins = o->hi[2] - o->lo[2];
  for (j = 0; j < n; j++) {
    double v = (double)o->rattle->data[j];
    s += v;
    s2 += v * v;
  }
  /* variance > c^2 / bins * mean^2, times n^2 */
  return n * s2 - s * s > c * c / bins * s * s;
}

/* the onsets of one frame: the 6 values of aubio_drums_do() in out */
static void drums_detect(aubio_drums_t *o, const cvec_t *fftgrain,
                         smpl_t *out) {
  smpl_t flux[DRUMS_NFUNC], odf[DRUMS_NCLASS], mean[DRUMS_NFUNC + DRUMS_NCLASS];
  uint_t i, j;
  for (i = 0; i < DRUMS_NFUNC; i++)
    flux[i] = o->has_prev ? drums_flux(o, fftgrain, i) : (smpl_t)0.;
  /* keep this frame's log magnitudes for the next; only the bands' bins
     and their neighbours are read */
  for (i = 0; i < DRUMS_NFUNC; i++) {
    uint_t a = o->lo[i] > 0 ? o->lo[i] - 1 : 0;
    uint_t b = MIN(o->hi[i] + 1, fftgrain->length);
    for (j = a; j < b; j++)
      o->prev->data[j] = drums_log_magnitude(fftgrain->norm[j], o->lambda[i]);
  }
  o->has_prev = 1;
  for (i = 0; i < DRUMS_NFUNC + DRUMS_NCLASS; i++)
    mean[i] = drums_mean(o, i);
  odf[0] = flux[0];
  odf[1] = DRUMS_SQRT((flux[1] / (mean[1] + DRUMS_NORM_EPS)) *
                      (flux[2] / (mean[2] + DRUMS_NORM_EPS)));
  odf[2] = flux[3];
  o->rattle->data[o->rattle_pos] = flux[2];
  o->rattle_pos = (o->rattle_pos + 1) % o->rattle->length;
  if (o->rattle_filled < o->rattle->length)
    o->rattle_filled++;
  for (i = 0; i < DRUMS_NCLASS; i++) {
    /* the threshold from the mean of the frames before this one */
    smpl_t m = mean[DRUMS_NFUNC + i];
    smpl_t thr =
        (smpl_t)drums_delta[i] + (smpl_t)drums_alpha[i] * o->sensitivity * m;
    /* a snare may cross the threshold a frame before it has moved the rattle
     * enough, and is then a hit on that later frame: with the test on the
     * crossing alone, 0.5 points fewer were found in the MDB Drums mixes */
    uint_t over = odf[i] > thr && (i != 1 || drums_rattle_moves(o));
    uint_t hit =
        o->filled > 0 && over && !o->over[i] && o->since[i] >= o->gap[i];
    if (i == 1) {
      o->untested = o->filled > 0 && odf[i] > thr && !o->untested_over &&
                    o->untested_since >= o->gap[i];
      o->untested_over = odf[i] > thr;
      if (o->untested)
        o->untested_since = 0;
      else if (o->untested_since < UINT_MAX / 2)
        o->untested_since++;
    }
    if (o->since[i] < UINT_MAX / 2)
      o->since[i]++;
    if (hit) {
      out[i] = thr > 0 ? MAX(odf[i] / thr, (smpl_t)1.) : (smpl_t)1.;
      o->since[i] = 0;
    } else {
      out[i] = 0.;
    }
    out[3 + i] = odf[i] / (m + DRUMS_NORM_EPS);
    o->over[i] = over;
  }
  /* push this frame into the means */
  for (i = 0; i < DRUMS_NFUNC + DRUMS_NCLASS; i++) {
    smpl_t v = i < DRUMS_NFUNC ? flux[i] : odf[i - DRUMS_NFUNC];
    if (o->filled == o->nmean)
      o->sum[i] -= (double)o->hist[i]->data[o->pos];
    o->hist[i]->data[o->pos] = v;
    o->sum[i] += (double)v;
  }
  o->pos = (o->pos + 1) % o->nmean;
  if (o->filled < o->nmean)
    o->filled++;
}

void aubio_drums_do(aubio_drums_t *o, const cvec_t *fftgrain, fvec_t *out) {
  if (!fftgrain || !out) {
    AUBIO_ERR("drums: got a NULL spectrum or output\n");
    return;
  }
  if (fftgrain->length != o->buf_size / 2 + 1 || out->length != 6) {
    AUBIO_ERR("drums: expected a spectrum of %d bins and an output of 6,"
              " got %d and %d\n",
              o->buf_size / 2 + 1, fftgrain->length, out->length);
    return;
  }
  drums_detect(o, fftgrain, out->data);
}

uint_t aubio_drums_get_untested_snare(const aubio_drums_t *o) {
  return o->untested;
}

/* ---- kick or bass */

static void drums_butter2(drums_biquad_t *f, double fc, double sr,
                          uint_t high) {
  /* scipy.signal.butter(2, fc, btype, fs=sr): the bilinear transform with
     the cut-off prewarped */
  double k = tan(PI * fc / sr), k2 = k * k, s2 = sqrt(2.);
  double n = 1. / (1. + s2 * k + k2);
  if (high) {
    f->b0 = n;
    f->b1 = -2. * n;
  } else {
    f->b0 = k2 * n;
    f->b1 = 2. * k2 * n;
  }
  f->b2 = f->b0;
  f->a1 = 2. * (k2 - 1.) * n;
  f->a2 = (1. - s2 * k + k2) * n;
  f->z1 = f->z2 = 0.;
}

static double drums_biquad(drums_biquad_t *f, double x) {
  double y = f->b0 * x + f->z1;
  f->z1 = f->b1 * x - f->a1 * y + f->z2;
  f->z2 = f->b2 * x - f->a2 * y;
  return y;
}

static uint_t drums_kick_setup(aubio_drums_t *o) {
  uint_t i, nbins = o->buf_size / 2 + 1;
  double sr = (double)o->samplerate, df = sr / o->buf_size, nyq = .45 * sr;
  for (i = 0; i < DRUMS_KICK_NBANDS; i++) {
    /* the bins of [lo, hi) Hz */
    double lo = ceil(drums_kick_edges[i] / df);
    double hi = ceil(drums_kick_edges[i + 1] / df);
    o->kband_lo[i] = (uint_t)MIN(lo, (double)nbins);
    o->kband_hi[i] = (uint_t)MIN(hi, (double)nbins);
  }
  for (i = 0; i < DRUMS_KICK_NLOW; i++) {
    double f = (i + 1) * DRUMS_KICK_LOW_DF, b = f / df;
    uint_t k;
    /* compared before the conversion: a b of 2^32 or more would wrap, or
       saturate so that k + 1 is 0, and pass for a bin inside the spectrum */
    if (b >= (double)(nbins - 1)) {
      k = nbins - 2;
      b = (double)(nbins - 1);
    } else {
      k = (uint_t)floor(b);
    }
    o->klow_hz[i] = f;
    o->klow_bin[i] = k;
    o->klow_frac[i] = b - k;
  }
  /* a window of N points gives powers N^2 times a signal's */
  o->pscale = (1024. / o->buf_size) * (1024. / o->buf_size);
  o->ref_alpha = o->hop_size / (DRUMS_KICK_REF_S * sr);
  if (o->ref_alpha > 1.)
    o->ref_alpha = 1.;
  /* at most a block a sample, limited before the conversion: a huge hop at a
     tiny rate gives more blocks than a uint_t holds */
  o->nblocks = (uint_t)MIN(floor(o->hop_size / (DRUMS_KICK_BLOCK_S * sr) + .5),
                           (double)o->hop_size);
  if (o->nblocks < 1)
    o->nblocks = 1;
  drums_butter2(&o->lp, MIN(DRUMS_KICK_LP_HZ, nyq), sr, 0);
  drums_butter2(&o->hp, MIN(DRUMS_KICK_HP_HZ, nyq), sr, 1);
  o->nodf = (uint_t)floor(DRUMS_KICK_ODF_S * sr / o->hop_size + .5);
  if (o->nodf < 1)
    o->nodf = 1;
  for (i = 0; i < DRUMS_NCLASS; i++) {
    o->odf_hist[i] = new_fvec(o->nodf);
    if (!o->odf_hist[i])
      return AUBIO_FAIL;
  }
  o->kick_threshold = (smpl_t)DRUMS_KICK_THRESHOLD;
  return AUBIO_OK;
}

/* measure this frame: its spectrum, its samples and its onsets */
static void drums_kick_frame(aubio_drums_t *o, const cvec_t *g,
                             const fvec_t *in, const smpl_t *det) {
  drums_kick_frame_t *fr = &o->frames[o->kpos];
  uint_t i, j, k, nbins = g->length, hop = in->length, nb = o->nblocks;
  double tot = 0., cw = 0., cs = 0., best = 0., prev = 0., peak = 0., hpe = 0.;
  uint_t argpk = 0;
  /* spectrum: the power of each bin, as with a 1024-point window */
#define DRUMS_P(b) (drums_pow(g->norm[b], o->pscale))
  for (k = 1; k < nbins; k++)
    tot += DRUMS_P(k);
  tot = 10. * log10(tot);
  for (i = 0; i < DRUMS_KICK_NBANDS; i++) {
    double p = 0.;
    for (k = o->kband_lo[i]; k < o->kband_hi[i]; k++)
      p += DRUMS_P(k);
    fr->band[i] = 10. * log10(p + 1e-12);
  }
  for (i = 0; i < DRUMS_KICK_NLOW; i++) {
    double t = o->klow_frac[i];
    double p =
        (1. - t) * DRUMS_P(o->klow_bin[i]) + t * DRUMS_P(o->klow_bin[i] + 1);
    fr->low[i] = 10. * log10(p);
    if (i < DRUMS_KICK_NCENT) {
      cw += p * o->klow_hz[i];
      cs += p;
    }
  }
#undef DRUMS_P
  fr->lowc = cw / cs;
  if (o->kseen == 0)
    o->ref_level = tot;
  else
    o->ref_level += (tot - o->ref_level) * o->ref_alpha;
  fr->ref = o->ref_level;
  /* samples: the low-passed envelope's peak in each block, the energy of
     the high-passed signal */
  for (j = 0, i = 0; j < nb; j++) {
    uint_t end = (uint_t)(((unsigned long long)(j + 1) * hop) / nb);
    double m = 0.;
    for (; i < end; i++) {
      double x = (double)in->data[i];
      double y, h;
      if (!(x > -1e30 && x < 1e30))
        x = 0.; /* also NaN */
      y = fabs(drums_biquad(&o->lp, x));
      h = drums_biquad(&o->hp, x);
      if (y > m)
        m = y;
      hpe += h * h;
    }
    if (j > 0 && m - prev > best)
      best = m - prev;
    if (m > peak) {
      peak = m;
      argpk = j;
    }
    prev = m;
  }
  fr->lpmax = 20. * log10(peak + 1e-9);
  fr->pkpos = (double)argpk / nb;
  fr->rise = best / (peak + 1e-9);
  fr->hpe = 10. * log10(hpe / hop + 1e-12);
  /* onsets: each function against its mean over the last 0.4 s */
  for (i = 0; i < DRUMS_NCLASS; i++) {
    double v = (double)det[3 + i];
    double mu = o->odf_filled ? o->odf_sum[i] / o->odf_filled : 0.;
    fr->odfrel[i] = log1p(v / (mu + 1e-4));
    fr->hit[i] = i == 1 ? (smpl_t)o->untested : det[i];
    if (o->odf_filled == o->nodf)
      o->odf_sum[i] -= (double)o->odf_hist[i]->data[o->odf_pos];
    o->odf_hist[i]->data[o->odf_pos] = det[3 + i];
    o->odf_sum[i] += (double)det[3 + i];
  }
  o->odf_pos = (o->odf_pos + 1) % o->nodf;
  if (o->odf_filled < o->nodf)
    o->odf_filled++;
  o->kpos = (o->kpos + 1) % DRUMS_KICK_NFRAMES;
  if (o->kseen < DRUMS_KICK_NFRAMES)
    o->kseen++;
}

/* the frame `age` frames before the newest, or the first frame since the
   reset if there were not that many */
static const drums_kick_frame_t *drums_kick_at(const aubio_drums_t *o,
                                               uint_t age) {
  if (age >= o->kseen)
    age = o->kseen - 1;
  return &o->frames[(o->kpos + DRUMS_KICK_NFRAMES - 1 - age) %
                    DRUMS_KICK_NFRAMES];
}

/* the features of the hit DRUMS_KICK_DELAY frames before the newest, in
   the order the classifier was trained with */
static void drums_kick_features(const aubio_drums_t *o, smpl_t *x) {
  const drums_kick_frame_t *f[DRUMS_KICK_NFRAMES]; /* frames -2 .. L */
  const drums_kick_frame_t *c;
  double ref;
  sint_t k;
  uint_t b, n = 0;
  for (k = -2; k <= DRUMS_KICK_DELAY; k++)
    f[k + 2] = drums_kick_at(o, (uint_t)(DRUMS_KICK_DELAY - k));
#define F(k) (f[(k) + 2])
  c = F(0);
  ref = c->ref;
  for (k = -1; k <= DRUMS_KICK_DELAY; k++)
    for (b = 0; b < DRUMS_KICK_NBANDS; b++)
      x[n++] = (smpl_t)(F(k)->band[b] - ref);
  for (b = 0; b < DRUMS_KICK_NBANDS; b++)
    x[n++] = (smpl_t)(c->band[b] - F(-2)->band[b]);
  for (k = 0; k <= DRUMS_KICK_DELAY; k++) {
    double mx = F(k)->low[0];
    for (b = 1; b < DRUMS_KICK_NLOW; b++)
      mx = MAX(mx, F(k)->low[b]);
    for (b = 0; b < DRUMS_KICK_NLOW; b++)
      x[n++] = (smpl_t)(F(k)->low[b] - mx);
  }
  for (b = 0; b < DRUMS_KICK_NLOW; b++)
    x[n++] = (smpl_t)(c->low[b] - F(-1)->low[b]);
  for (k = -1; k <= DRUMS_KICK_DELAY; k++) {
    x[n++] = (smpl_t)F(k)->lowc;
    x[n++] = (smpl_t)(F(k)->lpmax - ref);
    x[n++] = (smpl_t)(F(k)->hpe - ref);
    x[n++] = (smpl_t)F(k)->rise;
    x[n++] = (smpl_t)F(k)->pkpos;
  }
  for (k = 1; k <= DRUMS_KICK_DELAY; k++) {
    x[n++] = (smpl_t)(F(k)->lpmax - c->lpmax);
    x[n++] = (smpl_t)(F(k)->lowc - c->lowc);
  }
  for (b = 0; b < DRUMS_NCLASS; b++)
    x[n++] = (smpl_t)c->odfrel[b];
  x[n++] = c->hit[1] > 0 ? (smpl_t)1. : (smpl_t)0.;
  x[n++] = c->hit[2] > 0 ? (smpl_t)1. : (smpl_t)0.;
#undef F
}

/* a boosted tree ensemble: the probability that a hit is a kick drum */
static smpl_t drums_kick_trees(const aubio_nn_trees_t *t, const smpl_t *x) {
  double s;
#if HAVE_AUBIO_DOUBLE
  /* the trees compare float32 features */
  float xf[AUBIO_DRUMS_KICK_NFEAT];
  uint_t i;
  for (i = 0; i < AUBIO_DRUMS_KICK_NFEAT; i++)
    xf[i] = (float)x[i];
  aubio_nn_trees_sum(t, xf, &s);
#else
  aubio_nn_trees_sum(t, x, &s);
#endif
  return (smpl_t)aubio_nn_sigmoid(s);
}

/* stage 1, on the first DRUMS_KICK_NFEAT1 features */
static smpl_t drums_kick_stage1(const smpl_t *x) {
  return drums_kick_trees(&drums_kick_s1, x);
}

/* stage 2, on all of them */
static smpl_t drums_kick_stage2(const smpl_t *x) {
  return drums_kick_trees(&drums_kick_s2, x);
}

/* the template features, after the first DRUMS_KICK_NFEAT1: each column
   less the template, the cosine of the two, the seconds since the
   template's last update (at most 30) and its updates (at most 20); zeros,
   30 s and 0 before there is a template */
static void drums_kick_tmpl_features(const aubio_drums_t *o, smpl_t *x) {
  smpl_t *y = x + DRUMS_KICK_NFEAT1;
  uint_t j;
  if (o->tmpl_count == 0) {
    for (j = 0; j < DRUMS_KICK_NTMPL; j++)
      y[j] = 0.;
    y[DRUMS_KICK_NTMPL] = 0.;
    y[DRUMS_KICK_NTMPL + 1] = (smpl_t)DRUMS_KICK_TMPL_MAX_S;
    y[DRUMS_KICK_NTMPL + 2] = 0.;
  } else {
    double vt = 0., vv = 0., tt = 0., age;
    for (j = 0; j < DRUMS_KICK_NTMPL; j++) {
      smpl_t v = x[drums_kick_tmpl_cols[j]], t = o->tmpl[j];
      y[j] = v - t;
      vt += (double)v * (double)t;
      vv += (double)v * (double)v;
      tt += (double)t * (double)t;
    }
    /* from the last hit that updated it to this one */
    age = (o->kframe - DRUMS_KICK_DELAY - o->tmpl_last) * o->hop_size /
          o->samplerate;
    y[DRUMS_KICK_NTMPL] = (smpl_t)(vt / (sqrt(vv) * sqrt(tt) + 1e-9));
    y[DRUMS_KICK_NTMPL + 1] = (smpl_t)MIN(age, DRUMS_KICK_TMPL_MAX_S);
    y[DRUMS_KICK_NTMPL + 2] = (smpl_t)MIN(o->tmpl_count, DRUMS_KICK_TMPL_MAX_N);
  }
}

/* a hit stage 1 finds a likely kick moves the template towards it */
static void drums_kick_tmpl_update(aubio_drums_t *o, const smpl_t *x, smpl_t p0,
                                   double frame) {
  const smpl_t a = (smpl_t)DRUMS_KICK_TMPL_ALPHA;
  const smpl_t b = (smpl_t)(1. - DRUMS_KICK_TMPL_ALPHA);
  uint_t j;
  if (!(p0 > (smpl_t)DRUMS_KICK_TMPL_P0))
    return;
  for (j = 0; j < DRUMS_KICK_NTMPL; j++) {
    smpl_t v = x[drums_kick_tmpl_cols[j]];
    o->tmpl[j] = o->tmpl_count ? b * o->tmpl[j] + a * v : v;
  }
  o->tmpl_last = frame;
  o->tmpl_count++;
}

void aubio_drums_do_kick(aubio_drums_t *o, const cvec_t *fftgrain,
                         const fvec_t *input, fvec_t *out) {
  const drums_kick_frame_t *c;
  if (!fftgrain || !input || !out) {
    AUBIO_ERR("drums: got a NULL spectrum, input or output\n");
    return;
  }
  if (fftgrain->length != o->buf_size / 2 + 1 || input->length != o->hop_size ||
      out->length != AUBIO_DRUMS_KICK_NOUT) {
    AUBIO_ERR("drums: expected a spectrum of %d bins, %d samples and an"
              " output of %d, got %d, %d and %d\n",
              o->buf_size / 2 + 1, o->hop_size, AUBIO_DRUMS_KICK_NOUT,
              fftgrain->length, input->length, out->length);
    return;
  }
  drums_detect(o, fftgrain, out->data);
  drums_kick_frame(o, fftgrain, input, out->data);
  o->kframe += 1.;
  out->data[6] = 0.;
  out->data[7] = 0.;
  if (o->kseen <= DRUMS_KICK_DELAY)
    return;
  c = drums_kick_at(o, DRUMS_KICK_DELAY);
  if (c->hit[0] > 0) {
    smpl_t p0, p;
    drums_kick_features(o, o->kfeat);
    p0 = drums_kick_stage1(o->kfeat);
    drums_kick_tmpl_features(o, o->kfeat);
    p = drums_kick_stage2(o->kfeat);
    /* after it is used: the template holds earlier hits only */
    drums_kick_tmpl_update(o, o->kfeat, p0, o->kframe - DRUMS_KICK_DELAY);
    out->data[6] = p;
    out->data[7] = p >= o->kick_threshold ? c->hit[0] : (smpl_t)0.;
  }
}

uint_t aubio_drums_set_threshold(aubio_drums_t *o, smpl_t sensitivity) {
  if (!((double)sensitivity >= 0.25) || !(sensitivity <= 4)) {
    AUBIO_ERR("drums: threshold factor %f is not between 0.25 and 4\n",
              (double)sensitivity);
    return AUBIO_FAIL;
  }
  o->sensitivity = sensitivity;
  return AUBIO_OK;
}

smpl_t aubio_drums_get_threshold(const aubio_drums_t *o) {
  return o->sensitivity;
}

uint_t aubio_drums_set_kick_threshold(aubio_drums_t *o, smpl_t threshold) {
  if (!(threshold >= 0) || !(threshold <= 1)) {
    AUBIO_ERR("drums: kick threshold %f is not between 0 and 1\n",
              (double)threshold);
    return AUBIO_FAIL;
  }
  o->kick_threshold = threshold;
  return AUBIO_OK;
}

smpl_t aubio_drums_get_kick_threshold(const aubio_drums_t *o) {
  return o->kick_threshold;
}

uint_t aubio_drums_get_kick_delay(const aubio_drums_t *o) {
  (void)o;
  return DRUMS_KICK_DELAY;
}

void aubio_drums_get_kick_features(const aubio_drums_t *o, fvec_t *features) {
  uint_t i;
  if (!features || features->length != AUBIO_DRUMS_KICK_NFEAT) {
    AUBIO_ERR("drums: expected an output of %d features, got %d\n",
              AUBIO_DRUMS_KICK_NFEAT, features ? features->length : 0);
    return;
  }
  for (i = 0; i < AUBIO_DRUMS_KICK_NFEAT; i++)
    features->data[i] = o->kfeat[i];
}

smpl_t aubio_drums_kick_probability(const aubio_drums_t *o,
                                    const fvec_t *features) {
  (void)o;
  if (!features || features->length != AUBIO_DRUMS_KICK_NFEAT) {
    AUBIO_ERR("drums: expected %d features, got %d\n", AUBIO_DRUMS_KICK_NFEAT,
              features ? features->length : 0);
    return 0.;
  }
  return drums_kick_stage2(features->data);
}
