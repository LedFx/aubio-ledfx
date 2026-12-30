/*
  Copyright (C) 2003-2009 Paul Brossier <piem@aubio.org>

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
#include "spectral/fft.h"
#include "spectral/specdesc.h"
#include "spectral/spectral_priv.h"
#include "mathutils.h"
#include "utils/hist.h"
#include "fmat.h"
#include "spectral/filterbank.h"
#include "spectral/filterbank_mel.h"

extern void aubio_specdesc_centroid(aubio_specdesc_t *o, const cvec_t *spec,
                                    fvec_t *desc);
extern void aubio_specdesc_spread(aubio_specdesc_t *o, const cvec_t *spec,
                                  fvec_t *desc);
extern void aubio_specdesc_skewness(aubio_specdesc_t *o, const cvec_t *spec,
                                    fvec_t *desc);
extern void aubio_specdesc_kurtosis(aubio_specdesc_t *o, const cvec_t *spec,
                                    fvec_t *desc);
extern void aubio_specdesc_slope(aubio_specdesc_t *o, const cvec_t *spec,
                                 fvec_t *desc);
extern void aubio_specdesc_decrease(aubio_specdesc_t *o, const cvec_t *spec,
                                    fvec_t *desc);
extern void aubio_specdesc_rolloff(aubio_specdesc_t *o, const cvec_t *spec,
                                   fvec_t *desc);
extern void aubio_specdesc_flatness(aubio_specdesc_t *o, const cvec_t *spec,
                                    fvec_t *desc);

/** onsetdetection types */
typedef enum {
  aubio_onset_energy,        /**< energy based */
  aubio_onset_specdiff,      /**< spectral diff */
  aubio_onset_hfc,           /**< high frequency content */
  aubio_onset_complex,       /**< complex domain */
  aubio_onset_phase,         /**< phase fast */
  aubio_onset_wphase,        /**< weighted phase */
  aubio_onset_kl,            /**< Kullback Liebler */
  aubio_onset_mkl,           /**< modified Kullback Liebler */
  aubio_onset_specflux,      /**< spectral flux */
  aubio_onset_superflux,     /**< log-mel flux with a maximum filter */
  aubio_specmethod_centroid, /**< spectral centroid */
  aubio_specmethod_spread,   /**< spectral spread */
  aubio_specmethod_skewness, /**< spectral skewness */
  aubio_specmethod_kurtosis, /**< spectral kurtosis */
  aubio_specmethod_slope,    /**< spectral slope */
  aubio_specmethod_decrease, /**< spectral decrease */
  aubio_specmethod_rolloff,  /**< spectral rolloff */
  aubio_specmethod_flatness, /**< spectral flatness */
  aubio_onset_default = aubio_onset_hfc, /**< default mode, set to hfc */
} aubio_specdesc_type;

/** structure to store object state */
struct _aubio_specdesc_t {
  aubio_specdesc_type onset_type; /**< onset detection type */
  /** Pointer to aubio_specdesc_<type> function */
  void (*funcpointer)(aubio_specdesc_t *o, const cvec_t *fftgrain,
                      fvec_t *onset);
  /** bins of the spectrum that is remembered, 0 for methods without memory */
  uint_t bins;
  /** minimum norm for phase, wphase and specdiff, relative to peak */
  smpl_t threshold;
  fvec_t *oldmag;          /**< previous norm vector */
  fvec_t *dev1;            /**< current onset detection measure vector */
  fvec_t *theta1;          /**< previous phase vector, one frame behind */
  fvec_t *theta2;          /**< previous phase vector, two frames behind */
  aubio_hist_t *histog;    /**< histogram (phase, specdiff) */
  smpl_t peak;             /**< running peak of the frame maxima */
  uint_t samplerate;       /**< sampling rate, for the mel bands of superflux */
  aubio_filterbank_t *mel; /**< mel filterbank (superflux) */
  cvec_t *power;           /**< power spectrum (superflux) */
  fvec_t *melspec;         /**< mel bands of this frame, in dB (superflux) */
  fvec_t *past;            /**< max-filtered mel bands of the last frames */
  uint_t past_pos;         /**< slot of past holding the oldest frame */
  uint_t n_past;           /**< number of frames stored in past so far */
};

/* phase, wphase and specdiff leave out the bins quieter than a threshold.
 * It was an absolute magnitude of 0.1, so the result changed with the
 * input level: 20 dB quieter, F dropped by 0.09 (phase) to 0.15 (wphase)
 * on synthetic music. It is now o->threshold times a running peak of the
 * frame maxima, which falls by half in about 700 frames (11.5 s at 60
 * frames per second) and follows any rise at once. At usual levels, frame
 * maxima of 50 to 100 with a window of 4096, 1e-3 of it is about the old
 * 0.1. A running peak, rather than each frame's own maximum, keeps the
 * noise of near-silent frames out as the absolute threshold did. */
#define AUBIO_SPECDESC_PEAK_DECAY 0.999

static smpl_t aubio_specdesc_norm_threshold(aubio_specdesc_t *o,
                                            const cvec_t *fftgrain) {
  uint_t j;
  smpl_t frame_max = 0.;
  for (j = 0; j < fftgrain->length; j++) {
    /* infinity would stay the peak for good */
    if (fftgrain->norm[j] > frame_max && isfinite(fftgrain->norm[j]))
      frame_max = fftgrain->norm[j];
  }
  o->peak = MAX(frame_max, o->peak * (smpl_t)AUBIO_SPECDESC_PEAK_DECAY);
  return o->threshold * o->peak;
}

/* Energy based onset detection function */
static void aubio_specdesc_energy(aubio_specdesc_t *o UNUSED,
                                  const cvec_t *fftgrain, fvec_t *onset) {
  uint_t j;
  onset->data[0] = 0.;
  for (j = 0; j < fftgrain->length; j++) {
    onset->data[0] += SQR(fftgrain->norm[j]);
  }
}

/* High Frequency Content onset detection function */
static void aubio_specdesc_hfc(aubio_specdesc_t *o UNUSED,
                               const cvec_t *fftgrain, fvec_t *onset) {
  uint_t j;
  onset->data[0] = 0.;
  for (j = 0; j < fftgrain->length; j++) {
    onset->data[0] += (smpl_t)(j + 1) * fftgrain->norm[j];
  }
}

/* Complex Domain Method onset detection function */
static void aubio_specdesc_complex(aubio_specdesc_t *o, const cvec_t *fftgrain,
                                   fvec_t *onset) {
  uint_t j;
  uint_t nbins = fftgrain->length;
  AUBIO_ASSERT_LENGTH(fftgrain, o->theta1->length);
  onset->data[0] = 0.;
  for (j = 0; j < nbins; j++) {
    // compute the predicted phase
    o->dev1->data[j] = 2 * o->theta1->data[j] - o->theta2->data[j];
    // compute the euclidean distance in the complex domain
    // sqrt ( r_1^2 + r_2^2 - 2 * r_1 * r_2 * \cos ( \phi_1 - \phi_2 ) )
    onset->data[0] +=
        SQRT(ABS(SQR(o->oldmag->data[j]) + SQR(fftgrain->norm[j]) -
                 2 * o->oldmag->data[j] * fftgrain->norm[j] *
                     COS(o->dev1->data[j] - fftgrain->phas[j])));
    /* swap old phase data (need to remember 2 frames behind)*/
    o->theta2->data[j] = o->theta1->data[j];
    o->theta1->data[j] = fftgrain->phas[j];
    /* swap old magnitude data (1 frame is enough) */
    o->oldmag->data[j] = fftgrain->norm[j];
  }
}

/* Writes the phase deviation of each bin to dev1: how far its phase is from
 * the one that the last two frames predict, in [0, pi], and 0 for the bins
 * under the threshold or of an infinite magnitude. Then remembers the phases
 * of this frame. */
static void aubio_specdesc_phase_deviation(aubio_specdesc_t *o,
                                           const cvec_t *fftgrain) {
  uint_t j;
  uint_t nbins = fftgrain->length;
  smpl_t threshold = aubio_specdesc_norm_threshold(o, fftgrain);
  AUBIO_ASSERT_LENGTH(fftgrain, o->theta1->length);
  for (j = 0; j < nbins; j++) {
    o->dev1->data[j] = aubio_unwrap2pi(
        fftgrain->phas[j] - 2 * o->theta1->data[j] + o->theta2->data[j]);
    if (threshold < fftgrain->norm[j] && isfinite(fftgrain->norm[j]))
      o->dev1->data[j] = ABS(o->dev1->data[j]);
    else
      o->dev1->data[j] = 0.0;
    /* keep a track of the past frames */
    o->theta2->data[j] = o->theta1->data[j];
    o->theta1->data[j] = fftgrain->phas[j];
  }
}

/* Phase Based Method onset detection function */
static void aubio_specdesc_phase(aubio_specdesc_t *o, const cvec_t *fftgrain,
                                 fvec_t *onset) {
  aubio_specdesc_phase_deviation(o, fftgrain);
  /* apply o->histogram */
  aubio_hist_dyn_notnull(o->histog, o->dev1);
  /* weight it */
  aubio_hist_weight(o->histog);
  /* its mean is the result */
  onset->data[0] = aubio_hist_mean(o->histog);
}

/* Weighted phase deviation: the mean over the bins of the deviation times the
 * norm (Dixon, Onset detection revisited, DAFx-06). It went through the
 * histogram of phase too, which scales the deviations to their own range: with
 * all of them four times as large, the result was the same. */
static void aubio_specdesc_wphase(aubio_specdesc_t *o, const cvec_t *fftgrain,
                                  fvec_t *onset) {
  uint_t j;
  smpl_t sum = 0.;
  aubio_specdesc_phase_deviation(o, fftgrain);
  for (j = 0; j < fftgrain->length; j++) {
    sum += o->dev1->data[j] * fftgrain->norm[j];
  }
  onset->data[0] = sum / (smpl_t)fftgrain->length;
  if (isnan(onset->data[0]))
    onset->data[0] = 0;
}

/* Spectral difference method onset detection function */
static void aubio_specdesc_specdiff(aubio_specdesc_t *o, const cvec_t *fftgrain,
                                    fvec_t *onset) {
  uint_t j;
  uint_t nbins = fftgrain->length;
  smpl_t threshold = aubio_specdesc_norm_threshold(o, fftgrain);
  AUBIO_ASSERT_LENGTH(fftgrain, o->oldmag->length);
  onset->data[0] = 0.0;
  for (j = 0; j < nbins; j++) {
    o->dev1->data[j] =
        SQRT(ABS(SQR(fftgrain->norm[j]) - SQR(o->oldmag->data[j])));
    /* infinite if one of the two magnitudes is */
    if (threshold < fftgrain->norm[j] && isfinite(o->dev1->data[j]))
      o->dev1->data[j] = ABS(o->dev1->data[j]);
    else
      o->dev1->data[j] = 0.0;
    o->oldmag->data[j] = fftgrain->norm[j];
  }

  /* apply o->histogram (act somewhat as a low pass on the
   * overall function)*/
  aubio_hist_dyn_notnull(o->histog, o->dev1);
  /* weight it */
  aubio_hist_weight(o->histog);
  /* its mean is the result */
  onset->data[0] = aubio_hist_mean(o->histog);
}

/* Kullback Liebler onset detection function
 * note we use ln(1+Xn/(Xn-1+0.1)) to avoid
 * negative (1.+) and infinite values (+0.1) */
static void aubio_specdesc_kl(aubio_specdesc_t *o, const cvec_t *fftgrain,
                              fvec_t *onset) {
  uint_t j;
  AUBIO_ASSERT_LENGTH(fftgrain, o->oldmag->length);
  onset->data[0] = 0.;
  for (j = 0; j < fftgrain->length; j++) {
    onset->data[0] +=
        fftgrain->norm[j] *
        LOG(1 + fftgrain->norm[j] / (o->oldmag->data[j] + (smpl_t)0.1));
    o->oldmag->data[j] = fftgrain->norm[j];
  }
  if (isnan(onset->data[0]))
    onset->data[0] = 0.;
}

/* Modified Kullback Liebler onset detection function
 * note we use ln(1+Xn/(Xn-1+0.1)) to avoid
 * negative (1.+) and infinite values (+0.1) */
static void aubio_specdesc_mkl(aubio_specdesc_t *o, const cvec_t *fftgrain,
                               fvec_t *onset) {
  uint_t j;
  AUBIO_ASSERT_LENGTH(fftgrain, o->oldmag->length);
  onset->data[0] = 0.;
  for (j = 0; j < fftgrain->length; j++) {
    onset->data[0] +=
        LOG(1 + fftgrain->norm[j] / (o->oldmag->data[j] + (smpl_t)0.1));
    o->oldmag->data[j] = fftgrain->norm[j];
  }
  if (isnan(onset->data[0]))
    onset->data[0] = 0.;
}

/* Spectral flux */
static void aubio_specdesc_specflux(aubio_specdesc_t *o, const cvec_t *fftgrain,
                                    fvec_t *onset) {
  uint_t j;
  AUBIO_ASSERT_LENGTH(fftgrain, o->oldmag->length);
  onset->data[0] = 0.;
  for (j = 0; j < fftgrain->length; j++) {
    if (fftgrain->norm[j] > o->oldmag->data[j])
      onset->data[0] += fftgrain->norm[j] - o->oldmag->data[j];
    o->oldmag->data[j] = fftgrain->norm[j];
  }
}

/* SuperFlux: log-mel spectral flux with a maximum filter across bands

   Ported from librosa.onset.onset_strength_multi (flux mode, lag=2,
   max_size=3), made causal:

     S[t] = 10 log10(max(mel(|X[t]|^2), 1e-10))
     R[t] = S[t] maximum-filtered over 3 neighbouring bands
     D[t] = mean over bands of max(0, S[t] - R[t - lag])

   The maximum filter takes the frame from lag frames back at its highest
   in a band and its neighbours, so a partial that only moves by a band, as
   in vibrato, is not taken for an onset. The dB scale makes the result
   independent of the input level, and lag 2 compares frames that overlap
   less (see Böck and Widmer, Maximum filter vibrato suppression for onset
   detection, DAFx-13, 2013).

   librosa is distributed under the ISC licence:

     Copyright (c) 2013--2023, librosa development team.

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
#define AUBIO_SUPERFLUX_N_MELS 80
#define AUBIO_SUPERFLUX_LAG 2
#define AUBIO_SUPERFLUX_FMIN 30.
#define AUBIO_SUPERFLUX_FLOOR 1e-10

static void aubio_specdesc_superflux(aubio_specdesc_t *o,
                                     const cvec_t *fftgrain, fvec_t *onset) {
  uint_t j, n_bands = o->melspec->length;
  smpl_t *S = o->melspec->data;
  smpl_t *R = o->past->data + o->past_pos * n_bands;
  smpl_t flux = 0.;
  AUBIO_ASSERT_LENGTH(fftgrain, o->power->length);
  for (j = 0; j < fftgrain->length; j++) {
    o->power->norm[j] = SQR(fftgrain->norm[j]);
  }
  aubio_filterbank_do(o->mel, o->power, o->melspec);
  for (j = 0; j < n_bands; j++) {
    S[j] = (smpl_t)10. * LOG10(MAX(S[j], (smpl_t)AUBIO_SUPERFLUX_FLOOR));
  }
  /* R holds the maximum-filtered bands of the frame lag frames back */
  if (o->n_past == AUBIO_SUPERFLUX_LAG) {
    for (j = 0; j < n_bands; j++) {
      if (S[j] > R[j])
        flux += S[j] - R[j];
    }
    flux /= (smpl_t)n_bands;
  } else {
    o->n_past++;
  }
  /* replace it with this frame's, the edges reflected as in
   * scipy.ndimage.maximum_filter1d */
  for (j = 0; j < n_bands; j++) {
    smpl_t m = S[j];
    if (j > 0 && S[j - 1] > m)
      m = S[j - 1];
    if (j + 1 < n_bands && S[j + 1] > m)
      m = S[j + 1];
    R[j] = m;
  }
  o->past_pos = (o->past_pos + 1) % AUBIO_SUPERFLUX_LAG;
  onset->data[0] = flux;
}

uint_t aubio_specdesc_set_samplerate(aubio_specdesc_t *o, uint_t samplerate) {
  if ((sint_t)samplerate < 1) {
    AUBIO_ERR("specdesc: samplerate (%d) can not be < 1\n", samplerate);
    return AUBIO_FAIL;
  }
  if (o->mel && aubio_filterbank_set_mel_coeffs(o->mel, (smpl_t)samplerate,
                                                (smpl_t)AUBIO_SUPERFLUX_FMIN,
                                                (smpl_t)samplerate / 2)) {
    return AUBIO_FAIL;
  }
  o->samplerate = samplerate;
  return AUBIO_OK;
}

uint_t aubio_specdesc_get_samplerate(const aubio_specdesc_t *o) {
  return o->samplerate;
}

/* Generic function pointing to the choosen one */
void aubio_specdesc_do(aubio_specdesc_t *o, const cvec_t *fftgrain,
                       fvec_t *onset) {
  if (o->bins && fftgrain->length > o->bins) {
    AUBIO_ERR("specdesc: expected a spectrum of at most %d bins, got %d\n",
              o->bins, fftgrain->length);
    onset->data[0] = 0;
    return;
  }
  o->funcpointer(o, fftgrain, onset);
}

/* the names new_aubio_specdesc takes, and the function behind each. A second
 * name of a method comes right after the first */
static const struct {
  const char_t *name;
  aubio_specdesc_type type;
  void (*funcpointer)(aubio_specdesc_t *o, const cvec_t *fftgrain,
                      fvec_t *onset);
} aubio_specdesc_methods[] = {
    {"energy", aubio_onset_energy, aubio_specdesc_energy},
    {"specdiff", aubio_onset_specdiff, aubio_specdesc_specdiff},
    {"hfc", aubio_onset_hfc, aubio_specdesc_hfc},
    {"complex", aubio_onset_complex, aubio_specdesc_complex},
    {"complexdomain", aubio_onset_complex, aubio_specdesc_complex},
    {"phase", aubio_onset_phase, aubio_specdesc_phase},
    {"wphase", aubio_onset_wphase, aubio_specdesc_wphase},
    {"mkl", aubio_onset_mkl, aubio_specdesc_mkl},
    {"kl", aubio_onset_kl, aubio_specdesc_kl},
    {"specflux", aubio_onset_specflux, aubio_specdesc_specflux},
    {"superflux", aubio_onset_superflux, aubio_specdesc_superflux},
    {"centroid", aubio_specmethod_centroid, aubio_specdesc_centroid},
    {"spread", aubio_specmethod_spread, aubio_specdesc_spread},
    {"skewness", aubio_specmethod_skewness, aubio_specdesc_skewness},
    {"kurtosis", aubio_specmethod_kurtosis, aubio_specdesc_kurtosis},
    {"slope", aubio_specmethod_slope, aubio_specdesc_slope},
    {"decrease", aubio_specmethod_decrease, aubio_specdesc_decrease},
    {"rolloff", aubio_specmethod_rolloff, aubio_specdesc_rolloff},
    {"flatness", aubio_specmethod_flatness, aubio_specdesc_flatness},
    {"default", aubio_onset_default, aubio_specdesc_hfc},
    {"old_default", aubio_onset_default, aubio_specdesc_hfc},
};
#define N_METHODS                                                              \
  (sizeof(aubio_specdesc_methods) / sizeof(aubio_specdesc_methods[0]))

/* log which names there are, each method by its first one */
static void aubio_specdesc_unknown(const char_t *onset_mode) {
  char_t onset[128] = "", shape[128] = "";
  uint_t i;
  for (i = 0; i < N_METHODS; i++) {
    const aubio_specdesc_type type = aubio_specdesc_methods[i].type;
    char_t *names = type < aubio_specmethod_centroid ? onset : shape;
    const size_t used = strlen(names);
    if (i > 0 && type == aubio_specdesc_methods[i - 1].type)
      continue;
    snprintf(names + used, sizeof(onset) - used, "%s%s", used ? ", " : "",
             aubio_specdesc_methods[i].name);
  }
  AUBIO_ERR("specdesc: unknown spectral descriptor type '%.100s'. Onset novelty"
            " functions: %s. Spectral shape functions: %s.\n",
            onset_mode, onset, shape);
}

/* Allocate memory for an onset detection
 * depending on the choosen type, allocate memory as needed
 */
aubio_specdesc_t *new_aubio_specdesc(const char_t *onset_mode, uint_t size) {
  aubio_specdesc_t *o;
  uint_t rsize = size / 2 + 1;
  uint_t i;

  if (onset_mode == NULL) {
    AUBIO_ERR("specdesc: can not use NULL for the descriptor type\n");
    return NULL;
  }

  o = AUBIO_NEW(aubio_specdesc_t);
  if (!o) {
    return NULL;
  }

  for (i = 0; i < N_METHODS; i++) {
    if (strcmp(onset_mode, aubio_specdesc_methods[i].name) == 0)
      break;
  }
  if (i == N_METHODS) {
    aubio_specdesc_unknown(onset_mode);
    AUBIO_FREE(o);
    return NULL;
  }
  o->onset_type = aubio_specdesc_methods[i].type;
  o->funcpointer = aubio_specdesc_methods[i].funcpointer;
  o->samplerate = 44100;

  switch (o->onset_type) {
  /* for both energy and hfc, only fftgrain->norm is required */
  case aubio_onset_energy:
    break;
  case aubio_onset_hfc:
    break;
    /* the other approaches will need some more memory spaces */
  case aubio_onset_complex:
    o->oldmag = new_fvec(rsize);
    if (!o->oldmag)
      goto beach;
    o->dev1 = new_fvec(rsize);
    if (!o->dev1)
      goto beach;
    o->theta1 = new_fvec(rsize);
    if (!o->theta1)
      goto beach;
    o->theta2 = new_fvec(rsize);
    if (!o->theta2)
      goto beach;
    o->bins = rsize;
    break;
  case aubio_onset_phase:
  case aubio_onset_wphase:
    o->dev1 = new_fvec(rsize);
    if (!o->dev1)
      goto beach;
    o->theta1 = new_fvec(rsize);
    if (!o->theta1)
      goto beach;
    o->theta2 = new_fvec(rsize);
    if (!o->theta2)
      goto beach;
    if (o->onset_type == aubio_onset_phase) {
      o->histog = new_aubio_hist(0, SMPL_PI, 10);
      if (!o->histog)
        goto beach;
    }
    o->threshold = (smpl_t)1e-3; /* of the running peak */
    o->bins = rsize;
    break;
  case aubio_onset_specdiff:
    o->oldmag = new_fvec(rsize);
    if (!o->oldmag)
      goto beach;
    o->dev1 = new_fvec(rsize);
    if (!o->dev1)
      goto beach;
    o->histog = new_aubio_hist(0, SMPL_PI, 10);
    if (!o->histog)
      goto beach;
    o->threshold = (smpl_t)1e-3; /* of the running peak */
    o->bins = rsize;
    break;
  case aubio_onset_kl:
  case aubio_onset_mkl:
  case aubio_onset_specflux:
    o->oldmag = new_fvec(rsize);
    if (!o->oldmag)
      goto beach;
    o->bins = rsize;
    break;
  case aubio_onset_superflux:
    o->mel = new_aubio_filterbank(AUBIO_SUPERFLUX_N_MELS, size);
    if (!o->mel)
      goto beach;
    if (aubio_filterbank_set_mel_coeffs(o->mel, (smpl_t)o->samplerate,
                                        (smpl_t)AUBIO_SUPERFLUX_FMIN,
                                        (smpl_t)o->samplerate / 2))
      goto beach;
    o->power = new_cvec(size);
    if (!o->power)
      goto beach;
    o->melspec = new_fvec(AUBIO_SUPERFLUX_N_MELS);
    if (!o->melspec)
      goto beach;
    o->past = new_fvec(AUBIO_SUPERFLUX_N_MELS * AUBIO_SUPERFLUX_LAG);
    if (!o->past)
      goto beach;
    o->bins = rsize;
    break;
  default:
    break;
  }

  return o;

beach:
  /* cleanup on allocation failure */
  del_aubio_specdesc(o);
  return NULL;
}

uint_t aubio_specdesc_reads_phase(const aubio_specdesc_t *o) {
  switch (o->onset_type) {
  case aubio_onset_complex:
  case aubio_onset_phase:
  case aubio_onset_wphase:
    return 1;
  default:
    return 0;
  }
}

void aubio_specdesc_reset(aubio_specdesc_t *o) {
  /* what the method does not use is NULL. The rest is written anew at each
   * frame */
  if (o->oldmag)
    fvec_zeros(o->oldmag);
  if (o->theta1)
    fvec_zeros(o->theta1);
  if (o->theta2)
    fvec_zeros(o->theta2);
  o->peak = 0;
  /* so past is written before it is read again */
  o->n_past = 0;
}

void del_aubio_specdesc(aubio_specdesc_t *o) {
  if (!o)
    return;
  /* what the method does not use is NULL, which these accept */
  del_fvec(o->oldmag);
  del_fvec(o->dev1);
  del_fvec(o->theta1);
  del_fvec(o->theta2);
  del_aubio_hist(o->histog);
  del_aubio_filterbank(o->mel);
  del_cvec(o->power);
  del_fvec(o->melspec);
  del_fvec(o->past);
  AUBIO_FREE(o);
}
