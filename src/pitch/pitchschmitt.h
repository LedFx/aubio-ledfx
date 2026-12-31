/*
  Copyright (C) 2003-2013 Paul Brossier <piem@aubio.org>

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

   Pitch detection using a Schmitt trigger

   A Schmitt trigger fires when the signal has risen above 0.4 times its highest
   point and then falls below 0.4 times its lowest. The distances from the shot
   that follows the highest point to the others are compared: the period is the
   shortest one after which the signal repeats nearly as well as after any.

   This file was derived from the tuneit project, written by Mario Lang to
   detect the fundamental frequency of a sound.

   See http://delysid.org/tuneit.html

   \example pitch/test-pitchschmitt.c

*/

#ifndef AUBIO_PITCHSCHMITT_H
#define AUBIO_PITCHSCHMITT_H

#ifdef __cplusplus
extern "C" {
#endif

/** pitch detection object */
typedef struct _aubio_pitchschmitt_t aubio_pitchschmitt_t;

/** execute pitch detection on an input buffer

  \param p pitch detection object as returned by new_aubio_pitchschmitt
  \param samples_in input signal vector (length as specified at creation time;
  a longer one is refused, with an error in the log)
  \param cands_out pitch period, in samples, or 0 if none was found or the input
  is refused

*/
void aubio_pitchschmitt_do(aubio_pitchschmitt_t *p, const fvec_t *samples_in,
                           fvec_t *cands_out);

/** creation of the pitch detection object

  \param buf_size size of the input buffer to analyze, from 1 to 2147483647. No
  pitch is found in fewer than 4 samples, nor a period of more than about 9/16
  of the buffer.

  \return a new object, or NULL if \p buf_size is refused or memory can't be
  allocated

*/
aubio_pitchschmitt_t *new_aubio_pitchschmitt(uint_t buf_size);

/** get the confidence of the last pitch

  \param o pitch detection object as returned by new_aubio_pitchschmitt()

  \return how well the sound repeats with this period, from 0 to 1: near 1
  for a steady note, 0 when no period was found. The tolerance doesn't change it

*/
smpl_t aubio_pitchschmitt_get_confidence(const aubio_pitchschmitt_t *o);

/** set how much noise a sound may have and still get a pitch

  \param o pitch detection object as returned by new_aubio_pitchschmitt()
  \param tol tolerance, from 0 (only clear notes) to 1 (any sound) [default 0.5]
  \return 0 on success, non-zero if tol is not a finite number

  The output is 0 unless the confidence is over 0.8 * (1 - \p tol).

*/
uint_t aubio_pitchschmitt_set_tolerance(aubio_pitchschmitt_t *o, smpl_t tol);

/** get the tolerance

  \param o pitch detection object as returned by new_aubio_pitchschmitt()

  \return the tolerance [default 0.5]

*/
smpl_t aubio_pitchschmitt_get_tolerance(const aubio_pitchschmitt_t *o);

/** forget the input so far

  \param p pitch detection object as returned by new_aubio_pitchschmitt

  Then the object gives what a new one with the same settings gives. The
  settings stay, and no memory is allocated.

*/
void aubio_pitchschmitt_reset(aubio_pitchschmitt_t *p);

/** deletion of the pitch detection object

  \param p pitch detection object as returned by new_aubio_pitchschmitt

*/
void del_aubio_pitchschmitt(aubio_pitchschmitt_t *p);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_PITCHSCHMITT_H */
