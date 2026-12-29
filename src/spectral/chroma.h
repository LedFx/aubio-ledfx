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

  Chroma: the energy of a spectrum folded onto the 12 pitch classes

  Each bin of a magnitude spectrum between \c fmin and \c fmax adds its
  power to the two nearest pitch classes, weighted by a triangle one
  semitone wide on each side of every equal-tempered pitch (tuned to
  \c A4 = 440 Hz by default). The 12 sums are then divided by the largest,
  so the strongest pitch class reads 1, as librosa.feature.chroma_stft does
  with its default norm. A frame with no energy in the range reads 0.

  Index 0 is C, 1 C#, ..., 9 A, 11 B.

  The weights are computed once, so a frame costs two multiply-adds per bin
  in the range (about 125 bins for 80 Hz to 1 kHz with a 4096-point window
  at 30 kHz). A window of 4096 points or more at 30 to 48 kHz separates the
  semitones down to about 100 Hz; below that the classes blur.

  The range was chosen on 12 one-minute excerpts of RWC Popular (P001 to
  P012) and then scored on 28 others (P013 to P040): the nearest major or
  minor triad to the chroma smoothed over about half a second matched the
  annotated chords (mir_eval majmin) 42 % of the time, against 36 % for
  55 Hz to 2 kHz, 40 % for librosa's chroma_stft and 49 % for its
  chroma_cqt through the same matcher (2026-12-18).

  \example spectral/test-chroma.c

*/

#ifndef AUBIO_CHROMA_H
#define AUBIO_CHROMA_H

#ifdef __cplusplus
extern "C" {
#endif

/** chroma object */
typedef struct _aubio_chroma_t aubio_chroma_t;

/** create a chroma object

  \param buf_size size of the FFT window of the spectra it will be given
  \param samplerate sampling rate of the signal

  \return a new object, or NULL if a parameter is not valid

  The range defaults to 80 Hz to 1000 Hz, or to samplerate / 2 if that is
  lower.

*/
aubio_chroma_t *new_aubio_chroma(uint_t buf_size, uint_t samplerate);

/** compute the chroma of one spectral frame

  \param o object, as returned by new_aubio_chroma()
  \param fftgrain input spectrum, of \p buf_size / 2 + 1 bins
  \param out output chroma, 12 values in [0, 1]

*/
void aubio_chroma_do(aubio_chroma_t *o, const cvec_t *fftgrain, fvec_t *out);

/** set the frequency range

  \param o object, as returned by new_aubio_chroma()
  \param fmin lowest frequency, in Hz, greater than 0
  \param fmax highest frequency, in Hz, above \p fmin and at most the
  Nyquist frequency

  \return 0 on success, non-zero if the range is not valid

*/
uint_t aubio_chroma_set_range(aubio_chroma_t *o, smpl_t fmin, smpl_t fmax);

/** get the lowest frequency of the range, in Hz

  \param o object, as returned by new_aubio_chroma()

*/
smpl_t aubio_chroma_get_fmin(const aubio_chroma_t *o);

/** get the highest frequency of the range, in Hz

  \param o object, as returned by new_aubio_chroma()

*/
smpl_t aubio_chroma_get_fmax(const aubio_chroma_t *o);

/** set the tuning: the frequency of A4

  \param o object, as returned by new_aubio_chroma()
  \param a4 frequency of A4 in Hz, between 400 and 480 (default 440)

  \return 0 on success, non-zero if \p a4 is out of range

*/
uint_t aubio_chroma_set_tuning(aubio_chroma_t *o, smpl_t a4);

/** get the frequency of A4, in Hz

  \param o object, as returned by new_aubio_chroma()

*/
smpl_t aubio_chroma_get_tuning(const aubio_chroma_t *o);

/** delete a chroma object

  \param o object, as returned by new_aubio_chroma()

*/
void del_aubio_chroma(aubio_chroma_t *o);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_CHROMA_H */
