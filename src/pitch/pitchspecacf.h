/*
  Copyright (C) 2013 Paul Brossier <piem@aubio.org>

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

  Pitch detection using spectral auto correlation

  This algorithm implements pitch detection by computing the autocorrelation
  function as the cosine transform of the spectral magnitudes to the power 1.5,
  divided by the autocorrelation of the window. The period is the lag of the
  first peak that is at least 0.85 times as high as the highest one.

  The longest period it finds is 9/16 of the buffer: with 2048 samples at
  44100 Hz, notes down to about 39 Hz.

  Anssi Klapuri. Qualitative and quantitative aspects in the design of
  periodicity esti- mation algorithms. In Proceedings of the European Signal
  Processing Conference (EUSIPCO), 2000.

  Paul Boersma. Accurate short-term analysis of the fundamental frequency and
  the harmonics-to-noise ratio of a sampled sound. In Proceedings of the
  Institute of Phonetic Sciences 17, University of Amsterdam, 1993.

  Paul Brossier, [Automatic annotation of musical audio for interactive
  systems](http://aubio.org/phd/), Chapter 3, Pitch Analysis, Autocorrelation,
  pp. 75-77, PhD thesis, Centre for Digital music, Queen Mary University of
  London, London, UK, 2006.

  \example pitch/test-pitchspecacf.c

*/

#ifndef AUBIO_PITCHSPECACF_H
#define AUBIO_PITCHSPECACF_H

#ifdef __cplusplus
extern "C" {
#endif

/** pitch detection object */
typedef struct _aubio_pitchspecacf_t aubio_pitchspecacf_t;

/** execute pitch detection on an input buffer

  \param o pitch detection object as returned by new_aubio_pitchspecacf
  \param samples_in input signal vector (length as specified at creation time).
  Another length is refused: \p cands_out and the confidence are 0
  \param cands_out pitch period, in samples, or 0 if none was found

*/
void aubio_pitchspecacf_do(aubio_pitchspecacf_t *o, const fvec_t *samples_in,
                           fvec_t *cands_out);
/** creation of the pitch detection object

  \param buf_size size of the input buffer to analyze, at least 2:
  new_aubio_fft() must accept twice this size. No pitch is found in fewer than 8
  samples.

  \return a new object, or NULL if \p buf_size is refused or memory can't be
  allocated

*/
aubio_pitchspecacf_t *new_aubio_pitchspecacf(uint_t buf_size);
/** forget the input so far

  \param o pitch detection object as returned by new_aubio_pitchspecacf()

  Then the object gives what a new one with the same settings gives. The
  settings stay, and no memory is allocated.

*/
void aubio_pitchspecacf_reset(aubio_pitchspecacf_t *o);

/** deletion of the pitch detection object

  \param o pitch detection object as returned by new_aubio_pitchspecacf()

*/
void del_aubio_pitchspecacf(aubio_pitchspecacf_t *o);

/** get tolerance parameter for `specacf` pitch detection object

  \param o pitch detection object

  \return tolerance parameter [default 0.5]

*/
smpl_t aubio_pitchspecacf_get_tolerance(const aubio_pitchspecacf_t *o);

/** set tolerance parameter for `specacf` pitch detection object

  \param o pitch detection object
  \param tol how much noise a sound may have and still get a pitch, from 0 (only
  clear notes) to 1 (any sound) [default 0.5]

  \return `1` on error, `0` on success

  The output is 0 unless the confidence is over 0.6 * (1 - \p tol).

*/
uint_t aubio_pitchspecacf_set_tolerance(aubio_pitchspecacf_t *o, smpl_t tol);

/** get current confidence for `specacf` pitch detection object

  \param o pitch detection object
  \return height of the autocorrelation peak at the period found, in [0, 1]. Near
  1 for a steady note, a little less when the buffer holds fewer than three of
  its periods, lower the stronger the noise is, 0 when no period was found. The
  tolerance doesn't change it

*/
smpl_t aubio_pitchspecacf_get_confidence(const aubio_pitchspecacf_t *o);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_PITCHSPECACF_H */
