/*
  Copyright (C) 2006-2013 Paul Brossier <piem@aubio.org>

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
#include "spectral/specdesc.h"
#include "spectral/phasevoc.h"
#include "spectral/awhitening.h"
#include "spectral/spectral_priv.h"
#include "onset/peakpicker.h"
#include "onset/peakpicker_priv.h"
#include "mathutils.h"
#include "onset/onset.h"
#include "onset/onset_priv.h"

/** structure to store object state */
struct _aubio_onset_t {
  aubio_pvoc_t *pv;       /**< phase vocoder */
  aubio_specdesc_t *od;   /**< spectral descriptor */
  aubio_peakpicker_t *pp; /**< peak picker */
  cvec_t *fftgrain;       /**< phase vocoder output */
  fvec_t *desc;           /**< spectral description */
  smpl_t silence;         /**< silence threhsold */
  uint_t minioi;          /**< minimum inter onset interval */
  /** constant delay, in samples, removed from detected onset times */
  uint_t delay;
  uint_t samplerate; /**< sampling rate of the input signal */
  uint_t hop_size;   /**< number of samples between two runs */
  uint_t buf_size;   /**< window size of the phase vocoder */

  /* 64 bit: a 32-bit count wraps after 2^32 samples (39.8 hours at
   * 30000 Hz), and every onset after that looked like a double of the last
   * one until the count caught up again */
  /** total number of samples processed since the beginning */
  uint64_t total_frames;
  uint64_t last_onset; /**< last detected onset location, in samples */

  uint_t apply_compression;
  smpl_t lambda_compression;
  uint_t apply_awhitening; /**< apply adaptive spectral whitening */
  aubio_spectral_whitening_t *spectral_whitening;
  uint_t reads_phase; /**< the descriptor reads fftgrain->phas */
  uint_t low_latency; /**< peak picker in low-latency mode */
  uint_t silent_hops; /**< hops in a row below the silence threshold */
  char_t method[32];  /**< onset method, for the defaults */
};

/* In low-latency mode, the peak-picking threshold is a fraction of the
 * running maximum of the descriptor, by method and window: the row of the
 * window nearest to buf_size, in octaves, is used (the shorter on a tie).
 * The thresholds hold for the settings in aubio_onset_defaults: with another
 * compression or whitening, another one is best.
 *
 * All but those of wphase, hfc at 4096 and kl are LedFx's
 * LOW_LATENCY_THRESHOLDS (LedFx#2180): at each window,
 * the best F (reports within -10/+100 ms) on five MDB Drums full mixes among
 * the thresholds that report at most 5 onsets a minute on sustained pads,
 * at 30000 Hz and hop 500. Where LedFx has no value (superflux at 1024 and
 * 2048, mkl at 4096), the earlier single threshold stays: the best of 0.02
 * to 0.3 on 12 synthetic files at window 4096, checked on MDB Drums.
 * wphase has the best mean F (reports within -20/+80 ms) of 0.03 to 0.8 on
 * 365 annotated clips of drums, guitar, piano, voice and full mixes, at the
 * same settings: 0.76, 0.77 and 0.75 for the three windows. With masking, hfc
 * goes lower at 4096, to 0.07: as many false reports a minute as at 2048.
 * kl is fitted on 267 such clips, at 30000 Hz with a hop of 500 and at 44100 Hz
 * with 512. It has the best mean of three F: of the onset times within 50 ms and
 * within 25 ms, and of the moments of the reports within -20/+80 ms. Thresholds
 * that report more between the onsets, on held chords or in the noise after a
 * song than kl and hfc did before were left out. */
#define AUBIO_ONSET_LOW_LATENCY_WINDOWS 3
static const uint_t
    aubio_onset_low_latency_windows[AUBIO_ONSET_LOW_LATENCY_WINDOWS] = {
        1024, 2048, 4096};

typedef struct {
  const char_t *method;
  double threshold[AUBIO_ONSET_LOW_LATENCY_WINDOWS];
} aubio_onset_low_latency_threshold_t;

/* in low-latency mode, the onset is reported on the frame where the
 * descriptor peaks, about a quarter of a window after the attack */
#define AUBIO_ONSET_LOW_LATENCY_DELAY(o) ((o)->buf_size / 4)
/* superflux with the default picker: 1.5 was best on the synthetic files,
 * by 0.006 (window 2048) and 0.024 (4096) of F, but lost 0.05 on the MDB
 * Drums full mixes; 1.0 is second on both windows */
#define AUBIO_ONSET_SUPERFLUX_THRESHOLD 1.0
/* the largest compression factor the magnitudes are given, 2^64: the phase
 * vocoder limits samples to 1e10, so their product stays finite for windows
 * up to 2^30. A larger factor overflows, and the descriptor with it. */
#define AUBIO_ONSET_COMPRESSION_MAX ((smpl_t)18446744073709551616.)

/* clang-format off */
static const aubio_onset_low_latency_threshold_t
aubio_onset_low_latency_thresholds[] = {
  /* window:            1024  2048  4096 */
  { "default",       { 0.15, 0.10, 0.07 } }, /* hfc, also any other */
  { "energy",        { 0.60, 0.60, 0.60 } },
  { "complex",       { 0.12, 0.08, 0.05 } },
  { "complexdomain", { 0.12, 0.08, 0.05 } },
  { "phase",         { 0.25, 0.25, 0.10 } },
  { "wphase",        { 0.10, 0.10, 0.08 } },
  { "specdiff",      { 0.40, 0.25, 0.30 } },
  { "kl",            { 0.23, 0.15, 0.13 } },
  { "mkl",           { 0.12, 0.08, 0.04 } },
  { "specflux",      { 0.30, 0.20, 0.15 } },
  { "superflux",     { 0.04, 0.04, 0.20 } },
};
/* clang-format on */

/* the row of the window nearest to buf_size, in octaves */
static uint_t aubio_onset_low_latency_window_index(uint_t buf_size) {
  uint_t k, best = 0;
  double best_d = HUGE_VAL;
  for (k = 0; k < AUBIO_ONSET_LOW_LATENCY_WINDOWS; k++) {
    double d = fabs(
        log((double)buf_size / (double)aubio_onset_low_latency_windows[k]));
    if (d < best_d) {
      best_d = d;
      best = k;
    }
  }
  return best;
}

static void aubio_onset_set_default_picker_parameters(aubio_onset_t *o);

/* threshold and delay of the low-latency picker for the method */
static void aubio_onset_set_low_latency_picker_parameters(aubio_onset_t *o) {
  const aubio_onset_low_latency_threshold_t *t =
      &aubio_onset_low_latency_thresholds[0];
  uint_t i;
  for (i = 0; i < sizeof(aubio_onset_low_latency_thresholds) /
                      sizeof(aubio_onset_low_latency_thresholds[0]);
       i++) {
    if (strcmp(o->method, aubio_onset_low_latency_thresholds[i].method) == 0) {
      t = &aubio_onset_low_latency_thresholds[i];
    }
  }
  aubio_onset_set_threshold(
      o,
      (smpl_t)t->threshold[aubio_onset_low_latency_window_index(o->buf_size)]);
  aubio_onset_set_delay(o, AUBIO_ONSET_LOW_LATENCY_DELAY(o));
}

/* The silence gate. The peak picker confirms a peak some hops after the
 * attack: two hops after the frame of the peak with the default picker, on
 * that frame with the low-latency one, and the window of that frame holds
 * buf_size samples before it. The gate tested only the hop of the
 * confirmation, which after a hit followed by digital silence is silent:
 * hfc found 1 to 4 of 64 clicks at 128 bpm over exact zeros, at 30000Hz with
 * a window of 4096 and a hop of 500. An onset is now dropped only when every
 * sample the detection saw, from the start of the window of the peak to the
 * end of this hop, was silent, as the silence gate of aubio_tempo_t
 * counts its silent hops. */
static uint_t aubio_onset_peak_is_silent(const aubio_onset_t *o) {
  uint64_t lag = o->low_latency ? 0 : 2;
  return (uint64_t)o->silent_hops * o->hop_size >=
         (uint64_t)o->buf_size + lag * o->hop_size;
}

/* execute onset detection function on iput buffer */
void aubio_onset_do(aubio_onset_t *o, const fvec_t *input, fvec_t *onset) {
  smpl_t isonset = 0;
  smpl_t level;
  uint_t silent;
  if (input->length < o->hop_size) {
    AUBIO_ERR("onset: expected a block of at least %d samples, got %d\n",
              o->hop_size, input->length);
    onset->data[0] = 0;
    return;
  }
  level = aubio_level_lin(input);
  if (o->reads_phase) {
    aubio_pvoc_do(o->pv, input, o->fftgrain);
  } else {
    aubio_pvoc_do_norm(o->pv, input, o->fftgrain);
  }
  /* a block with a value that no sound has is silence: it has no level */
  if (!aubio_pvoc_is_valid(input->data, input->length))
    level = 0.;
  /* as aubio_silence_detection, which would measure the level again */
  silent = 10 * LOG10(level) < o->silence;
  if (silent) {
    if (o->silent_hops < UINT_MAX)
      o->silent_hops++;
  } else {
    o->silent_hops = 0;
  }
  if (o->apply_awhitening) {
    aubio_spectral_whitening_do(o->spectral_whitening, o->fftgrain);
  }
  if (o->apply_compression) {
    cvec_logmag(o->fftgrain,
                MIN(o->lambda_compression, AUBIO_ONSET_COMPRESSION_MAX));
  }
  aubio_specdesc_do(o->od, o->fftgrain, o->desc);
  aubio_peakpicker_do_level(o->pp, o->desc, level, onset);
  isonset = onset->data[0];
  if (isonset > 0) {
    if (aubio_onset_peak_is_silent(o)) {
      isonset = 0;
    } else {
      // we have an onset
      uint64_t new_onset =
          o->total_frames + (uint64_t)ROUND(isonset * (smpl_t)o->hop_size);
      // check if last onset time was more than minioi ago
      if (o->last_onset + o->minioi < new_onset) {
        // start of file: make sure (new_onset - delay) >= 0
        if (o->last_onset > 0 && o->delay > new_onset) {
          isonset = 0;
        } else {
          o->last_onset = MAX(o->delay, new_onset);
        }
      } else {
        isonset = 0;
      }
    }
  } else {
    // we are at the beginning of the file
    if (o->total_frames <= o->delay) {
      // and we don't find silence
      if (!silent) {
        uint64_t new_onset = o->total_frames;
        if (o->total_frames == 0 || o->last_onset + o->minioi < new_onset) {
          isonset = (smpl_t)o->delay / (smpl_t)o->hop_size;
          o->last_onset = o->total_frames + o->delay;
        }
      }
    }
  }
  onset->data[0] = isonset;
  o->total_frames += o->hop_size;
  return;
}

/* the time of the last onset, in samples: 0 before the first one, and when the
 * delay is longer than the time since the start */
static uint64_t aubio_onset_last_time(const aubio_onset_t *o) {
  return o->last_onset > o->delay ? o->last_onset - o->delay : 0;
}

uint_t aubio_onset_get_last(const aubio_onset_t *o) {
  /* modulo 2^32, as the return type is 32 bit */
  return (uint_t)aubio_onset_last_time(o);
}

smpl_t aubio_onset_get_last_s(const aubio_onset_t *o) {
  /* from the 64-bit count, so it stays right past 2^32 samples */
  return (smpl_t)((double)aubio_onset_last_time(o) / (double)o->samplerate);
}

void aubio_onset_skip(aubio_onset_t *o, uint64_t samples) {
  o->total_frames += samples;
}

smpl_t aubio_onset_get_last_ms(const aubio_onset_t *o) {
  return aubio_onset_get_last_s(o) * 1000;
}

uint_t aubio_onset_set_awhitening(aubio_onset_t *o, uint_t enable) {
  o->apply_awhitening = enable ? 1 : 0;
  return AUBIO_OK;
}

smpl_t aubio_onset_get_awhitening(aubio_onset_t *o) {
  return (smpl_t)o->apply_awhitening;
}

uint_t aubio_onset_set_compression(aubio_onset_t *o, smpl_t lambda) {
  if (!isfinite(lambda) || lambda < 0) {
    AUBIO_ERR("onset: compression should be 0 or more and finite, got %f\n",
              (double)lambda);
    return AUBIO_FAIL;
  }
  o->lambda_compression = lambda;
  o->apply_compression = (o->lambda_compression > 0) ? 1 : 0;
  return AUBIO_OK;
}

smpl_t aubio_onset_get_compression(aubio_onset_t *o) {
  return o->apply_compression ? o->lambda_compression : 0;
}

uint_t aubio_onset_set_silence(aubio_onset_t *o, smpl_t silence) {
  if (!isfinite(silence)) {
    AUBIO_ERR("onset: silence threshold should be finite, got %f\n",
              (double)silence);
    return AUBIO_FAIL;
  }
  o->silence = silence;
  return AUBIO_OK;
}

smpl_t aubio_onset_get_silence(const aubio_onset_t *o) { return o->silence; }

uint_t aubio_onset_set_threshold(aubio_onset_t *o, smpl_t threshold) {
  if (!isfinite(threshold)) {
    AUBIO_ERR("onset: peak-picking threshold should be finite, got %f\n",
              (double)threshold);
    return AUBIO_FAIL;
  }
  aubio_peakpicker_set_threshold(o->pp, threshold);
  return AUBIO_OK;
}

smpl_t aubio_onset_get_threshold(const aubio_onset_t *o) {
  return aubio_peakpicker_get_threshold(o->pp);
}

uint_t aubio_onset_set_minioi(aubio_onset_t *o, uint_t minioi) {
  o->minioi = minioi;
  return AUBIO_OK;
}

uint_t aubio_onset_get_minioi(const aubio_onset_t *o) { return o->minioi; }

/* convert time, of which a second has per_s, to samples. name is the setting
 * and unit that of time: the errors say what the caller gave */
static uint_t aubio_onset_time_to_samples(const aubio_onset_t *o,
                                          const char_t *name, smpl_t time,
                                          smpl_t per_s, const char_t *unit,
                                          uint_t *samples) {
  /* a negative or non-finite value has no uint_t conversion */
  if (!isfinite(time) || time < 0) {
    AUBIO_ERR("onset: %s should be 0 %s or more and finite, got %g %s\n", name,
              unit, (double)time, unit);
    return AUBIO_FAIL;
  }
  smpl_t rounded = ROUND(time / per_s * (smpl_t)o->samplerate);
  /* compared as a float, before the conversion: (smpl_t)UINT_MAX would round
   * up to 2^32, one more than fits */
  if (!(rounded < (smpl_t)4294967296.)) {
    AUBIO_ERR("onset: %s should fit in 32 bits as samples, got %g %s\n", name,
              (double)time, unit);
    return AUBIO_FAIL;
  }
  *samples = (uint_t)rounded;
  return AUBIO_OK;
}

uint_t aubio_onset_set_minioi_s(aubio_onset_t *o, smpl_t minioi) {
  uint_t samples;
  if (aubio_onset_time_to_samples(o, "minioi", minioi, 1, "s", &samples))
    return AUBIO_FAIL;
  return aubio_onset_set_minioi(o, samples);
}

smpl_t aubio_onset_get_minioi_s(const aubio_onset_t *o) {
  return (smpl_t)aubio_onset_get_minioi(o) / (smpl_t)o->samplerate;
}

uint_t aubio_onset_set_minioi_ms(aubio_onset_t *o, smpl_t minioi) {
  uint_t samples;
  if (aubio_onset_time_to_samples(o, "minioi", minioi, 1000, "ms", &samples))
    return AUBIO_FAIL;
  return aubio_onset_set_minioi(o, samples);
}

smpl_t aubio_onset_get_minioi_ms(const aubio_onset_t *o) {
  return aubio_onset_get_minioi_s(o) * 1000;
}

uint_t aubio_onset_set_delay(aubio_onset_t *o, uint_t delay) {
  o->delay = delay;
  return AUBIO_OK;
}

uint_t aubio_onset_get_delay(const aubio_onset_t *o) { return o->delay; }

uint_t aubio_onset_set_delay_s(aubio_onset_t *o, smpl_t delay) {
  uint_t samples;
  if (aubio_onset_time_to_samples(o, "delay", delay, 1, "s", &samples))
    return AUBIO_FAIL;
  return aubio_onset_set_delay(o, samples);
}

smpl_t aubio_onset_get_delay_s(const aubio_onset_t *o) {
  return (smpl_t)aubio_onset_get_delay(o) / (smpl_t)o->samplerate;
}

uint_t aubio_onset_set_delay_ms(aubio_onset_t *o, smpl_t delay) {
  uint_t samples;
  if (aubio_onset_time_to_samples(o, "delay", delay, 1000, "ms", &samples))
    return AUBIO_FAIL;
  return aubio_onset_set_delay(o, samples);
}

smpl_t aubio_onset_get_delay_ms(const aubio_onset_t *o) {
  return aubio_onset_get_delay_s(o) * 1000;
}

/* the mode of the peak picker, with the windows for the method. Returns
 * non-zero and changes nothing if there is no memory for them */
static uint_t aubio_onset_set_picker_mode(aubio_onset_t *o, uint_t enable) {
  /* librosa.onset.onset_detect's windows: the peak must top the frames of
   * the last 30 ms, and the mean is taken over the last 100 ms. Over 100 ms an
   * onset raises the threshold for the next: hfc takes the 50 ms before the
   * peak, which raises F by 0.02 at the same threshold. The others would report
   * the noise after a song more often. */
  double frames_per_s = (double)o->samplerate / (double)o->hop_size;
  uint_t is_hfc =
      strcmp(o->method, "hfc") == 0 || strcmp(o->method, "default") == 0;
  uint_t pre_max = (uint_t)floor(0.03 * frames_per_s + .5);
  uint_t pre_avg = (uint_t)floor(0.1 * frames_per_s + .5);
  /* the history is as long for hfc: with one length for all methods, a change
   * of method needs memory for the recovery only, which is set first, so it
   * can't fail half way */
  uint_t before = is_hfc ? (uint_t)floor(0.05 * frames_per_s + .5) : 0;
  /* the running maximum halves in 5 s */
  smpl_t decay = (smpl_t)pow(0.5, 1. / (5. * frames_per_s));
  smpl_t masking = 0;
  uint_t hold = 0, settle = 0, gap = 0, forget = 0;
  if (pre_max < 1)
    pre_max = 1;
  if (pre_avg < pre_max)
    pre_avg = pre_max;
  if (is_hfc && before < pre_max)
    before = pre_max;
  if (enable && strcmp(o->method, "superflux") != 0) {
    /* a lone spike is forgotten after half a second. superflux is left as
     * it is: in dB, a pop raises it less, and forgetting added 0.9 false
     * reports a minute to music without pops, and 13 % more right after a
     * jump from quiet to loud. */
    settle = o->buf_size / o->hop_size + 1;
    /* a hit stays in the window for buf_size samples, and its tail or a beat
     * of two tones can peak again in them. What an onset adds to the threshold
     * falls to 1/e in half a window, at least by a little for a window of 2^26
     * and a hop of 1. A weaker hit in that time can be missed. The other methods
     * gain nothing: wphase only with a lower threshold at 4096, which reports
     * white noise after a song 7 times as often. */
    if (is_hfc || strcmp(o->method, "complex") == 0 ||
        strcmp(o->method, "complexdomain") == 0)
      masking = (smpl_t)MIN(
          exp(-2. * (double)o->hop_size / (double)o->buf_size), .999999);
    hold = (uint_t)floor(0.5 * frames_per_s + .5);
    gap = (uint_t)floor(0.2 * frames_per_s + .5);
    if (hold < settle + 2)
      hold = settle + 2;
    /* hfc forgets louder music after a second: 0.7 s adds 1.1 false reports a
     * minute on strummed guitar, and with 1.5 s 31 % of the onsets are found
     * 1 to 2 s after a drop, not 55 %. After a song that ends in noise, the
     * noise then sets the threshold. With a window of 1024 or more hfc still
     * reports next to none of it, but the others do: in brown noise complex went from
     * 12 to 66 reports a minute, mkl from 17 to 92 and specflux from 8 to 36,
     * and phase, specdiff and kl, with the whitening of 250 s it had then, fired in
     * white and pink noise too.
     * wphase does it as well, at that price: without it, 8 % of the onsets were
     * found 1 to 2 s after a drop of 20 dB, with it 71 %, but there were 585
     * reports a minute in the hum after a song, not 289, and 119 in tape hiss,
     * not 41. */
    if (is_hfc || strcmp(o->method, "wphase") == 0) {
      forget = (uint_t)floor(frames_per_s + .5);
      if (forget < settle + 2)
        forget = settle + 2;
    }
  }
  /* the recovery first. The mode after it fails only if it was never on: then
   * the picker doesn't look at the recovery */
  if (aubio_peakpicker_set_spike_recovery(o->pp, hold, settle, gap, forget) ||
      aubio_peakpicker_set_masking(o->pp, masking) ||
      aubio_peakpicker_set_low_latency(o->pp, enable, pre_max, pre_avg,
                                       decay)) {
    return AUBIO_FAIL;
  }
  aubio_peakpicker_set_mean_before(o->pp, before);
  o->low_latency = enable;
  return AUBIO_OK;
}

/* the threshold and the delay for the picker's mode and the method */
static void aubio_onset_set_picker_parameters(aubio_onset_t *o) {
  if (o->low_latency) {
    aubio_onset_set_low_latency_picker_parameters(o);
  } else {
    aubio_onset_set_default_picker_parameters(o);
  }
}

uint_t aubio_onset_set_low_latency(aubio_onset_t *o, uint_t enable) {
  const uint_t before = o->low_latency;
  if (aubio_onset_set_picker_mode(o, enable ? 1 : 0))
    return AUBIO_FAIL;
  if (o->low_latency != before)
    aubio_onset_set_picker_parameters(o);
  return AUBIO_OK;
}

uint_t aubio_onset_get_low_latency(const aubio_onset_t *o) {
  return o->low_latency;
}

smpl_t aubio_onset_get_descriptor(const aubio_onset_t *o) {
  return o->desc->data[0];
}

smpl_t aubio_onset_get_thresholded_descriptor(const aubio_onset_t *o) {
  fvec_t *thresholded = aubio_peakpicker_get_thresholded_input(o->pp);
  return thresholded->data[0];
}

/* Allocate memory for an onset detection */
aubio_onset_t *new_aubio_onset(const char_t *onset_mode, uint_t buf_size,
                               uint_t hop_size, uint_t samplerate) {
  aubio_onset_t *o = AUBIO_NEW(aubio_onset_t);

  if (!o) {
    return NULL;
  }

  /* check parameters are valid */
  if (onset_mode == NULL) {
    AUBIO_ERR("onset: can not use NULL for the onset detection method\n");
    goto beach;
  } else if ((sint_t)hop_size < 1) {
    AUBIO_ERR("onset: got hop_size %d, but can not be < 1\n", hop_size);
    goto beach;
  } else if ((sint_t)buf_size < 2) {
    AUBIO_ERR("onset: got buffer_size %d, but can not be < 2\n", buf_size);
    goto beach;
  } else if (buf_size < hop_size) {
    AUBIO_ERR("onset: hop size (%d) is larger than win size (%d)\n", hop_size,
              buf_size);
    goto beach;
  } else if ((sint_t)samplerate < 1) {
    AUBIO_ERR("onset: samplerate (%d) can not be < 1\n", samplerate);
    goto beach;
  }

  /* store creation parameters */
  o->samplerate = samplerate;
  o->hop_size = hop_size;
  o->buf_size = buf_size;
  o->low_latency = 0;
  strncpy(o->method, onset_mode, sizeof(o->method) - 1);
  o->method[sizeof(o->method) - 1] = '\0';

  /* allocate memory */
  o->pv = new_aubio_pvoc(buf_size, o->hop_size);
  o->pp = new_aubio_peakpicker();
  o->od = new_aubio_specdesc(onset_mode, buf_size);
  o->fftgrain = new_cvec(buf_size);
  o->desc = new_fvec(1);
  o->spectral_whitening =
      new_aubio_spectral_whitening(buf_size, hop_size, samplerate);

  if (!o->pv || !o->pp || !o->od || !o->fftgrain || !o->desc ||
      !o->spectral_whitening)
    goto beach;

  o->reads_phase = aubio_specdesc_reads_phase(o->od);
  if (aubio_specdesc_set_samplerate(o->od, samplerate))
    goto beach;

  /* initialize internal variables */
  if (aubio_onset_set_default_parameters(o, onset_mode))
    goto beach;

  aubio_onset_reset(o);
  return o;

beach:
  del_aubio_onset(o);
  return NULL;
}

void aubio_onset_reset(aubio_onset_t *o) {
  aubio_pvoc_reset(o->pv);
  aubio_specdesc_reset(o->od);
  aubio_peakpicker_reset(o->pp);
  aubio_spectral_whitening_reset(o->spectral_whitening);
  fvec_zeros(o->desc);
  o->last_onset = 0;
  o->total_frames = 0;
  /* the window starts full of zeros: count the input before the start as
   * silent, so that noise below the threshold at the start, which the
   * window fills with, is not reported */
  o->silent_hops = UINT_MAX;
}

/* threshold and delay of the default picker for the method */
static void aubio_onset_set_default_picker_parameters(aubio_onset_t *o) {
  const char_t *m = o->method;
  double threshold = 0.3, delay = 4.3;
  if (strcmp(m, "hfc") == 0 || strcmp(m, "default") == 0) {
    threshold = 0.058;
  } else if (strcmp(m, "complexdomain") == 0 || strcmp(m, "complex") == 0) {
    threshold = 0.15;
    delay = 4.6;
  } else if (strcmp(m, "mkl") == 0) {
    threshold = 0.05;
  } else if (strcmp(m, "kl") == 0) {
    threshold = 0.28;
  } else if (strcmp(m, "specflux") == 0) {
    threshold = 0.18;
  } else if (strcmp(m, "superflux") == 0) {
    threshold = AUBIO_ONSET_SUPERFLUX_THRESHOLD;
  }
  aubio_onset_set_threshold(o, (smpl_t)threshold);
  aubio_onset_set_delay(o, (uint_t)(delay * o->hop_size));
}

/* the settings of each method.
 *
 * The low-latency picker by default: with it, hfc at LedFx's settings (window
 * 1024, hop 500, 30000 Hz) went from F 0.28 to 0.68 within 50 ms on 45
 * annotated recordings of drums, guitar, piano and voice, with half the reports
 * away from any onset. energy gained nothing from it and keeps the default
 * picker, as does old_default, which gives the results of old version.
 *
 * The whitening divides each bin by its peak, which falls by 60 dB in the relax
 * time, and by no less than the floor. kl was best with about 5 s on 267 annotated
 * clips. With 250 s, a quiet song after a loud one stays under the peaks of the loud
 * one for minutes. The floor keeps the noise after a song from being whitened up to
 * the level of the song. A bin's norm grows with the window, and so does kl's floor.
 *
 * Whitening of 3 to 10 s raised F for energy, specdiff and complex too, but they then
 * missed more onsets where only the bass rises, under 150 Hz: at a window of 1024,
 * energy found 60 % of 1507 of them, not 80 %. So they keep their settings. kl found
 * more of those too, 46 % and not 28 %, but a bass note alone in steady noise, 30 to
 * 40 dB below it, can now be missed. */
/* clang-format off */
static const struct {
  const char_t *method;
  double compression; /* 0 for none */
  double relax_time;  /* of the whitening, in seconds */
  double floor;       /* of the whitening */
  uint_t awhitening;
  uint_t floor_grows; /* the floor is for a window of 1024, and grows with it */
  uint_t low_latency;
} aubio_onset_defaults[] = {
  /* 250 s and 1e-4 are those of a new whitening object. They are set too where
   * whitening is off, for aubio_onset_set_awhitening() */
  { "default",        1., 250., 1e-4, 0, 0, 1 },
  { "hfc",            1., 250., 1e-4, 0, 0, 1 },
  { "energy",         0., 250., 1e-4, 0, 0, 0 },
  { "complex",        1., 250., 1e-4, 1, 0, 1 },
  { "complexdomain",  1., 250., 1e-4, 1, 0, 1 },
  { "phase",          0., 250., 1e-4, 0, 0, 1 },
  { "wphase",         0., 250., 1e-4, 0, 0, 1 },
  { "specdiff",       0., 250., 1e-4, 0, 0, 1 },
  { "mkl",          0.02, 250., 1e-4, 1, 0, 1 },
  { "kl",             1.,   5., 0.03, 1, 1, 1 },
  { "specflux",      10., 100., 1.,   1, 0, 1 },
  { "superflux",      0., 250., 1e-4, 0, 0, 1 }, /* mel bands in dB */
  { "old_default",    0., 250., 1e-4, 0, 0, 0 },
};
/* clang-format on */

uint_t aubio_onset_set_default_parameters(aubio_onset_t *o,
                                          const char_t *onset_mode) {
  const uint_t n_methods =
      sizeof(aubio_onset_defaults) / sizeof(aubio_onset_defaults[0]);
  char_t before[sizeof(o->method)];
  double floor;
  uint_t i;
  if (onset_mode == NULL) {
    AUBIO_ERR("onset: can not use NULL for the onset detection method\n");
    return AUBIO_FAIL;
  }
  for (i = 0; i < n_methods; i++) {
    if (strcmp(onset_mode, aubio_onset_defaults[i].method) == 0)
      break;
  }
  if (i == n_methods) {
    AUBIO_ERR("onset: '%s' is not an onset method, should be default, hfc, "
              "energy, complex, complexdomain, phase, wphase, specdiff, mkl, "
              "kl, specflux, superflux or old_default\n",
              onset_mode);
    return AUBIO_FAIL;
  }

  /* the picker's mode first, which depends on the method: only this can fail,
   * for memory */
  memcpy(before, o->method, sizeof(before));
  strncpy(o->method, onset_mode, sizeof(o->method) - 1);
  o->method[sizeof(o->method) - 1] = '\0';
  if (aubio_onset_set_picker_mode(o, aubio_onset_defaults[i].low_latency)) {
    memcpy(o->method, before, sizeof(before));
    return AUBIO_FAIL;
  }
  aubio_onset_set_picker_parameters(o);

  aubio_onset_set_minioi_ms(o, strcmp(onset_mode, "old_default") ? 50. : 20.);
  aubio_onset_set_silence(o, -70.);
  aubio_onset_set_compression(o, (smpl_t)aubio_onset_defaults[i].compression);
  aubio_onset_set_awhitening(o, aubio_onset_defaults[i].awhitening);
  floor = aubio_onset_defaults[i].floor;
  if (aubio_onset_defaults[i].floor_grows)
    floor *= o->buf_size / 1024.;
  aubio_spectral_whitening_set_relax_time(
      o->spectral_whitening, (smpl_t)aubio_onset_defaults[i].relax_time);
  aubio_spectral_whitening_set_floor(o->spectral_whitening, (smpl_t)floor);
  return AUBIO_OK;
}

void del_aubio_onset(aubio_onset_t *o) {
  if (!o)
    return;
  if (o->spectral_whitening)
    del_aubio_spectral_whitening(o->spectral_whitening);
  if (o->od)
    del_aubio_specdesc(o->od);
  if (o->pp)
    del_aubio_peakpicker(o->pp);
  if (o->pv)
    del_aubio_pvoc(o->pv);
  if (o->desc)
    del_fvec(o->desc);
  if (o->fftgrain)
    del_cvec(o->fftgrain);
  AUBIO_FREE(o);
}
