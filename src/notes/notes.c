/*
  Copyright (C) 2014-2018 Paul Brossier <piem@aubio.org>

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
#include "pitch/pitch.h"
#include "pitch/pitchyinfft.h"
#include "mathutils.h"
#include "onset/onset.h"
#include "spectral/spectral_priv.h"
#include "notes/notes.h"

#define AUBIO_DEFAULT_NOTES_SILENCE -70.
#define AUBIO_DEFAULT_NOTES_RELEASE_DROP 10.
#define AUBIO_DEFAULT_NOTES_MINIOI_MS 30.

/* When a note is given. The pitch of the hops after an onset is not yet that of
 * the note: the window still holds the attack and the sound before. So a note
 * waits until the pitch is steady. A median of the first 6 hops, as before,
 * always took 6 and was often that of the note before.
 *
 * These were chosen on 167 recordings with annotated notes (guitar, voice,
 * flute, brass and woodwinds) at 30000 and 44100 Hz, and checked on others. */
/** the pitch window is buf_size, or 2 or 4 times that: whichever is nearest to
 * this by ratio, in s */
#define AUBIO_NOTES_PITCH_WINDOW .075
/** with fewer periods than this in the pitch window, the pitch is taken from a
 * window twice as long. In the short one, a low sine is up to 3 semitones too
 * high, and the confidence in a clean tone is low */
#define AUBIO_NOTES_FEW_PERIODS 6.
/** the pitch from the long window can be lower than that from the short one, but
 * not higher by more than this, in semitones: then it is that of a note before,
 * which only the long window still holds */
#define AUBIO_NOTES_WINDOWS_DIFFER ((smpl_t)1.)
/** how far, in semitones, the pitches of a steady tone are from the last */
#define AUBIO_NOTES_STEADY_RANGE ((smpl_t).25)
/** how sure of each the pitch detection has to be, after an onset and without
 * one */
#define AUBIO_NOTES_CONFIDENCE ((smpl_t).7)
#define AUBIO_NOTES_CONFIDENCE_CHANGE ((smpl_t).8)
/** in music with several notes at once, the pitch detection is seldom sure of any
 * of them, and yet many of its steady pitches are of notes that sound. So the
 * confidence that is asked for goes down to the lower value as the share of the
 * last onsets with a steady pitch that it wasn't sure of goes from the first to
 * the second of these, */
#define AUBIO_NOTES_CONFIDENCE_LOW .1
#define AUBIO_NOTES_UNSURE_FROM .3
#define AUBIO_NOTES_UNSURE_TO .5
/** where the last onsets are about this many, */
#define AUBIO_NOTES_UNSURE_ONSETS 8.
/** and only from this long after an onset, in s: a sure pitch may still come */
#define AUBIO_NOTES_UNSURE_TIME .04
/** a tone this near to the note that is on, in semitones, is the same note */
#define AUBIO_NOTES_SAME_RANGE ((smpl_t).7)
/** the same note starts again if the level has risen by this much, in dB */
#define AUBIO_NOTES_REPEAT_RISE ((smpl_t)5.)
/** the level is looked at this far back for a rise, in s, or half the onset window
 * and AUBIO_NOTES_RISE_MORE if that is longer: an onset comes that much after its
 * sound */
#define AUBIO_NOTES_RISE_TIME .07
#define AUBIO_NOTES_RISE_MORE .04
/** in place of the level of a hop that was not there yet, in dB: above that of
 * any sound, so that no rise is measured from it */
#define AUBIO_NOTES_NO_LEVEL ((smpl_t)1000.)
/** a vibrato goes back and forth between pitches less than this apart, in
 * semitones */
#define AUBIO_NOTES_VIBRATO_RANGE ((smpl_t)3.)
/** the most hops that are looked back at */
#define AUBIO_NOTES_HISTORY_MAX 1024

struct _aubio_notes_t {

  uint_t onset_buf_size;
  uint_t pitch_buf_size;
  uint_t hop_size;

  uint_t samplerate;

  /** the pitch of the last hops and the confidence in it, the newest last */
  fvec_t *pitches;
  fvec_t *confidences;
  /** the level of the last hops, in dB, the newest last */
  fvec_t *levels;

  aubio_pitch_t *pitch;
  /** the pitch of low notes: the last samples, twice the pitch window, and the
   * same method on them */
  fvec_t *low_samples;
  aubio_pitchyinfft_t *low_pitch;
  fvec_t *pitch_output;

  aubio_onset_t *onset;
  fvec_t *onset_output;

  /** the note that is on, or 0, and its pitch before it was rounded */
  smpl_t curnote;
  smpl_t curpitch;
  /** the pitch of the note before it, which it followed without a gap, or 0 */
  smpl_t lastpitch;

  smpl_t silence_threshold;

  /** hops since the last start of a note, UINT_MAX if there was none */
  uint_t since;
  /** hops since an onset whose note is still to come, itself included, or 0 */
  uint_t isready;
  /** since that onset: whether a pitch was steady, and whether the pitch
   * detection was sure of one */
  uint_t is_steady;
  uint_t is_sure;
  /** the share of the last onsets with a steady pitch that it wasn't sure of */
  double unsure;
  /** the largest rise of the level since that onset, in dB */
  smpl_t rise;
  /** hops of a steady pitch that make a note after an onset, and without one,
   * and the hops after which an onset is given up */
  uint_t steady;
  uint_t change;
  uint_t wait;
  /** the same for a pitch that may be two notes in one window, and for a way
   * back to the note before without an onset */
  uint_t mixed;
  uint_t back;

  smpl_t last_onset_level;
  smpl_t release_drop_level;
};

/** a time as hops, at least min */
static uint_t aubio_notes_hops(const aubio_notes_t *o, double seconds,
                               uint_t min) {
  double hops = floor(seconds * o->samplerate / o->hop_size + .5);
  return (uint_t)MAX(min, MIN(hops, AUBIO_NOTES_HISTORY_MAX));
}

aubio_notes_t *new_aubio_notes(const char_t *method, uint_t buf_size,
                               uint_t hop_size, uint_t samplerate) {
  aubio_notes_t *o = AUBIO_NEW(aubio_notes_t);
  double rise_time;

  if (!o) {
    return NULL;
  }

  // method selects the onset detection function (see specdesc.h), and
  // "default" keeps the onset default (hfc)
  const char_t *onset_method = method;
  const char_t *pitch_method = "default";

  if (method == NULL) {
    AUBIO_ERR("notes: can not use NULL for notes detection method\n");
    goto fail;
  }
  // the pitch windows below are up to four and eight times as long
  if (buf_size > UINT_MAX / 8) {
    AUBIO_ERR("notes: buffer size %d is too large\n", buf_size);
    goto fail;
  }

  o->onset_buf_size = buf_size;
  /* the shorter it is, the sooner it holds the new note alone, and the higher
   * is the lowest note it can tell */
  o->pitch_buf_size = buf_size;
  while (o->pitch_buf_size < buf_size * 4 &&
         o->pitch_buf_size * 1.4142135 < AUBIO_NOTES_PITCH_WINDOW * samplerate)
    o->pitch_buf_size *= 2;
  o->hop_size = hop_size;

  o->samplerate = samplerate;

  o->onset = new_aubio_onset(onset_method, o->onset_buf_size, o->hop_size,
                             o->samplerate);
  if (o->onset == NULL)
    goto fail;
  /* notes keeps the default peak picker. With the low-latency one, the onset
   * default, notes come up to 30 ms sooner, but fewer of them are right: F
   * (within 200 ms) falls by 0.05 on the recordings named above */
  aubio_onset_set_low_latency(o->onset, 0);
  o->onset_output = new_fvec(1);

  o->pitch = new_aubio_pitch(pitch_method, o->pitch_buf_size, o->hop_size,
                             o->samplerate);
  if (o->pitch == NULL)
    goto fail;
  aubio_pitch_set_unit(o->pitch, "midi");
  o->pitch_output = new_fvec(1);
  o->low_samples = new_fvec(o->pitch_buf_size * 2);
  o->low_pitch = new_aubio_pitchyinfft(samplerate, o->pitch_buf_size * 2);

  /* hop_size is above 0 here: the onset object refuses it */
  o->steady = aubio_notes_hops(o, .02, 1) + 1;
  o->change = aubio_notes_hops(o, .03, 2) + 1;
  o->wait = aubio_notes_hops(o, .14, o->steady + 1);
  o->mixed =
      MAX(o->change,
          aubio_notes_hops(o, .5 * o->pitch_buf_size / samplerate, 1) + 2);
  o->wait = MAX(o->wait, o->mixed + o->steady);
  o->back = MAX(o->change, aubio_notes_hops(o, .12, 2) + 1);
  o->pitches = new_fvec(MAX(o->mixed, o->back));
  o->confidences = new_fvec(MAX(o->mixed, o->back));
  rise_time = .5 * o->onset_buf_size / samplerate + AUBIO_NOTES_RISE_MORE;
  rise_time = MAX(AUBIO_NOTES_RISE_TIME, rise_time);
  o->levels = new_fvec(aubio_notes_hops(o, rise_time, 1) + 1);

  if (!o->onset_output || !o->pitch_output || !o->low_samples ||
      !o->low_pitch || !o->pitches || !o->confidences || !o->levels)
    goto fail;

  aubio_notes_set_silence(o, AUBIO_DEFAULT_NOTES_SILENCE);
  aubio_notes_set_minioi_ms(o, AUBIO_DEFAULT_NOTES_MINIOI_MS);

  o->release_drop_level = AUBIO_DEFAULT_NOTES_RELEASE_DROP;

  aubio_notes_reset(o);
  return o;

fail:
  del_aubio_notes(o);
  return NULL;
}

void aubio_notes_reset(aubio_notes_t *o) {
  aubio_onset_reset(o->onset);
  aubio_pitch_reset(o->pitch);
  fvec_zeros(o->low_samples);
  aubio_pitchyinfft_reset(o->low_pitch);
  fvec_zeros(o->pitches);
  fvec_zeros(o->confidences);
  fvec_set_all(o->levels, AUBIO_NOTES_NO_LEVEL);
  o->isready = 0;
  o->is_steady = 0;
  o->is_sure = 0;
  o->unsure = 0; /* as for one voice, until there are onsets */
  o->since = UINT_MAX;
  o->rise = 0;
  o->curnote = 0; /* no note is on */
  o->curpitch = 0;
  o->lastpitch = 0;
  /* of a new object, whatever the silence threshold is */
  o->last_onset_level = AUBIO_DEFAULT_NOTES_SILENCE;
}

uint_t aubio_notes_set_silence(aubio_notes_t *o, smpl_t silence) {
  smpl_t previous = aubio_pitch_get_silence(o->pitch);
  // the pitch object first: its range is narrower than the onset's, and it
  // says which it is
  if (aubio_pitch_set_silence(o->pitch, silence) != AUBIO_OK)
    return AUBIO_FAIL;
  if (aubio_onset_set_silence(o->onset, silence) != AUBIO_OK) {
    aubio_pitch_set_silence(o->pitch, previous);
    return AUBIO_FAIL;
  }
  o->silence_threshold = silence;
  return AUBIO_OK;
}

smpl_t aubio_notes_get_silence(const aubio_notes_t *o) {
  return aubio_pitch_get_silence(o->pitch);
}

uint_t aubio_notes_set_minioi_ms(aubio_notes_t *o, smpl_t minioi_ms) {
  uint_t err = AUBIO_OK;
  if (!o->onset || (aubio_onset_set_minioi_ms(o->onset, minioi_ms) != 0)) {
    err = AUBIO_FAIL;
  }
  return err;
}

smpl_t aubio_notes_get_minioi_ms(const aubio_notes_t *o) {
  return aubio_onset_get_minioi_ms(o->onset);
}

uint_t aubio_notes_set_release_drop(aubio_notes_t *o,
                                    smpl_t release_drop_level) {
  uint_t err = AUBIO_OK;
  if (!isfinite(release_drop_level) || release_drop_level <= 0) {
    AUBIO_ERR("notes: release_drop should be finite and > 0, got %f\n",
              (double)release_drop_level);
    err = AUBIO_FAIL;
  } else {
    o->release_drop_level = release_drop_level;
  }
  return err;
}

smpl_t aubio_notes_get_release_drop(const aubio_notes_t *o) {
  return o->release_drop_level;
}

/** keep the last samples for the pitch of low notes. A block with a value that no
 * sound has is silence, as it is for the pitch object */
static void aubio_notes_keep_samples(aubio_notes_t *o, const fvec_t *input,
                                     uint_t is_valid) {
  fvec_t *samples = o->low_samples;
  const uint_t kept = samples->length - input->length;
  uint_t j;
  for (j = 0; j < kept; j++)
    samples->data[j] = samples->data[j + input->length];
  for (j = 0; j < input->length; j++)
    samples->data[j + kept] = is_valid ? input->data[j] : 0;
}

/** find the pitch of a block, as a MIDI number or 0, and the confidence in it */
static void aubio_notes_do_pitch(aubio_notes_t *o, const fvec_t *input,
                                 uint_t is_valid) {
  const double window = (double)o->pitch_buf_size / o->samplerate;
  smpl_t pitch, low, period, confidence;
  aubio_pitch_do(o->pitch, input, o->pitch_output);
  pitch = o->pitch_output->data[0];
  confidence = aubio_pitch_get_confidence(o->pitch);
  aubio_notes_keep_samples(o, input, is_valid);
  if (pitch > 0 &&
      (double)aubio_miditofreq(pitch) * window < AUBIO_NOTES_FEW_PERIODS) {
    aubio_pitchyinfft_do(o->low_pitch, o->low_samples, o->pitch_output);
    period = o->pitch_output->data[0];
    low = period > 0 ? aubio_freqtomidi((smpl_t)o->samplerate / period) : 0;
    pitch = low <= pitch + AUBIO_NOTES_WINDOWS_DIFFER ? low : 0;
    confidence = aubio_pitchyinfft_get_confidence(o->low_pitch);
  }
  fvec_push(o->pitches, pitch);
  fvec_push(o->confidences, confidence);
}

/** whether a pitch may be that of the note that is on and of the next one
 * together. While the window holds both, their common period is found: 220 Hz
 * for 440 and 660 Hz. That is a whole fraction of the note that is on, and it is
 * gone after half a window */
static uint_t aubio_notes_is_mixed(const aubio_notes_t *o, smpl_t pitch) {
  const double down = o->curpitch - pitch;
  double ratio, nearest;
  if (o->curnote == 0)
    return 0;
  ratio = pow(2., down / 12.);
  nearest = floor(ratio + .5);
  /* 2 % is a third of a semitone */
  return nearest >= 2. && fabs(ratio / nearest - 1.) < .02;
}

/** the MIDI note of a pitch. They end at 127, and a pitch can be above that, from
 * 12.9 kHz */
static smpl_t aubio_notes_number(smpl_t pitch) {
  return MAX(0, MIN(127, ROUND(pitch)));
}

/** whether this pitch is another note than the one that is on. A vibrato or a
 * slide within one note is not */
static uint_t aubio_notes_is_other(const aubio_notes_t *o, smpl_t pitch) {
  return aubio_notes_number(pitch) != o->curnote &&
         ABS(pitch - o->curpitch) >= AUBIO_NOTES_SAME_RANGE;
}

/** whether the pitch now is that of the note before the one that is on, and so
 * near that it may be a vibrato */
static uint_t aubio_notes_is_back(const aubio_notes_t *o) {
  const smpl_t pitch = o->pitches->data[o->pitches->length - 1];
  return o->curnote != 0 && o->lastpitch > 0 &&
         ABS(o->curpitch - o->lastpitch) < AUBIO_NOTES_VIBRATO_RANGE &&
         ABS(pitch - o->lastpitch) < AUBIO_NOTES_SAME_RANGE;
}

/** the mean pitch of the last n hops, or 0 if one of them has no pitch, not
 * enough confidence in it, or another pitch than the last */
static smpl_t aubio_notes_steady_pitch(const aubio_notes_t *o, uint_t n,
                                       smpl_t confidence) {
  const uint_t end = o->pitches->length;
  const smpl_t last = o->pitches->data[end - 1];
  smpl_t sum = 0;
  uint_t i;
  if (!(last > 0))
    return 0;
  if (aubio_notes_is_mixed(o, last))
    n = MAX(n, o->mixed);
  for (i = end - n; i < end; i++) {
    const smpl_t pitch = o->pitches->data[i];
    if (!(pitch > 0) || !(o->confidences->data[i] >= confidence) ||
        ABS(pitch - last) > AUBIO_NOTES_STEADY_RANGE)
      return 0;
    sum += pitch;
  }
  return sum / (smpl_t)n;
}

/* MIDI velocities are 0..127, but 127 + level goes below 1 once the silence
 * threshold is under -126dB (aubio#357). A note-on needs a velocity of at
 * least 1: velocity 0 means note-off. */
static void aubio_notes_set_note_on(fvec_t *notes, smpl_t note, smpl_t level) {
  smpl_t velocity = 127 + FLOOR(level);
  notes->data[0] = note;
  notes->data[1] = velocity >= 1 ? MIN(127, velocity) : 1;
}

/** the level that tells whether the note that is on has ended or starts again, in
 * dB. That of the last hop goes up and down with the wave when the hop is shorter
 * than a period of the note, by more than 10 dB: then it is that of the last
 * period */
static smpl_t aubio_notes_level(const aubio_notes_t *o, smpl_t level) {
  const fvec_t *samples = o->low_samples;
  double period, sum = 0;
  uint_t n, j;
  if (o->curnote == 0)
    return level;
  period = o->samplerate / (double)aubio_miditofreq(o->curpitch);
  if (period <= o->hop_size)
    return level;
  n = (uint_t)MIN(period + .5, samples->length);
  for (j = samples->length - n; j < samples->length; j++) {
    const double x = samples->data[j];
    sum += x * x;
  }
  return sum > 0 ? (smpl_t)(10. * log10(sum / n)) : level;
}

/** end the note that is on, if any. Its sound does not count for the pitch of the
 * next one: in the pitch windows it would outlast a short gap, and the same note
 * would start again */
static void aubio_notes_end(aubio_notes_t *o, fvec_t *notes) {
  notes->data[2] = o->curnote;
  // that note is off now: do not send its note-off again
  o->curnote = 0;
  fvec_zeros(o->low_samples);
  aubio_pitch_reset(o->pitch);
}

/** end the note that is on, if any, and start the one of this pitch, if any */
static void aubio_notes_start(aubio_notes_t *o, smpl_t pitch, smpl_t level,
                              fvec_t *notes) {
  notes->data[2] = o->curnote;
  o->lastpitch = o->curnote != 0 ? o->curpitch : 0;
  o->curnote = aubio_notes_number(pitch);
  o->curpitch = pitch;
  if (o->curnote > 0)
    aubio_notes_set_note_on(notes, o->curnote, level);
  o->since = 0;
  o->isready = 0;
  /* the release is measured from the start of the note */
  o->last_onset_level = aubio_notes_level(o, level);
}

/** stop to wait for the note of an onset, if one is still to come, and keep whether
 * the pitch detection was sure of a pitch after it */
static void aubio_notes_end_onset(aubio_notes_t *o) {
  if (o->isready != 0 && o->is_steady)
    o->unsure +=
        ((o->is_sure ? 0. : 1.) - o->unsure) / AUBIO_NOTES_UNSURE_ONSETS;
  o->isready = 0;
  o->is_steady = 0;
  o->is_sure = 0;
}

/** how sure of a pitch the pitch detection has to be now, after an onset */
static smpl_t aubio_notes_confidence(const aubio_notes_t *o) {
  const double high = (double)AUBIO_NOTES_CONFIDENCE;
  double share = (o->unsure - AUBIO_NOTES_UNSURE_FROM) /
                 (AUBIO_NOTES_UNSURE_TO - AUBIO_NOTES_UNSURE_FROM);
  if ((double)o->isready * o->hop_size <
      AUBIO_NOTES_UNSURE_TIME * o->samplerate)
    return AUBIO_NOTES_CONFIDENCE;
  share = MAX(0., MIN(1., share));
  return (smpl_t)(high - share * (high - AUBIO_NOTES_CONFIDENCE_LOW));
}

/** whether the last note started less than the minimum interval ago. The onset
 * object keeps to it between onsets, but not every note has one */
static uint_t aubio_notes_is_too_soon(const aubio_notes_t *o) {
  return (double)o->since * o->hop_size < aubio_onset_get_minioi(o->onset);
}

void aubio_notes_do(aubio_notes_t *o, const fvec_t *input, fvec_t *notes) {
  smpl_t curlevel, level, pitch;
  uint_t onset, is_valid;
  fvec_zeros(notes);
  /* the pitch object can not take more than its window */
  if (input->length < o->hop_size || input->length > o->pitch_buf_size ||
      notes->length < 3) {
    AUBIO_ERR("notes: expected a block of %d to %d samples and an output of 3 "
              "values, got %d and %d\n",
              o->hop_size, o->pitch_buf_size, input->length, notes->length);
    return;
  }
  aubio_onset_do(o->onset, input, o->onset_output);
  onset = o->onset_output->data[0] != 0;
  if (o->since < UINT_MAX)
    o->since++;

  is_valid = aubio_pvoc_is_valid(input->data, input->length);
  aubio_notes_do_pitch(o, input, is_valid);

  curlevel = aubio_db_spl(input);
  if (curlevel < o->silence_threshold || !is_valid) {
    /* the note ends with the sound, whatever its level was, and an onset whose
     * note was still to come gives none. A block with a value that no sound has
     * is silence, as it is for the onset and the pitch */
    fvec_push(o->levels, o->silence_threshold);
    aubio_notes_end_onset(o);
    aubio_notes_end(o, notes);
    return;
  }
  level = aubio_notes_level(o, curlevel);
  fvec_push(o->levels, level);

  if (onset) {
    aubio_notes_end_onset(o);
    o->isready = 1;
    o->rise = 0;
    o->last_onset_level = level;
  } else if (o->curnote != 0 &&
             level < o->last_onset_level - o->release_drop_level) {
    aubio_notes_end(o, notes);
    return;
  } else if (o->isready) {
    o->isready++;
  }

  if (o->isready) {
    uint_t n = o->steady;
    o->rise = MAX(o->rise, level - fvec_min(o->levels));
    if (o->rise < AUBIO_NOTES_REPEAT_RISE && aubio_notes_is_back(o))
      n = o->back;
    if (o->isready >= o->steady) {
      if (aubio_notes_steady_pitch(o, o->steady, 0) > 0)
        o->is_steady = 1;
      if (aubio_notes_steady_pitch(o, o->steady, AUBIO_NOTES_CONFIDENCE) > 0)
        o->is_sure = 1;
    }
    pitch = o->isready >= o->steady && !aubio_notes_is_too_soon(o)
                ? aubio_notes_steady_pitch(o, n, aubio_notes_confidence(o))
                : 0;
    /* a swell or a slide of the note that is on is no new note */
    if (pitch > 0 && (o->curnote == 0 || aubio_notes_is_other(o, pitch) ||
                      o->rise >= AUBIO_NOTES_REPEAT_RISE)) {
      aubio_notes_end_onset(o);
      aubio_notes_start(o, pitch, curlevel, notes);
    } else if (o->isready >= o->wait) {
      aubio_notes_end_onset(o);
    }
  } else if (o->curnote != 0) {
    /* a change of pitch without an onset, as in a legato. A vibrato goes back
     * and forth between two pitches and stays at neither: the way back to the
     * note before takes longer */
    pitch = aubio_notes_steady_pitch(
        o, aubio_notes_is_back(o) ? o->back : o->change,
        AUBIO_NOTES_CONFIDENCE_CHANGE);
    if (pitch > 0 && aubio_notes_is_other(o, pitch) &&
        !aubio_notes_is_too_soon(o)) {
      aubio_notes_start(o, pitch, curlevel, notes);
    }
  }
}

void del_aubio_notes(aubio_notes_t *o) {
  if (!o)
    return;
  if (o->pitches)
    del_fvec(o->pitches);
  if (o->confidences)
    del_fvec(o->confidences);
  if (o->levels)
    del_fvec(o->levels);
  if (o->pitch_output)
    del_fvec(o->pitch_output);
  if (o->pitch)
    del_aubio_pitch(o->pitch);
  if (o->low_pitch)
    del_aubio_pitchyinfft(o->low_pitch);
  if (o->low_samples)
    del_fvec(o->low_samples);
  if (o->onset_output)
    del_fvec(o->onset_output);
  if (o->onset)
    del_aubio_onset(o->onset);
  AUBIO_FREE(o);
}
