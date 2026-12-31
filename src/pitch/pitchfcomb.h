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

   Pitch detection using a fast harmonic comb filter

   This pitch extraction method takes the highest peaks of the spectrum, tries
   each as one of the first harmonics of the pitch, and keeps the comb of
   harmonics that fits the peaks best. So it also finds a pitch whose own peak is
   weak or missing.

   The lowest pitch it finds is 1.8 bins of the spectrum, and below 2.5 bins it
   is often wrong, as the harmonics are too close to tell apart: with 2048
   samples at 44100 Hz these are 39 and 54 Hz.

   This file was derived from the tuneit project, written by Mario Lang to
   detect the fundamental frequency of a sound.

   See http://delysid.org/tuneit.html

   \example pitch/test-pitchfcomb.c

*/

#ifndef AUBIO_PITCHFCOMB_H
#define AUBIO_PITCHFCOMB_H

#ifdef __cplusplus
extern "C" {
#endif

/** pitch detection object */
typedef struct _aubio_pitchfcomb_t aubio_pitchfcomb_t;

/** execute pitch detection on an input buffer

  \param p pitch detection object as returned by new_aubio_pitchfcomb
  \param input input signal window (length as specified at creation time). A
  shorter one replaces only the start of the last window. A longer one is
  refused: \p output and the confidence are 0
  \param output the pitch, in bins of a Fourier transform of \p buf_size, or 0
  if none was found

*/
void aubio_pitchfcomb_do(aubio_pitchfcomb_t *p, const fvec_t *input,
                         fvec_t *output);

/** creation of the pitch detection object

  \param buf_size size of the input buffer to analyze, a size new_aubio_fft()
  accepts
  \param hop_size not used

  \return a new object, or NULL if \p buf_size is refused or memory can't be
  allocated

*/
aubio_pitchfcomb_t *new_aubio_pitchfcomb(uint_t buf_size, uint_t hop_size);

/** get the confidence of the last pitch

  \param o pitch detection object as returned by new_aubio_pitchfcomb()

  \return how well the comb of harmonics fits, from 0 to 1: the share of
  the peaks that lie on it, by their magnitudes, less for its harmonics without a
  peak. Near 1 for a clear note, 0 in silence. The tolerance doesn't change it

*/
smpl_t aubio_pitchfcomb_get_confidence(const aubio_pitchfcomb_t *o);

/** set how much noise a sound may have and still get a pitch

  \param o pitch detection object as returned by new_aubio_pitchfcomb()
  \param tol tolerance, from 0 (only clear notes) to 1 (any sound) [default 0.5]
  \return 0 on success, non-zero if tol is not a finite number

  The output is 0 unless the confidence is over 0.6 * (1 - \p tol).

*/
uint_t aubio_pitchfcomb_set_tolerance(aubio_pitchfcomb_t *o, smpl_t tol);

/** get the tolerance

  \param o pitch detection object as returned by new_aubio_pitchfcomb()

  \return the tolerance [default 0.5]

*/
smpl_t aubio_pitchfcomb_get_tolerance(const aubio_pitchfcomb_t *o);

/** forget the input so far

  \param p pitch detection object as returned by new_aubio_pitchfcomb

  Then the object gives what a new one with the same settings gives. The
  settings stay, and no memory is allocated.

*/
void aubio_pitchfcomb_reset(aubio_pitchfcomb_t *p);

/** deletion of the pitch detection object

  \param p pitch detection object as returned by new_aubio_pitchfcomb

*/
void del_aubio_pitchfcomb(aubio_pitchfcomb_t *p);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_PITCHFCOMB_H */
