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
#include "mathutils.h"
#include "lvec.h"
#include "temporal/filter.h"
#include "temporal/biquad.h"
#include "onset/peakpicker.h"
#include "onset/peakpicker_priv.h"

/* peak picking parameters, default values in brackets
 *
 *     [<----post----|--pre-->]
 *  .................|.............
 *  time->           ^now
 */
struct _aubio_peakpicker_t {
  /** thresh: offset threshold [0.1] */
  smpl_t threshold;
  /** win_post: median filter window length (causal part) [5] */
  uint_t win_post;
  /** pre: median filter window (anti-causal part) [1] */
  uint_t win_pre;
  /** biquad lowpass filter */
  aubio_filter_t *biquad;
  /** original onsets */
  fvec_t *onset_keep;
  /** modified onsets */
  fvec_t *onset_proc;
  /** peak picked window [3] */
  fvec_t *onset_peek;
  /** thresholded function */
  fvec_t *thresholded;
  /** scratch pad for biquad and median */
  fvec_t *scratch;

  /** low-latency mode: decide on each frame as it comes [0] */
  uint_t low_latency;
  /** frames before the current one that it must not be below [2] */
  uint_t pre_max;
  /** the last pre_avg + 1 input values, the newest last [6 + 1] */
  fvec_t *history;
  /** running maximum of the input, to normalise the threshold */
  smpl_t running_max;
  /** factor applied to the running maximum at each frame */
  smpl_t decay;
  /** what the last onset still adds to the threshold, and the factor applied
   * to it at each frame [0, nothing] */
  smpl_t masking;
  smpl_t masking_decay;
  /** the mean is that of so many frames before the current one [0, of the
   * whole history] */
  uint_t mean_before;

  /** a lone spike: frames without a value near the running maximum
   * before it is forgotten [0, never], frames after a peak that still
   * hold some of it, and before it that may belong to its attack */
  uint_t hold;
  uint_t settle;
  uint_t gap;
  /** louder music before: frames that must all be much quieter before it
   * is forgotten [0, never] */
  uint_t forget;
  /** the last inputs, at least hold and forget of them, and the power of
   * the last frames, at least gap + hold + 1 and forget of them, the
   * newest last */
  fvec_t *recent;
  fvec_t *levels;
  /** frames since a value came near the running maximum */
  uint_t unmatched;
  /** the power at the peak that set the running maximum, and before it */
  smpl_t peak_level;
  smpl_t before_level;
  /** the power of the loudest frame since louder music was last
   * forgotten, and frames since one came near it */
  smpl_t loudest;
  uint_t quiet;
};

/* Low-latency mode, after librosa.util.peak_pick (Böck, Krebs and Schedl,
 * Evaluating the online capabilities of onset detection methods, ISMIR
 * 2012) with post_max = post_avg = 1, so that no frame after the current
 * one is needed. The current frame is an onset when it is
 *
 *  - at least each of the pre_max frames before it, and
 *  - above the mean of itself and the pre_avg frames before it by
 *    threshold times a running maximum of the input, and by what the last
 *    onset still masks,
 *
 * and above 0. With p->mean_before the mean is of the frames before it only:
 * the frame itself takes a part of its rise away again, the more the shorter
 * the mean. The running maximum follows any rise at once and decays by
 * p->decay per frame; it plays the part of onset_detect(normalize=True),
 * which divides by the maximum of the whole signal. The output is 1 on an
 * onset: the onset is placed at the end of the current frame. The minimum
 * interval between onsets (librosa's wait) is left to aubio_onset_t.
 *
 * Masking: right after an onset, the threshold is higher by as much as that
 * onset stood out, and this decays by p->masking_decay per frame. The tail of a
 * hit and the beating of a chord otherwise report it twice, and the window of
 * the descriptor holds a hit for longer than the minimum interval. */
/* A lone spike. The running maximum stands for how strong the onsets of this
 * music are, and with a half-life of 5 s it stays there through its quieter
 * bars. A pop or a bump of the microphone sets it just as well, and used to
 * hide the onsets after it. A peak is forgotten when
 *
 *  - no value has come within 1 / AUBIO_PEAKPICKER_SPIKE_RATIO of the running
 *    maximum for p->hold frames, and
 *  - the input was AUBIO_PEAKPICKER_SPIKE_LEVEL (a power, 10 dB) louder at the
 *    peak than before it and than in those frames.
 *
 * The running maximum is then the largest value since. The first alone also
 * holds for the attack of a pad, whose descriptor falls while the sound goes
 * on: the reports on sustained chords doubled with it. The level after the
 * peak tells the two apart, and the level before it a spike from the last
 * hit of a song that stops, where the noise floor would set the threshold.
 * The constants were chosen on 137 annotated clips. On 160 others hfc found
 * 99 % of its onsets after pops 10 to 30 dB above the music, against 0 to 5 %
 * before, and the onset F-measure changed by -0.0003 (phase) to +0.013. */
#define AUBIO_PEAKPICKER_SPIKE_RATIO 3
#define AUBIO_PEAKPICKER_SPIKE_LEVEL ((smpl_t)10.)

/* the largest of n values of v from start on */
static smpl_t aubio_peakpicker_max(const fvec_t *v, uint_t start, uint_t n) {
  smpl_t m = 0.;
  uint_t j;
  for (j = start; j < start + n; j++)
    m = MAX(m, v->data[j]);
  return m;
}

static void aubio_peakpicker_forget_spike(aubio_peakpicker_t *p, smpl_t x,
                                          smpl_t level) {
  uint_t n, newest;
  if (!p->hold)
    return;
  fvec_push(p->recent, x);
  fvec_push(p->levels, level);
  newest = p->levels->length - 1;
  if (x >= p->running_max) {
    /* this frame set it */
    p->unmatched = 0;
    p->peak_level =
        aubio_peakpicker_max(p->levels, newest - p->settle, p->settle + 1);
    p->before_level =
        aubio_peakpicker_max(p->levels, newest - p->gap - p->hold, p->hold);
    return;
  }
  if (x * AUBIO_PEAKPICKER_SPIKE_RATIO >= p->running_max) {
    p->unmatched = 0;
    return;
  }
  /* a spike may last some frames, so that its end is still in the first of
   * these checks. After as long again it was no spike: a pad must not turn
   * into one when it ends */
  if (p->unmatched >= 2 * p->hold)
    return;
  p->unmatched++;
  if (p->unmatched >= p->hold) {
    smpl_t limit = p->peak_level / AUBIO_PEAKPICKER_SPIKE_LEVEL, after;
    n = p->hold - p->settle;
    after = aubio_peakpicker_max(p->levels, newest + 1 - n, n);
    if (after < limit && p->before_level < limit) {
      p->running_max =
          aubio_peakpicker_max(p->recent, p->recent->length - n, n);
      p->unmatched = 0;
      p->peak_level = after;
    }
  }
}

/* Louder music before. When the music gets much quieter at once, the running
 * maximum still stands for the louder part, and with a half-life of 5 s it hid
 * the onsets for seconds, longer after a larger drop. So once every one of the
 * last p->forget frames was AUBIO_PEAKPICKER_FORGET_LEVEL (a power, 15 dB)
 * quieter than the loudest since this was last done, the picker goes on as if
 * it had heard only those: the running maximum falls to their largest value,
 * and never rises, as a lone spike among them may have been
 * forgotten already. As long as one frame in them comes near the loudest,
 * nothing changes; in a longer bar with one loud part, the beats after it are
 * found sooner.
 * On the full mixes among 365 annotated clips, hfc finds 55 and 53 % of the
 * onsets 1 to 2 s after a drop of 20 and 30 dB, against 4 and 0 % before and
 * 61 % without a drop. On all clips the onset F-measure is the same (0.682),
 * with 0.9 more false reports a minute on strummed guitar. 18 dB does about as
 * well; 12 dB reports a little more on pads and in singing.
 * The price is singing without a band: on 45 clips not used before, false
 * reports went from 36.6 to 44.3 a minute, half of the added ones 30 dB or
 * more below the loud parts, as quiet sounds in a pause are heard too. */
#define AUBIO_PEAKPICKER_FORGET_LEVEL ((smpl_t)31.6)

static void aubio_peakpicker_forget_louder_music(aubio_peakpicker_t *p,
                                                 smpl_t level) {
  uint_t n, newest;
  smpl_t largest;
  if (!p->forget)
    return;
  p->loudest = MAX(p->loudest, level);
  if (level * AUBIO_PEAKPICKER_FORGET_LEVEL >= p->loudest) {
    p->quiet = 0;
    return;
  }
  p->quiet++;
  if (p->quiet < p->forget)
    return;
  /* the windows of the first of these frames still hold some louder music */
  n = p->forget - p->settle;
  largest = aubio_peakpicker_max(p->recent, p->recent->length - n, n);
  p->running_max = MIN(p->running_max, largest);
  /* the same question for these frames: the last of them may be much quieter
   * than the first */
  newest = p->levels->length - 1;
  p->loudest =
      aubio_peakpicker_max(p->levels, newest + 1 - p->forget, p->forget);
  p->quiet = 0;
  while (p->levels->data[newest - p->quiet] * AUBIO_PEAKPICKER_FORGET_LEVEL <
         p->loudest)
    p->quiet++;
  /* nor does the louder music count as what came before a lone spike */
  p->unmatched = 0;
  p->peak_level = p->loudest;
  p->before_level = 0.;
}

static void aubio_peakpicker_do_low_latency(aubio_peakpicker_t *p,
                                            fvec_t *onset, smpl_t input_level,
                                            fvec_t *out) {
  fvec_t *history = p->history;
  smpl_t x = onset->data[0];
  smpl_t mean, level;
  uint_t j, is_max = 1;

  fvec_push(history, x);
  p->running_max = MAX(x, p->running_max * p->decay);
  aubio_peakpicker_forget_spike(p, x, input_level);
  aubio_peakpicker_forget_louder_music(p, input_level);
  if (p->mean_before) {
    const uint_t n = MIN(p->mean_before, history->length - 1);
    mean = 0;
    for (j = history->length - 1 - n; j < history->length - 1; j++)
      mean += history->data[j];
    mean /= (smpl_t)n;
  } else {
    mean = fvec_mean(history);
  }
  for (j = history->length - 1 - p->pre_max; j < history->length - 1; j++) {
    if (history->data[j] > x)
      is_max = 0;
  }
  p->masking *= p->masking_decay;
  level = mean + p->threshold * p->running_max + p->masking;
  p->thresholded->data[0] = x - level;
  out->data[0] = (is_max && x >= level && x > 0) ? 1. : 0.;
  if (out->data[0] > 0)
    p->masking = MAX(p->masking, x - mean);
}

/** modified version for real time, moving mean adaptive threshold this method
 * is slightly more permissive than the offline one, and yelds to an increase
 * of false positives. best  */
void aubio_peakpicker_do(aubio_peakpicker_t *p, fvec_t *onset, fvec_t *out) {
  aubio_peakpicker_do_level(p, onset, 0., out);
}

void aubio_peakpicker_do_level(aubio_peakpicker_t *p, fvec_t *onset,
                               smpl_t level, fvec_t *out) {
  fvec_t *onset_keep = p->onset_keep;
  fvec_t *onset_proc = p->onset_proc;
  fvec_t *onset_peek = p->onset_peek;
  fvec_t *thresholded = p->thresholded;
  fvec_t *scratch = p->scratch;
  smpl_t mean = 0., median = 0.;

  if (p->low_latency) {
    aubio_peakpicker_do_low_latency(p, onset, level, out);
    return;
  }

  /* push new novelty to the end */
  fvec_push(onset_keep, onset->data[0]);
  /* store a copy */
  fvec_copy(onset_keep, onset_proc);

  /* filter this copy */
  aubio_filter_do_filtfilt(p->biquad, onset_proc, scratch);

  /* calculate mean and median for onset_proc */
  mean = fvec_mean(onset_proc);

  /* copy to scratch and compute its median */
  fvec_copy(onset_proc, scratch);
  median = fvec_median(scratch);

  /* calculate new tresholded value */
  thresholded->data[0] =
      onset_proc->data[p->win_post] - median - mean * p->threshold;
  fvec_push(onset_peek, thresholded->data[0]);
  if (fvec_peakpick(onset_peek, 1)) {
    out->data[0] = fvec_quadratic_peak_pos(onset_peek, 1);
  } else {
    out->data[0] = 0;
  }
}

/** this method returns the current value in the pick peaking buffer
 * after smoothing
 */
fvec_t *aubio_peakpicker_get_thresholded_input(aubio_peakpicker_t *p) {
  return p->thresholded;
}

uint_t aubio_peakpicker_set_threshold(aubio_peakpicker_t *p, smpl_t threshold) {
  p->threshold = threshold;
  return AUBIO_OK;
}

smpl_t aubio_peakpicker_get_threshold(aubio_peakpicker_t *p) {
  return p->threshold;
}

uint_t aubio_peakpicker_set_low_latency(aubio_peakpicker_t *p, uint_t enable,
                                        uint_t pre_max, uint_t pre_avg,
                                        smpl_t decay) {
  fvec_t *history;
  if (!enable) {
    p->low_latency = 0;
    return AUBIO_OK;
  }
  if (pre_avg < 1 || pre_max > pre_avg || !(decay > 0) || decay > 1) {
    AUBIO_ERR("peakpicker: low latency needs 0 <= pre_max <= pre_avg, "
              "pre_avg >= 1 and 0 < decay <= 1, got %d, %d and %f\n",
              pre_max, pre_avg, (double)decay);
    return AUBIO_FAIL;
  }
  /* as long as the last one, it is used again: this can't fail then */
  if (p->history && p->history->length == pre_avg + 1) {
    fvec_zeros(p->history);
  } else {
    history = new_fvec(pre_avg + 1);
    if (!history)
      return AUBIO_FAIL;
    if (p->history)
      del_fvec(p->history);
    p->history = history;
  }
  p->pre_max = pre_max;
  p->decay = decay;
  p->running_max = 0.;
  p->masking = 0;
  p->low_latency = 1;
  return AUBIO_OK;
}

uint_t aubio_peakpicker_set_spike_recovery(aubio_peakpicker_t *p, uint_t hold,
                                           uint_t settle, uint_t gap,
                                           uint_t forget) {
  fvec_t *recent, *levels;
  if (!hold) {
    p->hold = 0;
    p->forget = 0;
    return AUBIO_OK;
  }
  if (settle >= hold || settle > gap + hold) {
    AUBIO_ERR("peakpicker: spike recovery needs settle < hold and settle <= "
              "gap + hold, got %d, %d and %d\n",
              settle, hold, gap);
    return AUBIO_FAIL;
  }
  if (forget && settle >= forget) {
    AUBIO_ERR("peakpicker: spike recovery needs forget 0 or above settle, got "
              "%d and %d\n",
              forget, settle);
    return AUBIO_FAIL;
  }
  recent = new_fvec(MAX(hold, forget));
  levels = new_fvec(MAX(gap + hold + 1, forget));
  if (!recent || !levels) {
    if (recent)
      del_fvec(recent);
    if (levels)
      del_fvec(levels);
    return AUBIO_FAIL;
  }
  if (p->recent)
    del_fvec(p->recent);
  if (p->levels)
    del_fvec(p->levels);
  p->recent = recent;
  p->levels = levels;
  p->hold = hold;
  p->settle = settle;
  p->gap = gap;
  p->forget = forget;
  p->unmatched = 0;
  p->peak_level = 0.;
  p->before_level = 0.;
  p->loudest = 0.;
  p->quiet = 0;
  return AUBIO_OK;
}

uint_t aubio_peakpicker_set_masking(aubio_peakpicker_t *p, smpl_t decay) {
  if (!(decay >= 0) || !(decay < 1)) {
    AUBIO_ERR("peakpicker: masking needs a decay of 0 or more and below 1, got "
              "%f\n",
              (double)decay);
    return AUBIO_FAIL;
  }
  p->masking_decay = decay;
  p->masking = 0;
  return AUBIO_OK;
}

void aubio_peakpicker_set_mean_before(aubio_peakpicker_t *p, uint_t frames) {
  p->mean_before = frames;
}

uint_t aubio_peakpicker_get_low_latency(const aubio_peakpicker_t *p) {
  return p->low_latency;
}

void aubio_peakpicker_reset(aubio_peakpicker_t *p) {
  /* the default picker. onset_proc and scratch are written anew at each frame,
   * and the filter runs from zeros each time */
  fvec_zeros(p->onset_keep);
  fvec_zeros(p->onset_peek);
  fvec_zeros(p->thresholded);
  /* the low-latency one, whose vectors are only made when it is switched on */
  if (p->history)
    fvec_zeros(p->history);
  p->running_max = 0;
  p->masking = 0;
  if (p->recent)
    fvec_zeros(p->recent);
  if (p->levels)
    fvec_zeros(p->levels);
  p->unmatched = 0;
  p->peak_level = 0;
  p->before_level = 0;
  p->loudest = 0;
  p->quiet = 0;
}

aubio_peakpicker_t *new_aubio_peakpicker(void) {
  aubio_peakpicker_t *t = AUBIO_NEW(aubio_peakpicker_t);

  if (!t) {
    return NULL;
  }

  t->threshold = (smpl_t)0.1;
  t->win_post = 5;
  t->win_pre = 1;

  t->scratch = new_fvec(t->win_post + t->win_pre + 1);
  t->onset_keep = new_fvec(t->win_post + t->win_pre + 1);
  t->onset_proc = new_fvec(t->win_post + t->win_pre + 1);
  t->onset_peek = new_fvec(3);
  t->thresholded = new_fvec(1);

  t->low_latency = 0;
  t->history = NULL;
  t->hold = 0;
  t->forget = 0;
  t->recent = NULL;
  t->levels = NULL;

  /* cutoff: low-pass filter with cutoff reduced frequency at 0.34
     generated with octave butter function: [b,a] = butter(2, 0.34);
     gives a1 = -0.59488894, a2 = 0.23484048.

     The filter below uses (a1, a2) = (0.23484048, 0) on purpose. Before
     upstream c9e20ca, set_biquad wrote a2 into a[1] and left a[2] at 0, so
     these are the coefficients the onset thresholds were tuned on; c9e20ca
     fixed set_biquad, and 67b66184 kept the old values here. The true
     Butterworth (-0.59488894, 0.23484048) loses many onsets with those
     thresholds: on synthetic onsets, hfc finds 59 -> 41 of 180, specflux
     149 -> 92, complex 133 -> 67, phase 40 -> 0. Keep these unless the
     thresholds are retuned with it.
   */
  t->biquad =
      new_aubio_filter_biquad((lsmp_t)0.15998789, (lsmp_t)0.31997577,
                              (lsmp_t)0.15998789, (lsmp_t)0.23484048, 0);

  if (!t->scratch || !t->onset_keep || !t->onset_proc || !t->onset_peek ||
      !t->thresholded || !t->biquad) {
    del_aubio_peakpicker(t);
    return NULL;
  }

  return t;
}

void del_aubio_peakpicker(aubio_peakpicker_t *p) {
  if (!p)
    return;
  del_aubio_filter(p->biquad);
  del_fvec(p->onset_keep);
  del_fvec(p->onset_proc);
  del_fvec(p->onset_peek);
  del_fvec(p->thresholded);
  del_fvec(p->scratch);
  if (p->history)
    del_fvec(p->history);
  if (p->recent)
    del_fvec(p->recent);
  if (p->levels)
    del_fvec(p->levels);
  AUBIO_FREE(p);
}
