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
  kick, snare and hi-hat onsets of ::aubio_drums_t. Over each beat it takes
  the means of those, the kick's pulse against the beat and how many hits
  fell on and off it. Each of the 21 series is then followed over the last
  beats, as level-invariant changes (144 numbers a beat, with the tempo), so
  the same music reads the same at any volume.

  The classifier is the average of a small gradient-boosted tree ensemble
  (60 rounds of 7 leaves a class) and three GRU networks of 32 units,
  trained on 99 EDM tracks of Raveform with their section labels. Its class
  probabilities are smoothed over the beats (half from the last beat, half
  from this one), and the section is the most probable class.

  Outputs, updated on each beat and held between them:

  - the four class probabilities, which sum to 1;
  - the intensity, the probabilities weighted 0.4 (other), 0.6 (buildup),
    1 (drop) and 0 (breakdown), from 0 to 1;
  - a breakdown flag, which comes on once the intensity has stayed low for
    a few beats and goes off when it rises again;
  - a drop start, set on the hop of the beat a drop is first reported after
    at least 16 beats without one and with at least 4 beats of buildup or
    breakdown in the 32 beats before it.

  Everything is causal: nothing looks ahead. A section change is reported
  on a later beat than the one it happened on. On 105 Raveform tracks held
  out from training, a drop start was reported a median of 1.4 to 1.5 s
  after the annotated one (1.39 s on 42 tracks, 1.49 s on the other 63); on
  those 63, 63 % of the drop starts it reported were real ones and it found
  72 % of them, and 76 % of the beats were given the annotated section.

  It runs on the beats of aubio's own live beat tracker, not on annotated
  beats: give aubio_sections_do() the ::aubio_tempo_t that has just
  processed the same hop. It reads that object only through its getters, so
  the tempo object's own output is the same with or without this one. When
  the tempo object reports its beats early, with
  aubio_tempo_set_phase_advance_s(), each beat is analysed that much later,
  on the hop of the beat itself, as in training.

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
#define AUBIO_SECTIONS_NOUT 7

/** the number of features a beat, see aubio_sections_get_features() */
#define AUBIO_SECTIONS_NFEAT 144

/** create a song section object

  \param buf_size size of the FFT window it computes on each hop, a power
  of two: 1024 at 30 kHz (34 ms) is what it was trained on; at 44.1 kHz
  with a hop of 512, 1024 and 2048 both scored within 0.01 of it
  \param hop_size number of samples given to each aubio_sections_do(), the
  same as the tempo object's
  \param samplerate sampling rate of the signal, the same as the tempo
  object's

  \return a new object, or NULL if a parameter is not valid

*/
aubio_sections_t *new_aubio_sections (uint_t buf_size, uint_t hop_size,
    uint_t samplerate);

/** analyse one hop

  \param o object, as returned by new_aubio_sections()
  \param input new samples, \p hop_size of them
  \param tempo the tempo object that has just processed the same samples
  with aubio_tempo_do(); only its getters are called
  \param out output of ::AUBIO_SECTIONS_NOUT values: the probabilities of
  other, buildup, drop and breakdown, the intensity, the breakdown flag
  (0 or 1) and the drop start (1 on the hop where a drop starts, 0
  otherwise)

*/
void aubio_sections_do (aubio_sections_t *o, const fvec_t *input,
    aubio_tempo_t *tempo, fvec_t *out);

/** get the current section

  \param o object, as returned by new_aubio_sections()

  \return 0 (other), 1 (buildup), 2 (drop) or 3 (breakdown): the most
  probable class at the last beat, 0 before the first beat

*/
uint_t aubio_sections_get_section (const aubio_sections_t *o);

/** get the intensity

  \param o object, as returned by new_aubio_sections()

  \return the class probabilities weighted 0.4, 0.6, 1 and 0, from 0
  (breakdown) to 1 (drop); 0.4 before the first beat

*/
smpl_t aubio_sections_get_intensity (const aubio_sections_t *o);

/** get the breakdown flag

  \param o object, as returned by new_aubio_sections()

  \return 1 while in a breakdown, 0 otherwise

*/
uint_t aubio_sections_get_breakdown (const aubio_sections_t *o);

/** get the number of beats analysed since creation or the last reset

  \param o object, as returned by new_aubio_sections()

*/
uint_t aubio_sections_get_beats (const aubio_sections_t *o);

/** forget the past, to start on a new song

  \param o object, as returned by new_aubio_sections()

*/
void aubio_sections_reset (aubio_sections_t *o);

/** get the features of the last beat

  These are what the classifier was given: the export script that made its
  weights checks them, and they can train another one.

  \param o object, as returned by new_aubio_sections()
  \param features output of ::AUBIO_SECTIONS_NFEAT values, all 0 before
  the first beat

*/
void aubio_sections_get_features (const aubio_sections_t *o,
    fvec_t *features);

/** classify one beat from its features

  This runs the classifier and the smoothing that aubio_sections_do() runs
  at each beat, on features given instead of measured; it is how the
  weights are checked against the model they were exported from.

  \param o object, as returned by new_aubio_sections()
  \param features ::AUBIO_SECTIONS_NFEAT features of one beat
  \param out output of ::AUBIO_SECTIONS_NOUT values, as aubio_sections_do()

*/
void aubio_sections_do_features (aubio_sections_t *o,
    const fvec_t *features, fvec_t *out);

/** delete a song section object

  \param o object, as returned by new_aubio_sections()

*/
void del_aubio_sections (aubio_sections_t *o);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_SECTIONS_H */
