/*
  Copyright (C) 2007-2013 Paul Brossier <piem@aubio.org>
                      and Amaury Hazan <ahazan@iua.upf.edu>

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

  Filterbank object coefficients initialization

  Functions to create set the ::aubio_filterbank_t coefficients to
    - ::aubio_filterbank_set_triangle_bands: overlapping triangular bands,
    - ::aubio_filterbank_set_mel_coeffs_slaney: Mel frequency bands,
    - ::aubio_filterbank_set_mel_coeffs: bands in Slaney's mel scale,
    - ::aubio_filterbank_set_mel_coeffs_htk: bands in the HTK mel scale.

  \example spectral/test-filterbank_mel.c

*/

#ifndef AUBIO_FILTERBANK_MEL_H
#define AUBIO_FILTERBANK_MEL_H

#ifdef __cplusplus
extern "C" {
#endif

/** filterbank initialization with triangular and overlapping bands

  \param fb filterbank object
  \param freqs arbitrary array of boundary frequencies
  \param samplerate audio sampling rate

  This function computes the coefficients of the filterbank based on the
  boundaries found in freqs, in Hz, and using triangular overlapping bands.

  Filter `i` rises linearly from 0 at `freqs[i]` to its peak at
  `freqs[i+1]`, falls back to 0 at `freqs[i+2]`, and is 0 at every other
  bin, as in librosa.filters.mel. A band so narrow that no FFT bin falls
  inside it stays empty. The peak is 1, or `2 / (freqs[i+2] - freqs[i])` when
  the filterbank norm is set (see aubio_filterbank_set_norm()).

  `freqs` holds `n_filters + 2` values. With fewer, the last filters are set
  to 0, and with more, the extra bands are not used; both log a warning. So do
  frequencies above `samplerate / 2` by more than rounding: the spectrum has no
  bins there.

  \return 0 on success, non-zero if a frequency is below 0, NaN, infinite or
  lower than the one before it, or if samplerate isn't a finite number above 0:
  then the filters stay as they were

*/
uint_t aubio_filterbank_set_triangle_bands(aubio_filterbank_t *fb,
                                           const fvec_t *freqs,
                                           smpl_t samplerate);

/** filterbank initialization for Mel filters using Slaney's coefficients

  \param fb filterbank object
  \param samplerate audio sampling rate, in Hz

  The filter coefficients are built to match exactly Malcolm Slaney's Auditory
  Toolbox implementation (see file mfcc.m). The number of filters should be 40.

  The band edges use the toolbox's rounded constants (133.3333 Hz,
  66.66666666 Hz and a log step of 1.0711703, starting from the last linear
  edge at 933.33 Hz), so the log-spaced edges sit up to 0.024% below those of
  librosa.filters.mel(htk=False, fmin=133.33, fmax=6855.49), which reaches
  1000 Hz exactly, and coefficients differ from it by up to 0.55% of a
  filter's peak. They are kept as they are to stay identical to the toolbox.

  References
  ----------

  Malcolm Slaney, *Auditory Toolbox Version 2, Technical Report #1998-010*
  https://engineering.purdue.edu/~malcolm/interval/1998-010/

*/
uint_t aubio_filterbank_set_mel_coeffs_slaney(aubio_filterbank_t *fb,
                                              smpl_t samplerate);

/** Mel filterbank initialization

  \param fb filterbank object
  \param samplerate audio sampling rate
  \param fmin start frequency, in Hz
  \param fmax end frequency, in Hz

  The filterbank will be initialized with bands linearly spaced in the mel
  scale, from `fmin` to `fmax`.

  `fmin` and `fmax` are 0 or more, an `fmax` of 0 means `samplerate / 2`, and
  `fmin` must be below `fmax`: otherwise an error is logged, non-zero is
  returned and the filters are left as they were. Band edges above
  `samplerate / 2` are moved down to it.

  References
  ----------

  Malcolm Slaney, *Auditory Toolbox Version 2, Technical Report #1998-010*
  https://engineering.purdue.edu/~malcolm/interval/1998-010/

*/
uint_t aubio_filterbank_set_mel_coeffs(aubio_filterbank_t *fb,
                                       smpl_t samplerate, smpl_t fmin,
                                       smpl_t fmax);

/** Mel filterbank initialization

  \param fb filterbank object
  \param samplerate audio sampling rate
  \param fmin start frequency, in Hz
  \param fmax end frequency, in Hz

  The bank of filters will be initalized to to cover linearly spaced bands in
  the Htk mel scale, from `fmin` to `fmax`.

  `fmin` and `fmax` are 0 or more, an `fmax` of 0 means `samplerate / 2`, and
  `fmin` must be below `fmax`: otherwise an error is logged, non-zero is
  returned and the filters are left as they were. Band edges above
  `samplerate / 2` are moved down to it.

  References
  ----------

  Douglas O'Shaughnessy (1987). *Speech communication: human and machine*.
  Addison-Wesley. p. 150. ISBN 978-0-201-16520-3.

  HTK Speech Recognition Toolkit: http://htk.eng.cam.ac.uk/

*/
uint_t aubio_filterbank_set_mel_coeffs_htk(aubio_filterbank_t *fb,
                                           smpl_t samplerate, smpl_t fmin,
                                           smpl_t fmax);

/** frequencies evenly spaced on the mel scale, as librosa.mel_frequencies

  \param freqs filled with frequencies in Hz, from `fmin` to `fmax`, with the
  same step in mel from each to the next. With one value, it is `fmin`
  \param fmin the first frequency, in Hz
  \param fmax the last frequency, in Hz
  \param htk 0 for the scale of aubio_filterbank_set_mel_coeffs(), any other
  value for that of aubio_filterbank_set_mel_coeffs_htk()

  \return 0 on success, non-zero if `fmin` or `fmax` is below 0, NaN or
  infinite, or `fmin` isn't below `fmax`: then freqs stays as it was

  Unlike for those two, `fmax` = 0 doesn't stand for `samplerate / 2` here.

  With `n_filters + 2` values, these are the edges and centres of the bands that
  the two functions make from the same `fmin` and `fmax`, as long as they are up
  to `samplerate / 2`: filter `i` begins at `freqs[i]`, has its peak at
  `freqs[i + 1]` and ends at `freqs[i + 2]`. The first and the last value can
  differ from `fmin` and `fmax` by rounding, so the last one can be a little
  above `samplerate / 2`, where the two functions cut it.

*/
uint_t aubio_mel_frequencies(fvec_t *freqs, smpl_t fmin, smpl_t fmax,
                             uint_t htk);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_FILTERBANK_MEL_H */
