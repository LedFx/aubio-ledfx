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

/** \file

  Song sections from aubio's live beats: buildup, drop, breakdown or other

  At every beat a tempo object reports, this object classifies the beat as
  one of four sections of electronic dance music:

  - 0, other: intro, verse, outro, anything else
  - 1, buildup: the rise before a drop
  - 2, drop: the full-energy part after a buildup
  - 3, breakdown: the quiet part, usually without the kick

  It reads the hop's samples itself, for a magnitude spectrum, the levels
  of 9 bands (20 Hz to 15 kHz), the spectral centroid and flatness, and the
  kick, snare and hi-hat onsets of ::aubio_drums_t (the snare's without its
  test for steady noise, as in training). Over each beat it takes the means
  of those, the kick's pulse against the beat and how many hits fell on and
  off it. Each of the 21 series is then followed over the last
  beats, as level-invariant changes (144 numbers a beat, with the tempo), so
  the same music reads the same at any volume.

  The classifier is the average of eight GRU networks of 64 units, trained
  on 553 EDM tracks of Raveform with their section labels, each track both
  from its start and after the end of another track, as a live stream runs
  one track into the next, and on the labels an offline teacher gave those
  tracks and 13,231 unlabelled electronic ones (sections_model.h says how).
  Its class probabilities are smoothed over the beats (half from the last
  beat, half from this one), and the section is the most probable class. A
  separate GRU of 32 units gives the riser.

  Silence says nothing about the music: hops below a threshold (-70 dB,
  aubio_sections_set_silence()) are left out, so silence or a quiet lead-in
  before a track, or a pause between two, leaves the outputs as the music
  before it left them. The first beat after a reset or after a second of
  silence is only part of a beat, and is not analysed. A hop with a sample
  that is not finite, or beyond 1e10 in size, is read as silence too.

  Outputs, updated on each beat and held between them:

  - the four class probabilities, which sum to 1;
  - the intensity, the probabilities weighted 0.4 (other), 0.6 (buildup),
    1 (drop) and 0 (breakdown), from 0 to 1;
  - a breakdown flag, which comes on once the intensity has stayed low for
    a few beats and goes off when it rises again;
  - a drop start, set on the hop of the beat a drop is first reported after
    at least 16 beats without one and with at least 4 beats of buildup or
    breakdown in the 32 beats before it;
  - the riser, from 0 to 1: trained to ramp up over the 32 beats before a
    drop start, smoothed as the probabilities and scaled so that 0.5 is its
    operating point (at most about 0.2 false alarms a minute).

  Everything is causal: nothing looks ahead. A section change is reported
  on a later beat than the one it happened on. This model (2026-12-21) on
  63 Raveform tracks held out from training and tuning, from their start
  and after 120 s of another track: a drop start was reported a median of
  1.1 s after the annotated one (in 90 % of the cases within 2.2 and
  2.5 s); 74 and 70 % of the drop starts it reported were real ones and it
  found 74 and 76 % of them; 78 and 81 % of the beats were given the
  annotated section. The riser passed 0.5 before 43 and 46 % of the drops,
  a median of 21 and 24 beats ahead, with 0.14 and 0.19 false alarms a
  minute.

  It runs on the beats of aubio's own live beat tracker, not on annotated
  beats: give aubio_sections_do() the ::aubio_tempo_t that has just
  processed the same hop. Make that one with the method "specflux", also beside
  another tempo object: the model was trained on its beats, those of "default"
  at the time. From the start of the 63 tracks, F of the drop starts is 0.75
  with it, 0.71 with "default" and 0.70 with "beatnn"; after another track it is
  about the same with all three. The beats that a tempo object only assumes in
  silence, see aubio_tempo_set_hold_s(), aren't counted. It only reads that object,
  so the tempo object's own output is the same with or without this one. When
  the tempo object reports its beats early, with
  aubio_tempo_set_phase_advance_s(), each beat is analysed that much later,
  on the hop of the beat itself, as in training. The delay and the advance can
  change at any time, and another tempo object can take over: that by itself is
  no beat.

  \example tempo/test-sections.c

*/

#ifndef AUBIO_SECTIONS_H
#define AUBIO_SECTIONS_H

#ifdef __cplusplus
extern "C" {
#endif

/** song section object */
typedef struct _aubio_sections_t aubio_sections_t;

/** the number of values aubio_sections_do() writes */
#define AUBIO_SECTIONS_NOUT 8

/** the number of features a beat, see aubio_sections_get_features() */
#define AUBIO_SECTIONS_NFEAT 144

/** what aubio_sections_get_provisional_drop_start() reports on a hop */
typedef enum {
  aubio_sections_provisional_none = 0,  /**< nothing on this hop */
  aubio_sections_provisional_started,   /**< a drop may just have started */
  aubio_sections_provisional_confirmed, /**< the drop start of this hop
                                          confirms the last one */
  aubio_sections_provisional_withdrawn  /**< no drop start came for the last
                                          one */
} aubio_sections_provisional_t;

/** create a song section object

  \param buf_size size of the FFT window it computes on each hop, a power
  of two, 32 or more: 1024 at 30 kHz (34 ms) is what it was trained on; at
  44.1 kHz with a hop of 512, 1024 and 2048 both scored within 0.01 of it. A
  window more than twice as long or as short (outside 17 to 68 ms) still works
  but reads the music differently, and is warned about: 4096 points at
  30 kHz missed a breakdown that 1024 points found
  \param hop_size number of samples given to each aubio_sections_do(), the
  same as the tempo object's, from 1 to \p buf_size
  \param samplerate sampling rate of the signal, the same as the tempo
  object's, 8000 or more

  \return a new object, or NULL if a parameter is not valid

*/
aubio_sections_t *new_aubio_sections(uint_t buf_size, uint_t hop_size,
                                     uint_t samplerate);

/** analyse one hop

  \param o object, as returned by new_aubio_sections()
  \param input new samples, \p hop_size of them
  \param tempo the tempo object that has just processed the same samples
  with aubio_tempo_do(); only its getters are called
  \param out output of ::AUBIO_SECTIONS_NOUT values: the probabilities of
  other, buildup, drop and breakdown, the intensity, the breakdown flag
  (0 or 1), the drop start (1 on the hop where a drop starts, 0
  otherwise) and the riser (0 to 1, see aubio_sections_get_riser())

*/
void aubio_sections_do(aubio_sections_t *o, const fvec_t *input,
                       aubio_tempo_t *tempo, fvec_t *out);

/** get the current section

  \param o object, as returned by new_aubio_sections()

  \return 0 (other), 1 (buildup), 2 (drop) or 3 (breakdown): the most
  probable class at the last beat, 0 before the first beat

*/
uint_t aubio_sections_get_section(const aubio_sections_t *o);

/** get the intensity

  \param o object, as returned by new_aubio_sections()

  \return the class probabilities weighted 0.4, 0.6, 1 and 0, from 0
  (breakdown) to 1 (drop); 0.4 before the first beat

*/
smpl_t aubio_sections_get_intensity(const aubio_sections_t *o);

/** get the breakdown flag

  \param o object, as returned by new_aubio_sections()

  \return 1 while in a breakdown, 0 otherwise

*/
uint_t aubio_sections_get_breakdown(const aubio_sections_t *o);

/** get the riser

  \param o object, as returned by new_aubio_sections()

  \return the tension before a drop, from 0 to 1: it rises over the beats
  before a drop is expected and passes 0.5 when one is likely within the
  next 32 beats; 0 before the first beat

*/
smpl_t aubio_sections_get_riser(const aubio_sections_t *o);

/** get the number of beats analysed since creation or the last reset

  \param o object, as returned by new_aubio_sections()

*/
uint_t aubio_sections_get_beats(const aubio_sections_t *o);

/** set the silence threshold

  A hop quieter than this (aubio_db_spl() of its samples) is silence: it is
  left out of the analysis, and silence longer than a second makes the next
  beat start afresh, as after aubio_sections_reset() but without forgetting
  the music before it. Silence before a track or between two then leaves the
  outputs as the music before it left them.

  \param o object, as returned by new_aubio_sections()
  \param silence threshold in dB, at most 0; -70 by default

  \return 0 if successful, non-zero otherwise

*/
uint_t aubio_sections_set_silence(aubio_sections_t *o, smpl_t silence);

/** get the silence threshold

  \param o object, as returned by new_aubio_sections()

  \return the threshold in dB, see aubio_sections_set_silence()

*/
smpl_t aubio_sections_get_silence(const aubio_sections_t *o);

/** forget the past, to start on a new song

  \param o object, as returned by new_aubio_sections()

*/
void aubio_sections_reset(aubio_sections_t *o);

/** get the features of the last beat

  These are what the classifier was given: the export script that made its
  weights checks them, and they can train another one.

  \param o object, as returned by new_aubio_sections()
  \param features output of ::AUBIO_SECTIONS_NFEAT values, all 0 before
  the first beat

*/
void aubio_sections_get_features(const aubio_sections_t *o, fvec_t *features);

/** classify one beat from its features

  This runs the classifier and the smoothing that aubio_sections_do() runs
  at each beat, on features given instead of measured; it is how the
  weights are checked against the model they were exported from.

  \param o object, as returned by new_aubio_sections()
  \param features ::AUBIO_SECTIONS_NFEAT features of one beat
  \param out output of ::AUBIO_SECTIONS_NOUT values, as aubio_sections_do()

*/
void aubio_sections_do_features(aubio_sections_t *o, const fvec_t *features,
                                fvec_t *out);

/** listen for provisional drop starts

  A drop start is reported on a beat, a second or so into the drop, once the
  music sounds like one. With this on, every hop is also heard for the low
  end coming back while a drop could follow, and
  aubio_sections_get_provisional_drop_start() reports it at once: an early
  signal that may be wrong, and that the drop start confirms or not. The
  other outputs are the same with and without it.

  It hears the last 4 seconds, so it reports nothing in the first ones after
  it is turned on, nor after aubio_sections_reset(), until the sections allow
  a drop start.

  \param o object, as returned by new_aubio_sections()
  \param enable 1 to listen, 0 not to (the default): then it costs nothing

  \return 0 if successful, non-zero otherwise

*/
uint_t aubio_sections_set_provisional(aubio_sections_t *o, uint_t enable);

/** whether it listens for provisional drop starts

  \param o object, as returned by new_aubio_sections()

  \return 1 if it does, see aubio_sections_set_provisional(), 0 otherwise

*/
uint_t aubio_sections_get_provisional(const aubio_sections_t *o);

/** get the provisional drop start of the last hop

  Read it after each aubio_sections_do(). Each state is reported on one hop
  only. After ::aubio_sections_provisional_started comes exactly one of

  - ::aubio_sections_provisional_confirmed, on the hop of the drop start
    (the output of aubio_sections_do()) that confirms it;
  - ::aubio_sections_provisional_withdrawn, after 6 beats without a drop
    start; or once the time of 8 beats has passed since the provisional one, if
    the beats stop or slow down; or once the input has been silent for a second;

  unless aubio_sections_reset() or aubio_sections_set_provisional() makes it
  forget. So an effect can start on the first, carry on with the second and
  be taken back on the third. A drop start can also come without a
  provisional one before it: more than half of them do, so follow both. The
  next provisional one comes at least 16 beats later.

  On the 63 Raveform tracks held out from training and tuning, from their
  start and after 120 s of another track, 79 and 80 % of the provisional
  ones were of a real drop, and 40 % of the drops had one, a median of 0.05 s
  after the annotated start (90 % within 0.09 s), with 0.04 false ones a
  minute; the drop start that confirms one came a median of 0.9 s later. 82
  and 83 % were confirmed, and 92 and 91 % of those were of a real drop,
  against 14 and 23 % of those withdrawn.

  \param o object, as returned by new_aubio_sections()

  \return a value of ::aubio_sections_provisional_t

*/
uint_t aubio_sections_get_provisional_drop_start(const aubio_sections_t *o);

/** get the probability behind the provisional drop start

  From 0 to 1, for the last hop: 0 where a drop start could not follow, or
  when it does not listen. A provisional drop start is reported at 0.905; a
  caller that wants fewer or more of them can compare it with another level.

  \param o object, as returned by new_aubio_sections()

*/
smpl_t aubio_sections_get_provisional_probability(const aubio_sections_t *o);

/** delete a song section object

  \param o object, as returned by new_aubio_sections()

*/
void del_aubio_sections(aubio_sections_t *o);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_SECTIONS_H */
