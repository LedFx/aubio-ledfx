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
#include "musicutils.h"
#include "spectral/phasevoc.h"
#include "spectral/spectral_priv.h"
#include "onset/drums.h"
#include "tempo/tempo.h"
#include "tempo/sections.h"
#include "nn/nn.h"
/* the classifier's weights and the thresholds chosen with them, generated
   by scripts/sections/export_model.py; src/nn runs them */
#include "tempo/sections_model.h"

#ifndef SECTIONS_RISER_H
#define SECTIONS_RISER_H 0
#define SECTIONS_RISER_KNEE .5
#endif

#if SECTIONS_NFEAT != AUBIO_SECTIONS_NFEAT
#error "sections_model.h does not have the features of sections.c"
#endif
#if SECTIONS_LGB_NTREES == 0 && SECTIONS_GRU_N == 0
#error "sections_model.h has neither trees nor GRUs"
#endif

#define SEC_NCLASS 4
#define SEC_NBANDS 9
/* the longest beat whose hops are kept, in seconds; a longer gap between
   two beats (after a silence) is read from its last part only */
#define SEC_MAX_BEAT_S 2.
/* level floors: -100 dB for the band levels, about -120 dB a bin for the
   flatness */
#define SEC_DB_FLOOR 1e-10
#define SEC_FLAT_FLOOR 1e-12
/* the default silence threshold, in dB, see aubio_sections_set_silence() */
#define SEC_SILENCE_DB -70.
/* each drum onset function is read against its own recent mean, which is
   near 0 at the start and after silence or a quiet passage, where one hop
   can read 1e6 against a median under 1: the cap keeps such a hop out of the
   beat series' long averages (99.9 % of the hops of music read under 70) */
#define SEC_ODF_MAX 100.
/* a hop with a sample beyond this, or not finite, is broken, not loud: its
   spectrum overflows, and one infinite level stays in the averages and the
   networks' states for good. 32-bit integer samples stay under it */
#define SEC_SAMPLE_MAX 1e10
/* silence this long (seconds) ends what was heard before: the beat after it
   is only part of a beat, as the first beat after a reset is */
#define SEC_GAP_S 1.

static const double sec_band_edges[SEC_NBANDS + 1] = { 20., 60., 120., 250.,
  500., 1000., 2000., 4000., 8000., 15000. };

/* the series kept for each hop of the current beat */
enum {
  H_RMS = SEC_NBANDS, H_LFLAT, H_LCENT, H_ODK, H_ODS, H_ODH,
  H_LOW, H_KICK, H_HAT, H_SNARE, SEC_NHOP
};

/* the series measured on each beat, in the order of the features */
enum {
  S_RMS = SEC_NBANDS, S_LFLAT, S_LCENT, S_ODK, S_ODS, S_ODH,
  S_PUMP, S_KONF, S_KON, S_KOFF, S_HAT, S_SNARE, SEC_NSER
};

/* lags of the beat series kept: 16 beats and this one */
#define SEC_NLAG 17
/* the "since" counters stop at this many beats */
#define SEC_SINCE_CAP 64.

/* the state of one beat series */
typedef struct {
  double e2, e4, e8, e16, e128;   /* EMAs over 2, 4, ... beats */
  double dmax;                    /* decaying maximum of e4 */
  double h4[SEC_NLAG], h8[SEC_NLAG], h16[SEC_NLAG];
} sec_series_t;

struct _aubio_sections_t {
  uint_t buf_size, hop_size, samplerate;
  smpl_t silence;       /* hops quieter than this, in dB, are silence */
  aubio_pvoc_t *pv;
  cvec_t *spec;
  fvec_t *zeros;        /* a hop of silence, to clear the windows */
  aubio_drums_t *drums;
  fvec_t *drums_out;
  /* bins */
  uint_t band_lo[SEC_NBANDS], band_hi[SEC_NBANDS];
  uint_t flat_lo, flat_hi;
  /* the hops since the last beat, as a ring of SEC_NHOP series */
  smpl_t *hops;
  uint_t cap, pos, since_beat;
  /* silent hops in a row, and whether the next beat is only part of one */
  uint_t silent_run, partial;
  /* the tempo object's last beat */
  uint_t last_ref, has_ref;
  /* hops until the beat reported is analysed, 0 when none waits */
  uint_t pending;
  /* beat series */
  sec_series_t ser[SEC_NSER];
  double since_kon, since_pump, since_nopump, since_quiet;
  uint_t nbeats;
  float feat[SECTIONS_NFEAT];
  /* the classifier */
  float h[SECTIONS_GRU_N > 0 ? SECTIONS_GRU_N : 1][SECTIONS_GRU_H];
  float hr[SECTIONS_RISER_H > 0 ? SECTIONS_RISER_H : 1];   /* riser GRU */
  double prob[SEC_NCLASS];        /* smoothed probabilities */
  double riser_s;                 /* smoothed riser, before its knee */
  double riser;
  uint_t section;
  double intensity;
  uint_t breakdown, low_count;
  uint_t drop_start;
  uint_t run;                     /* beats since the last drop beat */
  unsigned char hist[SECTIONS_DROP_LOOKBACK];   /* buildup or breakdown */
  uint_t hist_pos, hist_count;
};

static void sections_classify (aubio_sections_t *o, const float *x);

aubio_sections_t *
new_aubio_sections (uint_t buf_size, uint_t hop_size, uint_t samplerate)
{
  aubio_sections_t *o;
  uint_t i, nbins;
  double n;
  if ((sint_t)buf_size < 32 || (buf_size & (buf_size - 1)) != 0) {
    AUBIO_ERR ("sections: got buf_size %d, but it must be a power of two"
        " from 32\n", buf_size);
    return NULL;
  }
  if ((sint_t)hop_size < 1 || hop_size > buf_size) {
    AUBIO_ERR ("sections: got hop_size %d, but it must be from 1 to"
        " buf_size\n", hop_size);
    return NULL;
  }
  if ((sint_t)samplerate < 8000) {
    AUBIO_ERR ("sections: got samplerate %d, but can not be < 8000\n",
        samplerate);
    return NULL;
  }
  /* the classifier was trained on a 1024-point window at 30 kHz (34 ms);
     1024 and 2048 points at 44.1 kHz (23 and 46 ms) scored within 0.01 of
     it, a window more than twice as long or as short reads differently */
  if (buf_size * 30000. > 2. * 1024. * samplerate
      || buf_size * 30000. * 2. < 1024. * samplerate) {
    AUBIO_WRN ("sections: a %d-point window at %d Hz is %.0f ms, but the"
        " classifier was trained on 34 ms (1024 points at 30 kHz); use a"
        " window of 17 to 68 ms\n", buf_size, samplerate,
        1000. * buf_size / samplerate);
  }
  o = AUBIO_NEW (aubio_sections_t);
  if (!o) return NULL;
  o->buf_size = buf_size;
  o->hop_size = hop_size;
  o->samplerate = samplerate;
  o->silence = (smpl_t)SEC_SILENCE_DB;
  nbins = buf_size / 2 + 1;
  n = (double)buf_size / samplerate;   /* bins per Hz */
  for (i = 0; i < SEC_NBANDS; i++) {
    /* the bins whose frequency is in [lo, hi) */
    o->band_lo[i] = MIN ((uint_t)ceil (sec_band_edges[i] * n), nbins);
    o->band_hi[i] = MIN ((uint_t)ceil (sec_band_edges[i + 1] * n), nbins);
  }
  /* flatness over the bins strictly between 100 Hz and 10 kHz */
  o->flat_lo = MIN ((uint_t)floor (100. * n) + 1, nbins);
  o->flat_hi = MIN ((uint_t)ceil (10000. * n), nbins);
  o->cap = (uint_t)ceil (SEC_MAX_BEAT_S * samplerate / hop_size);
  if (o->cap < 4) o->cap = 4;
  o->hops = AUBIO_ARRAY (smpl_t, o->cap * SEC_NHOP);
  o->pv = new_aubio_pvoc (buf_size, hop_size);
  o->spec = new_cvec (buf_size);
  o->zeros = new_fvec (hop_size);
  o->drums = new_aubio_drums (buf_size, hop_size, samplerate);
  o->drums_out = new_fvec (6);
  if (!o->hops || !o->pv || !o->spec || !o->zeros || !o->drums
      || !o->drums_out)
    goto beach;
  aubio_sections_reset (o);
  return o;
beach:
  del_aubio_sections (o);
  return NULL;
}

void
del_aubio_sections (aubio_sections_t *o)
{
  if (!o) return;
  if (o->hops) AUBIO_FREE (o->hops);
  if (o->pv) del_aubio_pvoc (o->pv);
  if (o->spec) del_cvec (o->spec);
  if (o->zeros) del_fvec (o->zeros);
  if (o->drums) del_aubio_drums (o->drums);
  if (o->drums_out) del_fvec (o->drums_out);
  AUBIO_FREE (o);
}

void
aubio_sections_reset (aubio_sections_t *o)
{
  uint_t i, j;
  /* clear the phase vocoders' windows with silence */
  for (i = 0; i * o->hop_size < o->buf_size; i++)
    aubio_pvoc_do_norm (o->pv, o->zeros, o->spec);
  aubio_drums_reset (o->drums);
  for (i = 0; i < o->cap * SEC_NHOP; i++) o->hops[i] = 0.;
  o->pos = 0;
  o->since_beat = 0;
  o->silent_run = 0;
  o->partial = 1;
  o->has_ref = 0;
  o->last_ref = 0;
  o->pending = 0;
  for (i = 0; i < SEC_NSER; i++) {
    sec_series_t *s = &o->ser[i];
    s->e2 = s->e4 = s->e8 = s->e16 = s->e128 = 0.;
    s->dmax = 0.;
    for (j = 0; j < SEC_NLAG; j++) s->h4[j] = s->h8[j] = s->h16[j] = 0.;
  }
  o->since_kon = o->since_pump = o->since_nopump = o->since_quiet
    = SEC_SINCE_CAP;
  o->nbeats = 0;
  for (i = 0; i < SECTIONS_NFEAT; i++) o->feat[i] = 0.f;
  for (i = 0; i < SECTIONS_GRU_N; i++)
    for (j = 0; j < SECTIONS_GRU_H; j++) o->h[i][j] = 0.f;
  for (j = 0; j < (SECTIONS_RISER_H > 0 ? SECTIONS_RISER_H : 1); j++)
    o->hr[j] = 0.f;
  o->prob[0] = 1.;
  for (i = 1; i < SEC_NCLASS; i++) o->prob[i] = 0.;
  o->riser_s = 0.;
  o->riser = 0.;
  o->section = 0;
  o->intensity = SECTIONS_W_OTHER;
  o->breakdown = 0;
  o->low_count = 0;
  o->drop_start = 0;
  o->run = 0;
  for (i = 0; i < SECTIONS_DROP_LOOKBACK; i++) o->hist[i] = 0;
  o->hist_pos = 0;
  o->hist_count = 0;
}

/* a drum onset function's value, capped */
static smpl_t
sections_odf (smpl_t v)
{
  if (!(v > 0.)) return 0.;   /* also NaN */
  return v < SEC_ODF_MAX ? v : (smpl_t)SEC_ODF_MAX;
}

/* whether every sample of a hop is finite and of a possible size */
static uint_t
sections_usable (const fvec_t *input)
{
  uint_t i;
  for (i = 0; i < input->length; i++)
    if (!(fabs ((double)input->data[i]) < SEC_SAMPLE_MAX)) return 0;   /* also NaN */
  return 1;
}

/* measure one hop and push it into the ring. A silent hop is only taken
   into the phase vocoder's window: it is left out of the analysis, so that
   silence before a track or between two leaves the state as the music
   before it left it. A broken hop is read as silence */
static void
sections_hop (aubio_sections_t *o, const fvec_t *input)
{
  smpl_t *h = o->hops + o->pos * SEC_NHOP;
  const smpl_t *m = o->spec->norm;
  uint_t i, k, nbins = o->spec->length;
  double scale = 2. / o->buf_size, tot = 0., cen = 0., lsum = 0., psum = 0.;
  double hz = (double)o->samplerate / o->buf_size;
  if (!sections_usable (input)) input = o->zeros;
  aubio_pvoc_do_norm (o->pv, input, o->spec);
  if (aubio_silence_detection (input, o->silence)) {
    if (o->silent_run < UINT_MAX / 2) o->silent_run++;
    if (o->silent_run * o->hop_size >= SEC_GAP_S * o->samplerate)
      o->partial = 1;
    return;
  }
  o->silent_run = 0;
  /* clean the spectrum: NaN or negative magnitudes read as 0 */
  for (k = 0; k < nbins; k++)
    if (!(o->spec->norm[k] > 0)) o->spec->norm[k] = 0.;
  aubio_drums_do (o->drums, o->spec, o->drums_out);
  for (i = 0; i < SEC_NBANDS; i++) {
    double p = 0.;
    for (k = o->band_lo[i]; k < o->band_hi[i]; k++) {
      double a = m[k] * scale;
      p += a * a;
    }
    h[i] = (smpl_t)(10. * log10 (p + SEC_DB_FLOOR));
  }
  for (k = 0; k < nbins; k++) {
    double a = m[k] * scale, p = a * a;
    tot += p;
    cen += p * k * hz;
  }
  for (k = o->flat_lo; k < o->flat_hi; k++) {
    double a = m[k] * scale, p = a * a;
    lsum += (double)LOG ((smpl_t)(p + SEC_FLAT_FLOOR));
    psum += p;
  }
  h[H_RMS] = (smpl_t)(10. * log10 (tot + SEC_DB_FLOOR));
  if (o->flat_hi > o->flat_lo) {
    double nf = (double)(o->flat_hi - o->flat_lo);
    double flat = exp (lsum / nf) / (psum / nf + SEC_FLAT_FLOOR);
    h[H_LFLAT] = (smpl_t)log (flat + 1e-6);
  } else {
    h[H_LFLAT] = 0.;
  }
  h[H_LCENT] = (smpl_t)log (cen / (tot + SEC_FLAT_FLOOR) + 1.);
  h[H_ODK] = sections_odf (o->drums_out->data[3]);
  h[H_ODS] = sections_odf (o->drums_out->data[4]);
  h[H_ODH] = sections_odf (o->drums_out->data[5]);
  h[H_LOW] = (smpl_t)(.5 * (h[0] + h[1]));
  h[H_KICK] = o->drums_out->data[0] > 0 ? 1. : 0.;
  h[H_SNARE] = o->drums_out->data[1] > 0 ? 1. : 0.;
  h[H_HAT] = o->drums_out->data[2] > 0 ? 1. : 0.;
  o->pos = (o->pos + 1) % o->cap;
  if (o->since_beat < o->cap) o->since_beat++;
}

/* hop j of the m hops of this beat, 0 the oldest */
static const smpl_t *
sections_hop_at (const aubio_sections_t *o, uint_t m, uint_t j)
{
  uint_t p = (o->pos + o->cap - m + j) % o->cap;
  return o->hops + p * SEC_NHOP;
}

/* follow one beat series: write its features, return how many */
static uint_t
sections_series (aubio_sections_t *o, uint_t i, double v, float *f)
{
  sec_series_t *s = &o->ser[i];
  uint_t k = o->nbeats, n = 0;
  uint_t cur = k % SEC_NLAG;
#define SEC_LAG(hist, l) (hist[((k >= (l)) ? k - (l) : 0) % SEC_NLAG])
  if (k == 0) {
    s->e2 = s->e4 = s->e8 = s->e16 = s->e128 = v;
    s->dmax = -1e9;
  } else {
    s->e2 += (v - s->e2) / 2.;
    s->e4 += (v - s->e4) / 4.;
    s->e8 += (v - s->e8) / 8.;
    s->e16 += (v - s->e16) / 16.;
    s->e128 += (v - s->e128) / 128.;
  }
  s->dmax = MAX (s->e4, s->dmax - SECTIONS_DECMAX);
  s->h4[cur] = s->e4;
  s->h8[cur] = s->e8;
  s->h16[cur] = s->e16;
  /* the level of the bands and of the onset functions is left out: only
     their changes are features */
  if (i >= S_LFLAT && !(i >= S_ODK && i <= S_ODH)) {
    f[n++] = (float)s->e4;
    f[n++] = (float)s->e16;
  }
  f[n++] = (float)(s->e4 - SEC_LAG (s->h4, 8));
  f[n++] = (float)(s->e16 - SEC_LAG (s->h16, 16));
  f[n++] = (float)(s->e4 - s->e128);
  if (i <= S_RMS) f[n++] = (float)(s->e4 - s->dmax);
  if (i >= S_LFLAT && !(i >= S_ODK && i <= S_ODH)) f[n++] = (float)v;
  f[n++] = (float)(v - SEC_LAG (s->h16, 1));
  f[n++] = (float)(s->e2 - SEC_LAG (s->h8, 2));
#undef SEC_LAG
  return n;
}

static double
sections_since (double s, uint_t cond)
{
  return cond ? 0. : MIN (SEC_SINCE_CAP, s + 1.);
}

/* the features of the beat that ends on this hop */
static void
sections_beat (aubio_sections_t *o, smpl_t bpm)
{
  double base[SEC_NSER], mean[SEC_NHOP];
  uint_t m = o->since_beat, i, j, n = 0;
  float *f = o->feat;
  /* a beat with only silence since the last one: nothing to analyse */
  if (m == 0) return;
  /* the first beat after a reset or a long silence has no beat before it:
     its hops are not a whole beat (and may hold the lead-in), so the beat
     series start at the next one */
  if (o->partial) {
    o->partial = 0;
    return;
  }
  for (i = 0; i < SEC_NHOP; i++) mean[i] = 0.;
  for (j = 0; j < m; j++) {
    const smpl_t *h = sections_hop_at (o, m, j);
    for (i = 0; i < SEC_NHOP; i++) mean[i] += h[i];
  }
  for (i = 0; i <= H_ODH; i++) base[i] = mean[i] / m;
  /* the low band in the first quarter of the beat against the rest, and
     the share of the kick onset function in that quarter */
  base[S_PUMP] = 0.;
  base[S_KONF] = 0.;
  if (m >= 4) {
    uint_t q = MAX (1, m / 4);
    double a = 0., b = 0., ka = 0., kb = 0.;
    for (j = 0; j < m; j++) {
      const smpl_t *h = sections_hop_at (o, m, j);
      if (j < q) { a += h[H_LOW]; ka += h[H_ODK]; }
      else { b += h[H_LOW]; kb += h[H_ODK]; }
    }
    base[S_PUMP] = a / q - b / (m - q);
    base[S_KONF] = (ka + kb) > 0. ? ka / (ka + kb) : .25;
  }
  /* kick hits near the beat (in its first 15 % or last 5 %) and between */
  base[S_KON] = base[S_KOFF] = 0.;
  for (j = 0; j < m; j++) {
    const smpl_t *h = sections_hop_at (o, m, j);
    if (h[H_KICK] > 0) {
      double d = j + 1.;
      if (d < .15 * m || (m - d) < .05 * m) base[S_KON] += 1.;
      else base[S_KOFF] += 1.;
    }
  }
  base[S_HAT] = mean[H_HAT];
  base[S_SNARE] = mean[H_SNARE];
  for (i = 0; i < SEC_NSER; i++)
    n += sections_series (o, i, base[i], f + n);
  o->since_kon = sections_since (o->since_kon, base[S_KON] > 0);
  o->since_pump = sections_since (o->since_pump, base[S_PUMP] > 3.);
  o->since_nopump = sections_since (o->since_nopump, base[S_PUMP] < 1.);
  o->since_quiet = sections_since (o->since_quiet,
      o->ser[S_RMS].e4 - o->ser[S_RMS].dmax < -6.);
  f[n++] = (float)log1p (o->since_kon);
  f[n++] = (float)log1p (o->since_pump);
  f[n++] = (float)log1p (o->since_nopump);
  f[n++] = (float)log1p (o->since_quiet);
  f[n++] = isfinite (bpm) ? (float)bpm : 0.f;   /* 0: no tempo */
  AUBIO_ASSERT (n == SECTIONS_NFEAT);
  sections_classify (o, f);
}

static void
sections_write (const aubio_sections_t *o, fvec_t *out)
{
  uint_t i;
  for (i = 0; i < SEC_NCLASS; i++) out->data[i] = (smpl_t)o->prob[i];
  out->data[4] = (smpl_t)o->intensity;
  out->data[5] = (smpl_t)o->breakdown;
  out->data[6] = (smpl_t)o->drop_start;
  out->data[7] = (smpl_t)o->riser;
}

void
aubio_sections_do (aubio_sections_t *o, const fvec_t *input,
    aubio_tempo_t *tempo, fvec_t *out)
{
  uint_t last, beat;
  if (input->length != o->hop_size || out->length != AUBIO_SECTIONS_NOUT
      || !tempo) {
    AUBIO_ERR ("sections: expected an input of %d, a tempo object and an"
        " output of %d, got %d and %d\n", o->hop_size, AUBIO_SECTIONS_NOUT,
        input->length, out->length);
    return;
  }
  sections_hop (o, input);
  last = aubio_tempo_get_last (tempo);
  beat = o->has_ref && last != o->last_ref;
  o->last_ref = last;
  o->has_ref = 1;
  o->drop_start = 0;
  if (beat) {
    /* a tempo object with a phase advance reports each beat that much
       early: analyse the beat on its own hop, as it was trained */
    double adv = aubio_tempo_get_phase_advance_s (tempo);
    uint_t d = adv > 0. ? (uint_t)floor (adv * o->samplerate / o->hop_size
        + .5) : 0;
    if (o->pending) {
      /* the last one still waits: take it now */
      sections_beat (o, aubio_tempo_get_bpm (tempo));
      o->since_beat = 0;
    }
    o->pending = d + 1;
  }
  if (o->pending && --o->pending == 0) {
    sections_beat (o, aubio_tempo_get_bpm (tempo));
    o->since_beat = 0;
  }
  sections_write (o, out);
}

void
aubio_sections_do_features (aubio_sections_t *o, const fvec_t *features,
    fvec_t *out)
{
  uint_t i;
  if (features->length != AUBIO_SECTIONS_NFEAT
      || out->length != AUBIO_SECTIONS_NOUT) {
    AUBIO_ERR ("sections: expected %d features and an output of %d, got %d"
        " and %d\n", AUBIO_SECTIONS_NFEAT, AUBIO_SECTIONS_NOUT,
        features->length, out->length);
    return;
  }
  for (i = 0; i < SECTIONS_NFEAT; i++) o->feat[i] = (float)features->data[i];
  o->drop_start = 0;
  sections_classify (o, o->feat);
  sections_write (o, out);
}

/* ---- the classifier */

/* one step of class GRU g: update its state, add its probabilities to p */
static void
sections_gru (aubio_sections_t *o, uint_t g, const float *xn, double *p)
{
#if SECTIONS_GRU_N > 0
  float z0[SECTIONS_GRU_H], y[SEC_NCLASS];
  float scratch[AUBIO_NN_GRU_SCRATCH (SECTIONS_GRU_H)];
  double out[SEC_NCLASS];
  uint_t i;
  aubio_nn_dense (&sections_gru_in[g], xn, z0);
  aubio_nn_tanh (z0, SECTIONS_GRU_H);
  aubio_nn_gru_step (&sections_gru_rnn[g], z0, o->h[g], scratch);
  aubio_nn_dense (&sections_gru_out[g], o->h[g], y);
  for (i = 0; i < SEC_NCLASS; i++) out[i] = y[i];
  aubio_nn_softmax (out, SEC_NCLASS);
  for (i = 0; i < SEC_NCLASS; i++) p[i] += out[i];
#else
  (void)o; (void)g; (void)xn; (void)p;
#endif
}

/* one step of the riser GRU: its output, from 0 to 1 */
static double
sections_riser_gru (aubio_sections_t *o, const float *xn)
{
#if SECTIONS_RISER_H > 0
  float z0[SECTIONS_RISER_H], y;
  float scratch[AUBIO_NN_GRU_SCRATCH (SECTIONS_RISER_H)];
  aubio_nn_dense (&sections_rgru_in, xn, z0);
  aubio_nn_tanh (z0, SECTIONS_RISER_H);
  aubio_nn_gru_step (&sections_rgru_rnn, z0, o->hr, scratch);
  aubio_nn_dense (&sections_rgru_out, o->hr, &y);
  return aubio_nn_sigmoid ((double)y);
#else
  (void)o; (void)xn;
  return 0.;
#endif
}

static void
sections_classify (aubio_sections_t *o, const float *x)
{
  double pl[SEC_NCLASS], pg[SEC_NCLASS], p[SEC_NCLASS];
  float xn[SECTIONS_NFEAT];
  static const double w[SEC_NCLASS] = { SECTIONS_W_OTHER,
    SECTIONS_W_BUILDUP, SECTIONS_W_DROP, SECTIONS_W_BREAKDOWN };
  uint_t i, g, best = 0;
  double inten = 0., riser = 0.;
  aubio_nn_scale (&sections_scale, x, xn);
  for (i = 0; i < SEC_NCLASS; i++) pg[i] = 0.;
  for (g = 0; g < SECTIONS_GRU_N; g++) sections_gru (o, g, xn, pg);
  riser = sections_riser_gru (o, xn);
#if SECTIONS_LGB_NTREES > 0
  /* the trees and the mean of the GRUs, averaged */
  aubio_nn_trees_sum (&sections_lgb, x, pl);
  aubio_nn_softmax (pl, SEC_NCLASS);
  for (i = 0; i < SEC_NCLASS; i++)
    p[i] = SECTIONS_GRU_N > 0 ? .5 * (pl[i] + pg[i] / SECTIONS_GRU_N) : pl[i];
#else
  /* the mean of the GRUs */
  (void)pl;
  for (i = 0; i < SEC_NCLASS; i++) p[i] = pg[i] / SECTIONS_GRU_N;
#endif
  /* smooth over the beats */
  for (i = 0; i < SEC_NCLASS; i++)
    o->prob[i] = o->nbeats == 0 ? p[i]
      : SECTIONS_SMOOTH * o->prob[i] + (1. - SECTIONS_SMOOTH) * p[i];
  for (i = 1; i < SEC_NCLASS; i++) if (o->prob[i] > o->prob[best]) best = i;
  /* the riser, smoothed as the probabilities, then stretched so that its
     operating point (the knee) reads 0.5 */
  o->riser_s = o->nbeats == 0 ? riser
    : SECTIONS_SMOOTH * o->riser_s + (1. - SECTIONS_SMOOTH) * riser;
  o->riser = o->riser_s <= SECTIONS_RISER_KNEE
    ? .5 * o->riser_s / SECTIONS_RISER_KNEE
    : .5 + .5 * (o->riser_s - SECTIONS_RISER_KNEE) / (1. - SECTIONS_RISER_KNEE);
  for (i = 0; i < SEC_NCLASS; i++) inten += w[i] * o->prob[i];
  o->intensity = inten;
  /* the breakdown flag: on after the intensity stays under "on" for "hold"
     beats, off once it is over "off" */
  if (!o->breakdown) {
    o->low_count = inten < SECTIONS_FLAG_ON ? o->low_count + 1 : 0;
    if (o->low_count >= SECTIONS_FLAG_HOLD) o->breakdown = 1;
  } else if (inten > SECTIONS_FLAG_OFF) {
    o->breakdown = 0;
    o->low_count = 0;
  }
  /* a drop start: into a drop after enough beats without one, with some
     buildup or breakdown just before */
  if (o->nbeats > 0) {
    if (best == 2 && o->section != 2 && o->run >= SECTIONS_DROP_GAP
        && o->hist_count >= SECTIONS_DROP_NEED)
      o->drop_start = 1;
    o->run = best == 2 ? 0 : o->run + 1;
  }
  {
    unsigned char bb = (best == 1 || best == 3);
    o->hist_count += bb;
    o->hist_count -= o->hist[o->hist_pos];
    o->hist[o->hist_pos] = bb;
    o->hist_pos = (o->hist_pos + 1) % SECTIONS_DROP_LOOKBACK;
  }
  o->section = best;
  o->nbeats++;
}

uint_t
aubio_sections_get_section (const aubio_sections_t *o)
{
  return o->section;
}

smpl_t
aubio_sections_get_intensity (const aubio_sections_t *o)
{
  return (smpl_t)o->intensity;
}

uint_t
aubio_sections_get_breakdown (const aubio_sections_t *o)
{
  return o->breakdown;
}

smpl_t
aubio_sections_get_riser (const aubio_sections_t *o)
{
  return (smpl_t)o->riser;
}

uint_t
aubio_sections_get_beats (const aubio_sections_t *o)
{
  return o->nbeats;
}

uint_t
aubio_sections_set_silence (aubio_sections_t *o, smpl_t silence)
{
  if (!(silence <= 0.)) {
    AUBIO_ERR ("sections: got a silence threshold of %f dB, but it must be"
        " at most 0\n", silence);
    return AUBIO_FAIL;
  }
  o->silence = silence;
  return AUBIO_OK;
}

smpl_t
aubio_sections_get_silence (const aubio_sections_t *o)
{
  return o->silence;
}

void
aubio_sections_get_features (const aubio_sections_t *o, fvec_t *features)
{
  uint_t i;
  if (features->length != AUBIO_SECTIONS_NFEAT) {
    AUBIO_ERR ("sections: expected %d features, got %d\n",
        AUBIO_SECTIONS_NFEAT, features->length);
    return;
  }
  for (i = 0; i < SECTIONS_NFEAT; i++)
    features->data[i] = (smpl_t)o->feat[i];
}
