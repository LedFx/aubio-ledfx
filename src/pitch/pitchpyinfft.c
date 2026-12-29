/*
  Copyright (C) 2003-2013 Paul Brossier <piem@aubio.org> (yin function)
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

  The observation model and the hidden Markov model below are ported from
  librosa (librosa/core/pitch.py: pyin and __pyin_helper; librosa/sequence.py:
  transition_local and viterbi), which carries this notice:

  ISC License

  Copyright (c) 2013--2026, librosa development team.

  Permission to use, copy, modify, and/or distribute this software for any
  purpose with or without fee is hereby granted, provided that the above
  copyright notice and this permission notice appear in all copies.

  THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
  WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
  MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
  ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
  WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
  ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
  OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.

*/

#include "aubio_priv.h"
#include "fvec.h"
#include "cvec.h"
#include "mathutils.h"
#include "spectral/fft.h"
#include "pitch/pitchpyinfft.h"
#include "pitch/pitchpyinfft_priv.h"

// pitch bins: C1 (MIDI 24) to C8 (MIDI 108), 10 bins per semitone
#define PYIN_FMIN 32.703195662574829
#define PYIN_BINS_PER_SEMITONE 10
#define PYIN_N_BINS (84 * PYIN_BINS_PER_SEMITONE + 1)
// librosa.pyin defaults
#define PYIN_N_THRESHOLDS 100
#define PYIN_BETA_A 2
#define PYIN_BETA_B 18
#define PYIN_BOLTZMANN 2.
#define PYIN_NO_TROUGH_PROB 0.01
#define PYIN_SWITCH_PROB 0.01
#define PYIN_MAX_TRANSITION_RATE 35.92 // octaves per second
// log(0) stand-in for impossible observations, as log(p + 1e-300)
#define PYIN_LOG_FLOOR 1e-300
#define PYIN_MAX_LAG 64
#define PYIN_DEFAULT_LAG 0

struct _aubio_pitchpyinfft_t {
  uint_t samplerate;
  // yin function of yinfft
  fvec_t *win;      /**< temporal weighting window */
  fvec_t *winput;   /**< windowed input */
  fvec_t *sqrmag;   /**< weighted squared magnitude spectrum */
  fvec_t *weight;   /**< spectral weighting (psychoacoustic model) */
  fvec_t *fftout;   /**< Fourier transform output */
  aubio_fft_t *fft; /**< fft object */
  fvec_t *yin;      /**< yin function */
  // observation model
  uint_t min_period; /**< shortest period, in samples, for C8 */
  uint_t max_period; /**< longest period, in samples, for C1 */
  double beta_probs[PYIN_N_THRESHOLDS];   /**< prior over the thresholds */
  double beta_cdf[PYIN_N_THRESHOLDS + 1]; /**< its running sum */
  double *decay;                          /**< exp(-boltzmann * k) */
  double *boltz_norm;   /**< boltzmann pmf normalisation for n troughs */
  uint_t *trough;       /**< lags of the troughs, from min_period */
  uint_t *trough_first; /**< first threshold each trough is under */
  double *trough_prob;  /**< probability of each trough */
  smpl_t *obs;          /**< observation probabilities, 2 * n_bins */
  smpl_t *log_obs;      /**< their logarithm */
  smpl_t log_obs_floor; /**< the logarithm of an impossible observation */
  smpl_t *freqs;        /**< frequency of each pitch bin */
  // transitions
  uint_t half;          /**< half width of the triangular band */
  smpl_t *log_tri;      /**< log of the triangle weights, 2 * half + 1 */
  smpl_t *inv_norm;     /**< 1 / row sum of the transition matrix */
  smpl_t *log_inv_norm; /**< its logarithm */
  smpl_t log_stay;      /**< log(1 - switch probability) */
  smpl_t log_switch;    /**< log(switch probability) */
  // forward filter
  smpl_t *alpha;  /**< filtered state probabilities, 2 * n_bins */
  smpl_t *scaled; /**< alpha over the row sums, n_bins */
  smpl_t *sum_v;  /**< voiced mass reaching each bin */
  smpl_t *sum_u;  /**< unvoiced mass reaching each bin */
  double *prefix; /**< running sums of scaled, n_bins + 1 */
  double *boxes;  /**< running sums of its boxes, n_bins + half + 1 */
  // fixed-lag Viterbi
  smpl_t *deltas;    /**< (lag + 1) log scores of the best paths */
  smpl_t *max_v;     /**< best voiced predecessor score of each bin */
  smpl_t *max_u;     /**< best unvoiced predecessor score of each bin */
  smpl_t *pvoiced;   /**< (lag + 1) filtered voicing probabilities */
  uint_t lag;        /**< decoding lag, in frames */
  uint_t head;       /**< ring slot of the newest frame */
  uint_t frames;     /**< frames decoded, up to lag + 1 */
  smpl_t confidence; /**< voicing probability of the output frame */
};

// aubio's yinfft weighting (see pitchyinfft.c)
// clang-format off
static const double freqs[] = {
     0.,    20.,    25.,   31.5,    40.,    50.,    63.,    80.,   100.,   125.,
   160.,   200.,   250.,   315.,   400.,   500.,   630.,   800.,  1000.,  1250.,
  1600.,  2000.,  2500.,  3150.,  4000.,  5000.,  6300.,  8000.,  9000., 10000.,
 12500., 15000., 20000., 25100., -1.
};

static const double weight[] = {
  -75.8,  -70.1,  -60.8,  -52.1,  -44.2,  -37.5,  -31.3,  -25.6,  -20.9,  -16.5,
  -12.6,  -9.60,  -7.00,  -4.70,  -3.00,  -1.80,  -0.80,  -0.20,  -0.00,   0.50,
   1.60,   3.20,   5.40,   7.80,   8.10,   5.30,  -2.40,  -11.1,  -12.8,  -12.2,
  -7.40,  -17.8,  -17.8,  -17.8
};
// clang-format on

static void aubio_pitchpyinfft_yin(aubio_pitchpyinfft_t *o,
                                   const fvec_t *input);
static void aubio_pitchpyinfft_observe(aubio_pitchpyinfft_t *o);
static void aubio_pitchpyinfft_forward(aubio_pitchpyinfft_t *o);
static void aubio_pitchpyinfft_viterbi(aubio_pitchpyinfft_t *o,
                                       const smpl_t *prev, smpl_t *next);
static uint_t aubio_pitchpyinfft_predecessor(const aubio_pitchpyinfft_t *o,
                                             const smpl_t *prev, uint_t state);
static uint_t aubio_pitchpyinfft_alloc_lag(aubio_pitchpyinfft_t *o, uint_t lag);

// regularized incomplete beta function I_x(a, b) for whole a and b
static double beta_cdf(double x, uint_t a, uint_t b) {
  uint_t n = a + b - 1, j;
  double sum = 0., binom = 1.;
  for (j = 0; j <= n; j++) {
    if (j > 0)
      binom = binom * (double)(n - j + 1) / (double)j;
    if (j >= a)
      sum += binom * pow(x, (double)j) * pow(1. - x, (double)(n - j));
  }
  return sum;
}

aubio_pitchpyinfft_t *new_aubio_pitchpyinfft(uint_t samplerate, uint_t bufsize,
                                             uint_t hopsize) {
  const uint_t last = sizeof(weight) / sizeof(weight[0]) - 1;
  const uint_t n = PYIN_N_BINS;
  uint_t i, j = 1, n_lags, max_semitones;
  double freq, a0, a1, f0, f1, w, norm;
  aubio_pitchpyinfft_t *o;

  if ((sint_t)samplerate < 1 || (sint_t)bufsize < 1 || (sint_t)hopsize < 1) {
    AUBIO_ERR("pitchpyinfft: got samplerate %d, buf_size %d and hop_size %d,"
              " but none can be < 1\n",
              samplerate, bufsize, hopsize);
    return NULL;
  }
  if (bufsize % 2 != 0) {
    // the yin function pairs bin l with bin bufsize - l, and takes bin
    // bufsize / 2 as the Nyquist bin, which only an even size has
    AUBIO_ERR("pitchpyinfft: buf_size %d is odd, but must be even\n", bufsize);
    return NULL;
  }
  o = AUBIO_NEW(aubio_pitchpyinfft_t);
  if (!o)
    return NULL;
  o->samplerate = samplerate;
  // periods of C8 and C1, inside the lags the yin function covers
  o->min_period =
      (uint_t)MAX(1., floor((double)samplerate / 4186.009044809578));
  o->max_period = (uint_t)ceil((double)samplerate / PYIN_FMIN);
  if (o->max_period > bufsize / 2)
    o->max_period = bufsize / 2;
  if (o->max_period < o->min_period + 2) {
    AUBIO_ERR("pitchpyinfft: buf_size %d is too short for samplerate %d\n",
              bufsize, samplerate);
    goto beach;
  }
  n_lags = o->max_period - o->min_period + 1;

  o->fft = new_aubio_fft(bufsize);
  if (!o->fft)
    goto beach;
  o->win = new_aubio_window("hanningz", bufsize);
  o->winput = new_fvec(bufsize);
  o->fftout = new_fvec(bufsize);
  o->sqrmag = new_fvec(bufsize);
  o->yin = new_fvec(bufsize / 2 + 1);
  o->weight = new_fvec(bufsize / 2 + 1);
  o->decay = AUBIO_ARRAY(double, n_lags + 1);
  o->boltz_norm = AUBIO_ARRAY(double, n_lags + 1);
  o->trough = AUBIO_ARRAY(uint_t, n_lags);
  o->trough_first = AUBIO_ARRAY(uint_t, n_lags);
  o->trough_prob = AUBIO_ARRAY(double, n_lags);
  o->obs = AUBIO_ARRAY(smpl_t, 2 * n);
  o->log_obs = AUBIO_ARRAY(smpl_t, 2 * n);
  o->freqs = AUBIO_ARRAY(smpl_t, n);
  o->inv_norm = AUBIO_ARRAY(smpl_t, n);
  o->log_inv_norm = AUBIO_ARRAY(smpl_t, n);
  o->alpha = AUBIO_ARRAY(smpl_t, 2 * n);
  o->scaled = AUBIO_ARRAY(smpl_t, n);
  o->sum_v = AUBIO_ARRAY(smpl_t, n);
  o->sum_u = AUBIO_ARRAY(smpl_t, n);
  o->max_v = AUBIO_ARRAY(smpl_t, n);
  o->max_u = AUBIO_ARRAY(smpl_t, n);
  if (!o->win || !o->winput || !o->fftout || !o->sqrmag || !o->yin ||
      !o->weight || !o->decay || !o->boltz_norm || !o->trough ||
      !o->trough_first || !o->trough_prob || !o->obs || !o->log_obs ||
      !o->freqs || !o->inv_norm || !o->log_inv_norm || !o->alpha ||
      !o->scaled || !o->sum_v || !o->sum_u || !o->max_v || !o->max_u)
    goto beach;

  // spectral weighting, as in new_aubio_pitchyinfft
  for (i = 0; i < o->weight->length; i++) {
    freq = (double)i / bufsize * samplerate;
    while (j < last && freq > freqs[j]) {
      j += 1;
    }
    if (freq >= freqs[last]) {
      w = weight[last];
    } else {
      a0 = weight[j - 1];
      f0 = freqs[j - 1];
      a1 = weight[j];
      f1 = freqs[j];
      if (f0 == f1) {
        w = a0;
      } else if (f0 == 0) {
        w = (a1 - a0) / f1 * freq + a0;
      } else {
        w = (a1 - a0) / (f1 - f0) * freq + (a0 - (a1 - a0) / (f1 / f0 - 1.));
      }
    }
    o->weight->data[i] = (smpl_t)pow(10., w * 0.05);
  }

  // beta prior over the thresholds 0.01, 0.02, ..., 1
  o->beta_cdf[0] = 0.;
  for (i = 0; i < PYIN_N_THRESHOLDS; i++) {
    o->beta_probs[i] =
        beta_cdf((double)(i + 1) / PYIN_N_THRESHOLDS, PYIN_BETA_A,
                 PYIN_BETA_B) -
        beta_cdf((double)i / PYIN_N_THRESHOLDS, PYIN_BETA_A, PYIN_BETA_B);
    o->beta_cdf[i + 1] = o->beta_cdf[i] + o->beta_probs[i];
  }
  // boltzmann pmf over the rank k of n troughs:
  // (1 - exp(-l)) exp(-l k) / (1 - exp(-l n))
  for (i = 0; i <= n_lags; i++) {
    o->decay[i] = exp(-PYIN_BOLTZMANN * i);
    o->boltz_norm[i] =
        i == 0 ? 0.
               : (1. - exp(-PYIN_BOLTZMANN)) / (1. - exp(-PYIN_BOLTZMANN * i));
  }
  for (i = 0; i < n; i++) {
    o->freqs[i] = (smpl_t)(PYIN_FMIN *
                           pow(2., (double)i / (12. * PYIN_BINS_PER_SEMITONE)));
  }

  // triangular band of transition_local, wide enough for the pitch to move
  // max_transition_rate octaves a second, at least a semitone per frame
  /* limited before the conversion, as a huge hop at a tiny rate does not fit
     a uint_t; the band is cut to the number of bins below anyway */
  max_semitones = (uint_t)MIN(
      floor(PYIN_MAX_TRANSITION_RATE * 12. * hopsize / samplerate + .5),
      (double)n);
  if (max_semitones < 1)
    max_semitones = 1;
  o->half = max_semitones * PYIN_BINS_PER_SEMITONE / 2;
  if (o->half > (n - 1) / 2)
    o->half = (n - 1) / 2;
  o->log_tri = AUBIO_ARRAY(smpl_t, 2 * o->half + 1);
  o->prefix = AUBIO_ARRAY(double, n + 1);
  o->boxes = AUBIO_ARRAY(double, n + o->half + 1);
  if (!o->log_tri || !o->prefix || !o->boxes)
    goto beach;
  for (i = 0; i < 2 * o->half + 1; i++) {
    sint_t k = (sint_t)i - (sint_t)o->half;
    w = (double)((sint_t)o->half + 1 - (k < 0 ? -k : k)) /
        (double)(o->half + 1);
    o->log_tri[i] = (smpl_t)log(w);
  }
  // each row of the band, cut at the ends of the pitch range, sums to 1
  for (i = 0; i < n; i++) {
    uint_t lo = i < o->half ? 0 : i - o->half;
    uint_t hi = i + o->half > n - 1 ? n - 1 : i + o->half;
    norm = 0.;
    for (j = lo; j <= hi; j++) {
      sint_t k = (sint_t)j - (sint_t)i;
      norm += (double)((sint_t)o->half + 1 - (k < 0 ? -k : k)) /
              (double)(o->half + 1);
    }
    o->inv_norm[i] = (smpl_t)(1. / norm);
    o->log_inv_norm[i] = (smpl_t)(-log(norm));
  }
  o->log_stay = (smpl_t)log(1. - PYIN_SWITCH_PROB);
  o->log_switch = (smpl_t)log(PYIN_SWITCH_PROB);
  o->log_obs_floor = (smpl_t)log(0. + PYIN_LOG_FLOOR);

  if (aubio_pitchpyinfft_alloc_lag(o, PYIN_DEFAULT_LAG) != AUBIO_OK)
    goto beach;
  return o;

beach:
  del_aubio_pitchpyinfft(o);
  return NULL;
}

void del_aubio_pitchpyinfft(aubio_pitchpyinfft_t *o) {
  if (!o)
    return;
  if (o->fft)
    del_aubio_fft(o->fft);
  if (o->win)
    del_fvec(o->win);
  if (o->winput)
    del_fvec(o->winput);
  if (o->fftout)
    del_fvec(o->fftout);
  if (o->sqrmag)
    del_fvec(o->sqrmag);
  if (o->yin)
    del_fvec(o->yin);
  if (o->weight)
    del_fvec(o->weight);
  if (o->decay)
    AUBIO_FREE(o->decay);
  if (o->boltz_norm)
    AUBIO_FREE(o->boltz_norm);
  if (o->trough)
    AUBIO_FREE(o->trough);
  if (o->trough_first)
    AUBIO_FREE(o->trough_first);
  if (o->trough_prob)
    AUBIO_FREE(o->trough_prob);
  if (o->obs)
    AUBIO_FREE(o->obs);
  if (o->log_obs)
    AUBIO_FREE(o->log_obs);
  if (o->freqs)
    AUBIO_FREE(o->freqs);
  if (o->log_tri)
    AUBIO_FREE(o->log_tri);
  if (o->inv_norm)
    AUBIO_FREE(o->inv_norm);
  if (o->log_inv_norm)
    AUBIO_FREE(o->log_inv_norm);
  if (o->alpha)
    AUBIO_FREE(o->alpha);
  if (o->scaled)
    AUBIO_FREE(o->scaled);
  if (o->sum_v)
    AUBIO_FREE(o->sum_v);
  if (o->sum_u)
    AUBIO_FREE(o->sum_u);
  if (o->prefix)
    AUBIO_FREE(o->prefix);
  if (o->boxes)
    AUBIO_FREE(o->boxes);
  if (o->deltas)
    AUBIO_FREE(o->deltas);
  if (o->max_v)
    AUBIO_FREE(o->max_v);
  if (o->max_u)
    AUBIO_FREE(o->max_u);
  if (o->pvoiced)
    AUBIO_FREE(o->pvoiced);
  AUBIO_FREE(o);
}

static uint_t aubio_pitchpyinfft_alloc_lag(aubio_pitchpyinfft_t *o,
                                           uint_t lag) {
  smpl_t *deltas = AUBIO_ARRAY(smpl_t, (lag + 1) * 2 * PYIN_N_BINS);
  smpl_t *pvoiced = AUBIO_ARRAY(smpl_t, lag + 1);
  if (!deltas || !pvoiced) {
    if (deltas)
      AUBIO_FREE(deltas);
    if (pvoiced)
      AUBIO_FREE(pvoiced);
    return AUBIO_FAIL;
  }
  if (o->deltas)
    AUBIO_FREE(o->deltas);
  if (o->pvoiced)
    AUBIO_FREE(o->pvoiced);
  o->deltas = deltas;
  o->pvoiced = pvoiced;
  o->lag = lag;
  o->head = 0;
  o->frames = 0;
  o->confidence = 0.;
  return AUBIO_OK;
}

uint_t aubio_pitchpyinfft_set_lag(aubio_pitchpyinfft_t *o, uint_t lag) {
  if (lag > PYIN_MAX_LAG) {
    AUBIO_ERR("pitchpyinfft: lag %d is above %d\n", lag, PYIN_MAX_LAG);
    return AUBIO_FAIL;
  }
  return aubio_pitchpyinfft_alloc_lag(o, lag);
}

uint_t aubio_pitchpyinfft_get_lag(aubio_pitchpyinfft_t *o) { return o->lag; }

smpl_t aubio_pitchpyinfft_get_confidence(aubio_pitchpyinfft_t *o) {
  return o->confidence;
}

void aubio_pitchpyinfft_do(aubio_pitchpyinfft_t *o, const fvec_t *input,
                           fvec_t *output) {
  const uint_t n = PYIN_N_BINS, size = 2 * PYIN_N_BINS;
  uint_t i, slot, state, step;
  smpl_t *delta, best, voiced;

  aubio_pitchpyinfft_yin(o, input);
  aubio_pitchpyinfft_observe(o);

  if (o->frames == 0) {
    // uniform initial state probabilities
    smpl_t total = 0.;
    for (i = 0; i < size; i++)
      total += o->obs[i];
    for (i = 0; i < size; i++)
      o->alpha[i] = o->obs[i] / total;
    o->head = 0;
    delta = o->deltas;
    for (i = 0; i < size; i++)
      delta[i] = o->log_obs[i];
  } else {
    smpl_t *prev = o->deltas + o->head * size;
    aubio_pitchpyinfft_forward(o);
    o->head = o->head == o->lag ? 0 : o->head + 1;
    delta = o->deltas + o->head * size;
    aubio_pitchpyinfft_viterbi(o, prev, delta);
  }
  if (o->frames <= o->lag)
    o->frames++;

  // keep the best path at 0
  best = delta[0];
  state = 0;
  for (i = 1; i < size; i++) {
    if (delta[i] > best) {
      best = delta[i];
      state = i;
    }
  }
  for (i = 0; i < size; i++)
    delta[i] -= best;

  voiced = 0.;
  for (i = 0; i < n; i++)
    voiced += o->alpha[i];
  o->pvoiced[o->head] = voiced;

  if (o->frames <= o->lag) {
    // the frame lag hops ago came before the first one
    output->data[0] = 0.;
    o->confidence = 0.;
    return;
  }
  // walk the best path back to the frame lag hops ago
  slot = o->head;
  for (step = 0; step < o->lag; step++) {
    uint_t prev_slot = slot == 0 ? o->lag : slot - 1;
    state =
        aubio_pitchpyinfft_predecessor(o, o->deltas + prev_slot * size, state);
    slot = prev_slot;
  }
  output->data[0] = state < n ? o->freqs[state] : (smpl_t)0.;
  o->confidence = o->pvoiced[slot];
}

// yinfft's cumulative mean normalized difference function, see
// aubio_pitchyinfft_do
static void aubio_pitchpyinfft_yin(aubio_pitchpyinfft_t *o,
                                   const fvec_t *input) {
  uint_t tau, l;
  uint_t length = o->fftout->length;
  fvec_t *fftout = o->fftout;
  fvec_t *yin = o->yin;
  smpl_t tmp = 0., sum = 0.;
  fvec_weighted_copy(input, o->win, o->winput);
  aubio_fft_do_complex(o->fft, o->winput, fftout);
  o->sqrmag->data[0] = SQR(fftout->data[0]);
  o->sqrmag->data[0] *= o->weight->data[0];
  for (l = 1; l < length / 2; l++) {
    o->sqrmag->data[l] = SQR(fftout->data[l]) + SQR(fftout->data[length - l]);
    o->sqrmag->data[l] *= o->weight->data[l];
    o->sqrmag->data[length - l] = o->sqrmag->data[l];
  }
  o->sqrmag->data[length / 2] = SQR(fftout->data[length / 2]);
  o->sqrmag->data[length / 2] *= o->weight->data[length / 2];
  for (l = 0; l < length / 2 + 1; l++) {
    sum += o->sqrmag->data[l];
  }
  sum *= 2;
  aubio_fft_do_complex(o->fft, o->sqrmag, fftout);
  yin->data[0] = 1.;
  for (tau = 1; tau < yin->length; tau++) {
    yin->data[tau] = sum - fftout->data[tau];
    tmp += yin->data[tau];
    if (tmp != 0) {
      yin->data[tau] *= (smpl_t)tau / tmp;
    } else {
      yin->data[tau] = 1.;
    }
  }
}

// pYIN observation probabilities from the yin function (librosa's
// __pyin_helper): every trough of yin under a threshold is a candidate, the
// shorter periods more likely, summed over the beta prior of thresholds
static void aubio_pitchpyinfft_observe(aubio_pitchpyinfft_t *o) {
  const uint_t n = PYIN_N_BINS;
  const uint_t n_lags = o->max_period - o->min_period + 1;
  const smpl_t *y = o->yin->data + o->min_period;
  uint_t m, r, k, nt = 0, below, rank, lowest = 0;
  double voiced = 0., unvoiced;

  for (m = 0; m < 2 * n; m++)
    o->obs[m] = 0.;

  // troughs: local minima, the first lag if lower than the second
  for (m = 0; m < n_lags; m++) {
    uint_t is_trough;
    if (m == 0) {
      is_trough = y[0] < y[1];
    } else {
      is_trough = y[m] < y[m - 1] && (m == n_lags - 1 || y[m] <= y[m + 1]);
    }
    if (is_trough) {
      double h = (double)y[m];
      // first threshold (k + 1) / 100 the trough is under
      k = !(h > 0.) ? 0
                    : (!(h < 1.) ? PYIN_N_THRESHOLDS
                                 : (uint_t)(h * PYIN_N_THRESHOLDS));
      while (k > 0 && h < (double)k / PYIN_N_THRESHOLDS)
        k--;
      while (k < PYIN_N_THRESHOLDS &&
             !(h < (double)(k + 1) / PYIN_N_THRESHOLDS))
        k++;
      o->trough[nt] = m;
      o->trough_first[nt] = k;
      o->trough_prob[nt] = 0.;
      if (y[m] < y[o->trough[lowest]])
        lowest = nt;
      nt++;
    }
  }

  if (nt > 0) {
    // under each threshold, a boltzmann prior over the troughs under it, in
    // order of period
    for (k = 0; k < PYIN_N_THRESHOLDS; k++) {
      double scale;
      below = 0;
      for (r = 0; r < nt; r++)
        below += o->trough_first[r] <= k;
      if (below == 0)
        continue;
      scale = o->beta_probs[k] * o->boltz_norm[below];
      rank = 0;
      for (r = 0; r < nt; r++) {
        if (o->trough_first[r] <= k) {
          o->trough_prob[r] += scale * o->decay[rank];
          rank++;
        }
      }
    }
    // thresholds no trough is under go to the lowest trough
    o->trough_prob[lowest] +=
        PYIN_NO_TROUGH_PROB * o->beta_cdf[o->trough_first[lowest]];

    for (r = 0; r < nt; r++) {
      double shift = 0., period, f0, b;
      sint_t bin;
      uint_t p = o->trough[r];
      if (o->trough_prob[r] == 0.)
        continue;
      // parabolic interpolation of the trough
      if (p > 0 && p < n_lags - 1) {
        double a = (double)y[p + 1] + (double)y[p - 1] - 2. * (double)y[p];
        double d = .5 * ((double)y[p + 1] - (double)y[p - 1]);
        if (fabs(d) < fabs(a))
          shift = -d / a;
      }
      period = o->min_period + p + shift;
      f0 = o->samplerate / period;
      b = floor(12. * PYIN_BINS_PER_SEMITONE * log2(f0 / PYIN_FMIN) + .5);
      // librosa clips to n, the first unvoiced state; keep to the voiced ones
      bin = b < 0. ? 0 : (b > n - 1 ? (sint_t)n - 1 : (sint_t)b);
      o->obs[bin] += (smpl_t)o->trough_prob[r];
    }
    for (m = 0; m < n; m++)
      voiced += (double)o->obs[m];
    if (voiced > 1.)
      voiced = 1.;
  }
  unvoiced = (1. - voiced) / n;
  for (m = n; m < 2 * n; m++)
    o->obs[m] = (smpl_t)unvoiced;
  // log(obs + floor), as librosa takes it. Most voiced states hold no trough
  // and every unvoiced state holds the same value, so the logarithm of each
  // distinct value is taken once: the same values as one log per state.
  for (m = 0; m < n; m++) {
    o->log_obs[m] = (double)o->obs[m] == 0.
                        ? o->log_obs_floor
                        : (smpl_t)log((double)o->obs[m] + PYIN_LOG_FLOOR);
  }
  {
    const smpl_t log_unvoiced = (smpl_t)log((double)o->obs[n] + PYIN_LOG_FLOOR);
    for (m = n; m < 2 * n; m++)
      o->log_obs[m] = log_unvoiced;
  }
}

/* dst[j] = max of src[i] + weights[j + half - i], over |i - j| <= half: the
   transition band of the Viterbi step, in log probabilities. For each weight
   k the outputs that read src[j + half - k] form one run, walked from offset
   0 of two base pointers: written as src[j + half - k] with j from jlo, GCC
   kept the loop scalar ("no vectype"), a quarter of the time of LedFx's
   whole per-hop analysis on x86-64 (2026-12-20). Every output still takes its candidates in the same order, k from
   0 up, so the results are the same to the bit. */
void aubio_pitchpyinfft_band_max(const smpl_t *src, const smpl_t *weights,
                                 smpl_t *dst, uint_t n, uint_t half) {
  uint_t j, k;
  for (j = 0; j < n; j++)
    dst[j] = (smpl_t)-INFINITY;
  for (k = 0; k < 2 * half + 1; k++) {
    /* j and j + half - k both in [0, n) */
    const sint_t shift = (sint_t)k - (sint_t)half;
    const sint_t lo = shift > 0 ? shift : 0;
    const sint_t hi = shift < 0 ? (sint_t)n + shift : (sint_t)n;
    const smpl_t w = weights[k];
    const smpl_t *s;
    smpl_t *d;
    uint_t m, len;
    if (hi <= lo)
      continue;
    s = src + (lo - shift);
    d = dst + lo;
    len = (uint_t)(hi - lo);
    for (m = 0; m < len; m++) {
      const smpl_t x = s[m] + w;
      d[m] = x > d[m] ? x : d[m];
    }
  }
}

/* dst[j] = sum_i src[i] (half + 1 - |i - j|) / (half + 1), over |i - j| <=
   half: the local transition band of librosa's transition_local. That
   triangle is a box of half + 1 bins run twice, divided by half + 1, and a
   box is the difference of two running sums, so each output takes a few
   additions instead of 2 * half + 1 multiplications (half is 35 at LedFx's
   30 kHz and hop of 500). The sums run in double; the outputs keep about
   1e-16 of the total of src as absolute error, and none goes below 0. */
void aubio_pitchpyinfft_triangle(const smpl_t *src, smpl_t *dst, uint_t n,
                                 uint_t half, double *prefix, double *boxes) {
  uint_t i, m, j;
  const uint_t n_boxes = n + half;
  prefix[0] = 0.;
  for (i = 0; i < n; i++) {
    prefix[i + 1] = prefix[i] + (double)src[i];
  }
  // boxes[m + 1] - boxes[m]: the sum of src[i] for m - half <= i <= m
  boxes[0] = 0.;
  for (m = 0; m < n_boxes; m++) {
    uint_t hi = m + 1 < n ? m + 1 : n;
    uint_t lo = m > half ? m - half : 0;
    boxes[m + 1] = boxes[m] + (prefix[hi] - prefix[lo]);
  }
  for (j = 0; j < n; j++) {
    double sum = (boxes[j + half + 1] - boxes[j]) / (double)(half + 1);
    dst[j] = sum > 0. ? (smpl_t)sum : (smpl_t)0.;
  }
}

// one step of the forward filter: alpha <- normalize((alpha T) * obs)
static void aubio_pitchpyinfft_forward(aubio_pitchpyinfft_t *o) {
  const uint_t n = PYIN_N_BINS, half = o->half;
  const smpl_t stay = (smpl_t)(1. - PYIN_SWITCH_PROB);
  const smpl_t flip = (smpl_t)PYIN_SWITCH_PROB;
  uint_t b, i, j;
  smpl_t total = 0.;
  for (b = 0; b < 2; b++) {
    smpl_t *src = o->alpha + b * n;
    smpl_t *dst = b == 0 ? o->sum_v : o->sum_u;
    for (i = 0; i < n; i++) {
      o->scaled[i] = src[i] * o->inv_norm[i];
    }
    aubio_pitchpyinfft_triangle(o->scaled, dst, n, half, o->prefix, o->boxes);
  }
  for (j = 0; j < n; j++) {
    o->alpha[j] = (stay * o->sum_v[j] + flip * o->sum_u[j]) * o->obs[j];
    o->alpha[n + j] = (flip * o->sum_v[j] + stay * o->sum_u[j]) * o->obs[n + j];
  }
  for (j = 0; j < 2 * n; j++)
    total += o->alpha[j];
  if ((double)total > 0. && isfinite(total)) {
    for (j = 0; j < 2 * n; j++)
      o->alpha[j] /= total;
  } else {
    // nothing reachable is observable: restart from the observation
    total = 0.;
    for (j = 0; j < 2 * n; j++)
      total += o->obs[j];
    for (j = 0; j < 2 * n; j++)
      o->alpha[j] = o->obs[j] / total;
  }
}

// one step of the Viterbi recursion, without the back pointers, which
// aubio_pitchpyinfft_predecessor finds again for the few states it needs
static void aubio_pitchpyinfft_viterbi(aubio_pitchpyinfft_t *o,
                                       const smpl_t *prev, smpl_t *next) {
  const uint_t n = PYIN_N_BINS, half = o->half;
  uint_t b, i, j;
  for (b = 0; b < 2; b++) {
    const smpl_t *src = prev + b * n;
    smpl_t *dst = b == 0 ? o->max_v : o->max_u;
    for (i = 0; i < n; i++) {
      o->scaled[i] = src[i] + o->log_inv_norm[i];
    }
    aubio_pitchpyinfft_band_max(o->scaled, o->log_tri, dst, n, half);
  }
  for (j = 0; j < n; j++) {
    smpl_t v = o->max_v[j] + o->log_stay, u = o->max_u[j] + o->log_switch;
    next[j] = (u > v ? u : v) + o->log_obs[j];
    v = o->max_v[j] + o->log_switch;
    u = o->max_u[j] + o->log_stay;
    next[n + j] = (u > v ? u : v) + o->log_obs[n + j];
  }
}

// the best predecessor of state, given the scores of the frame before
static uint_t aubio_pitchpyinfft_predecessor(const aubio_pitchpyinfft_t *o,
                                             const smpl_t *prev, uint_t state) {
  const uint_t n = PYIN_N_BINS, half = o->half;
  uint_t b = state / n, j = state % n, c, i, best_i[2] = {0, 0};
  uint_t lo = j < half ? 0 : j - half;
  uint_t hi = j + half > n - 1 ? n - 1 : j + half;
  smpl_t best[2];
  for (c = 0; c < 2; c++) {
    best[c] = (smpl_t)-INFINITY;
    for (i = lo; i <= hi; i++) {
      smpl_t x =
          prev[c * n + i] + o->log_inv_norm[i] + o->log_tri[j + half - i];
      if (x > best[c]) {
        best[c] = x;
        best_i[c] = c * n + i;
      }
    }
    best[c] += c == b ? o->log_stay : o->log_switch;
  }
  return best[1] > best[0] ? best_i[1] : best_i[0];
}
