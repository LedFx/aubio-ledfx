/*
  Copyright (C) 2003-2015 Matthew Davies and Paul Brossier <piem@aubio.org>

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

  Beat tracking using a context dependant model

  This file implements the causal beat tracking algorithm designed by Matthew
  Davies and described in the following articles:

  Matthew E. P. Davies and Mark D. Plumbley. Causal tempo tracking of audio.
  In Proceedings of the International Symposium on Music Information Retrieval
  (ISMIR), pages 164­169, Barcelona, Spain, 2004.

  Matthew E. P. Davies, Paul Brossier, and Mark D. Plumbley. Beat tracking
  towards automatic musical accompaniment. In Proceedings of the Audio
  Engineering Society 118th Convention, Barcelona, Spain, May 2005.

  \example tempo/test-beattracking.c

*/
#ifndef AUBIO_BEATTRACKING_H
#define AUBIO_BEATTRACKING_H

#ifdef __cplusplus
extern "C" {
#endif

/** beat tracking object */
typedef struct _aubio_beattracking_t aubio_beattracking_t;

/** create beat tracking object

  \param winlen length of the onset detection window
  \param hop_size number of audio samples between two values of the onset
  detection function [512]
  \param samplerate samplerate of the input signal

*/
aubio_beattracking_t *new_aubio_beattracking(uint_t winlen, uint_t hop_size,
                                             uint_t samplerate);

/** track the beat

  \param bt beat tracking object
  \param dfframes current input detection function frame, smoothed by
  adaptive median threshold, of \p winlen values: another length is refused,
  with an error in the log and no beats
  \param out stored detected beat locations: out[0] is 1 plus the number of
  beats that follow it, each a position in detection function frames after
  the last value of \p dfframes; out[0] is 0 when no beat can be predicted. Beats
  that don't fit in \p out are left out

*/
void aubio_beattracking_do(aubio_beattracking_t *bt, const fvec_t *dfframes,
                           fvec_t *out);

/** get current beat period in samples

  \param bt beat tracking object

  Returns the currently observed period, in samples, or 0 before the first
  estimate.

*/
smpl_t aubio_beattracking_get_period(const aubio_beattracking_t *bt);

/** get current beat period in seconds

  \param bt beat tracking object

  Returns the currently observed period, in seconds, or 0 before the first
  estimate.

*/
smpl_t aubio_beattracking_get_period_s(const aubio_beattracking_t *bt);

/** get current tempo in bpm

  \param bt beat tracking object

  Returns the currently observed tempo, in beats per minutes, or 0 before the
  first estimate.

*/
smpl_t aubio_beattracking_get_bpm(const aubio_beattracking_t *bt);

/** get current tempo confidence

  \param bt beat tracking object

  Returns the confidence with which the tempo has been observed, from 0 to 1:
  0 until the tracker has locked on a consistent period, even while
  aubio_beattracking_get_bpm() already gives a tempo.

*/
smpl_t aubio_beattracking_get_confidence(const aubio_beattracking_t *bt);

/** set the tempo prior

  The period is picked from a comb filterbank weighted by a Rayleigh
  distribution of the period, centred on 120 bpm by default. Centring it on
  the tempo range expected, such as 90 bpm for hip-hop or 170 bpm for drum
  and bass, keeps the tracker from reading those tempos at half or double
  speed.

  \param bt beat tracking object
  \param centre_bpm tempo the prior peaks at, in bpm. The period it gives
  must lie inside the filterbank: from 2 frames to a quarter of `winlen`
  less one
  \param width 1 for the Rayleigh distribution, smaller for a narrower
  prior, larger for a wider one, above 0

  \return `0` if successful, non-zero otherwise (the prior is unchanged)

  A new prior returns the tracker to its general model, which picks the
  period at the next step.

*/
uint_t aubio_beattracking_set_prior(aubio_beattracking_t *bt, smpl_t centre_bpm,
                                    smpl_t width);

/** get the centre of the tempo prior

  \param bt beat tracking object

  \return the tempo the prior peaks at, in bpm, 120 by default

*/
smpl_t aubio_beattracking_get_prior(const aubio_beattracking_t *bt);

/** get the width of the tempo prior

  \param bt beat tracking object

  \return the width of the prior, 1 by default

*/
smpl_t aubio_beattracking_get_prior_width(const aubio_beattracking_t *bt);

/** set whether the tracker responds fast to tempo changes

  With `fast` set, the tracker runs every sixth of `winlen` and weights the
  detection function by its age (half-Hann, from 0 for the oldest frame to 1
  for the newest) before its autocorrelation, and follows a tempo change
  about 2 s sooner. Without it, the default, it runs every quarter of
  `winlen` on the unweighted detection function. `fast` was the default in
  0.5.0 only: it places the beats on the off-beat more often (#121).

  The tracker expects aubio_beattracking_do() once per step: `winlen` / 6
  new detection function frames, or `winlen` / 4 without `fast`.

  \param bt beat tracking object
  \param fast 1 to respond fast, 0 for the default

  \return `0` if successful, non-zero otherwise

*/
uint_t aubio_beattracking_set_fast_response(aubio_beattracking_t *bt,
                                            uint_t fast);

/** get whether the tracker responds fast to tempo changes

  \param bt beat tracking object

  \return 1 if it does, 0 otherwise (the default)

*/
uint_t aubio_beattracking_get_fast_response(const aubio_beattracking_t *bt);

/** forget the input so far

  \param p beat tracking object

  Then the object gives what a new one with the same settings gives. The
  settings stay, and no memory is allocated.

*/
void aubio_beattracking_reset(aubio_beattracking_t *p);

/** delete beat tracking object

  \param p beat tracking object

*/
void del_aubio_beattracking(aubio_beattracking_t *p);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_BEATTRACKING_H */
