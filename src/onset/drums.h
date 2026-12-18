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

  Kick, snare and hi-hat onsets, from the flux of three bands

  Each class has its own band of a magnitude spectrum and its own onset
  function: the half-wave rectified increase of the log-compressed
  magnitudes, each bin against the largest of its three neighbours in the
  previous frame (as in SuperFlux), averaged over the band.

  - kick: 30 to 120 Hz
  - snare: the geometric mean of the 150 to 400 Hz (body) and 2 to 6 kHz
    (rattle) functions, each divided by its own recent mean, so it fires
    only when both move
  - hi-hat (and other cymbals): 8 to 15 kHz

  A class fires on the frame where its function rises through a threshold
  of \c delta plus \c alpha times its mean over the previous 0.4 s, at most
  once per 80 ms (50 ms for the hi-hat). Nothing looks ahead: a hit is
  reported on the frame that shows it.

  These are band onsets, not a drum transcription. On E-GMD's solo drum
  kits (6 excerpts of 30 s, 2026-12-18) the classes reached an onset
  F-measure of 0.77 (kick), 0.48 (snare: it also fires on toms, rim shots
  and loud kicks) and 0.82 (hi-hat and other cymbals) at +-50 ms, each
  reported 11 to 15 ms after the annotated hit. In mixed music a bassline
  moves the kick band too: in 77 four-to-the-floor tracks of Raveform, 84 %
  of the beats in the drops had a kick hit, but 43 % of all kick hits fell
  between the beats.

  \example onset/test-drums.c

*/

#ifndef AUBIO_DRUMS_H
#define AUBIO_DRUMS_H

#ifdef __cplusplus
extern "C" {
#endif

/** kick, snare and hi-hat onset object */
typedef struct _aubio_drums_t aubio_drums_t;

/** create a drum onset object

  \param buf_size size of the FFT window of the spectra it will be given
  (1024 at 30 kHz is what it was tuned on)
  \param hop_size number of samples between two consecutive spectra
  \param samplerate sampling rate of the signal

  \return a new object, or NULL if a parameter is not valid

*/
aubio_drums_t *new_aubio_drums (uint_t buf_size, uint_t hop_size,
    uint_t samplerate);

/** analyse one spectral frame

  \param o object, as returned by new_aubio_drums()
  \param fftgrain input spectrum, of \p buf_size / 2 + 1 bins
  \param out output of 6 values: for the kick, the snare and the hi-hat,
  the strength of a hit found on this frame (its onset function over its
  threshold, at least 1) or 0 when there is none, then the three onset
  functions, each over its recent mean (about 1 when nothing changes)

*/
void aubio_drums_do (aubio_drums_t *o, const cvec_t *fftgrain, fvec_t *out);

/** scale all three thresholds

  \param o object, as returned by new_aubio_drums()
  \param sensitivity factor on each class's \c alpha, between 0.25 and 4;
  above 1 fewer hits, below 1 more (default 1)

  \return 0 on success, non-zero if \p sensitivity is out of range

*/
uint_t aubio_drums_set_threshold (aubio_drums_t *o, smpl_t sensitivity);

/** get the threshold factor

  \param o object, as returned by new_aubio_drums()

*/
smpl_t aubio_drums_get_threshold (const aubio_drums_t *o);

/** forget the past: the means and the previous frame start again

  \param o object, as returned by new_aubio_drums()

*/
void aubio_drums_reset (aubio_drums_t *o);

/** delete a drum onset object

  \param o object, as returned by new_aubio_drums()

*/
void del_aubio_drums (aubio_drums_t *o);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_DRUMS_H */
