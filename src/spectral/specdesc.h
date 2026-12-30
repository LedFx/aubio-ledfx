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

  Spectral description functions

  All of the following spectral description functions take as arguments the FFT
  of a windowed signal (as created with aubio_pvoc). They output one smpl_t per
  buffer (stored in a vector of size [1]).

  \section specdesc Spectral description functions

  A list of the spectral description methods currently available follows.

  \subsection onsetdesc Onset detection functions

  These functions are designed to raise at notes attacks in music signals.

  \b \p energy : Energy based onset detection function

  This function calculates the local energy of the input spectral frame.

  \b \p hfc : High Frequency Content onset detection function

  This method computes the High Frequency Content (HFC) of the input spectral
  frame. The resulting function is efficient at detecting percussive onsets.

  Paul Masri. Computer modeling of Sound for Transformation and Synthesis of
  Musical Signal. PhD dissertation, University of Bristol, UK, 1996.

  \b \p complex : Complex Domain Method onset detection function

  Christopher Duxbury, Mike E. Davies, and Mark B. Sandler. Complex domain
  onset detection for musical signals. In Proceedings of the Digital Audio
  Effects Conference, DAFx-03, pages 90-93, London, UK, 2003.

  \b \p phase : Phase Based Method onset detection function

  Juan-Pablo Bello, Mike P. Davies, and Mark B. Sandler. Phase-based note onset
  detection for music signals. In Proceedings of the IEEE International
  Conference on Acoustics Speech and Signal Processing, pages 441­444,
  Hong-Kong, 2003.

  \b \p wphase : Weighted Phase Deviation onset detection function

  How far the phase of each bin is from the one that the last two frames
  predict, from 0 to pi, times the norm of the bin, averaged over the bins. Bins
  under a thousandth of the recent peak count as 0. It goes up and down with the
  input level.

  S. Dixon. Onset detection revisited. In Proceedings of the 9th International
  Conference on Digital Audio Ef- fects (DAFx) , pages 133–137, 2006.

  http://www.eecs.qmul.ac.uk/~simond/pub/2006/dafx.pdf

  \b \p specdiff : Spectral difference method onset detection function

  Jonhatan Foote and Shingo Uchihashi. The beat spectrum: a new approach to
  rhythm analysis. In IEEE International Conference on Multimedia and Expo
  (ICME 2001), pages 881­884, Tokyo, Japan, August 2001.

  \b \p kl : Kullback-Liebler onset detection function

  Stephen Hainsworth and Malcom Macleod. Onset detection in music audio
  signals. In Proceedings of the International Computer Music Conference
  (ICMC), Singapore, 2003.

  \b \p mkl : Modified Kullback-Liebler onset detection function

  Paul Brossier, "Automatic annotation of musical audio for interactive
  systems", Chapter 2, Temporal segmentation, PhD thesis, Centre for Digital
  music, Queen Mary University of London, London, UK, 2006.

  \b \p specflux : Spectral Flux

  Simon Dixon, Onset Detection Revisited, in "Proceedings of the 9th
  International Conference on Digital Audio Effects" (DAFx-06), Montreal,
  Canada, 2006.

  \b \p superflux : Log-mel spectral flux with a maximum filter (SuperFlux)

  The power spectrum is mapped to 80 mel bands from 30 Hz to half the
  sampling rate (see aubio_specdesc_set_samplerate()), in dB. Each band is
  compared to the highest of itself and its two neighbours two frames back,
  and the positive differences are averaged. The maximum filter keeps the
  vibrato of sustained notes from being taken for onsets, and the dB scale
  makes the result independent of the input level. Ported from
  librosa.onset.onset_strength_multi (ISC licence), made causal.

  Sebastian Böck and Gerhard Widmer, Maximum filter vibrato suppression for
  onset detection, in "Proceedings of the 16th International Conference on
  Digital Audio Effects" (DAFx-13), Maynooth, Ireland, 2013.

  \subsection shapedesc Spectral shape descriptors

  The following descriptors are described in:

  Geoffroy Peeters, <i>A large set of audio features for sound description
  (similarity and classification) in the CUIDADO project</i>, CUIDADO I.S.T.
  Project Report 2004 (<a
  href="http://www.ircam.fr/anasyn/peeters/ARTICLES/Peeters_2003_cuidadoaudiofeatures.pdf">pdf</a>)

  \b \p centroid : Spectral centroid

  The spectral centroid represents the barycenter of the spectrum.

  \e Note: This function returns the result in bin. To get the spectral
  centroid in Hz, aubio_bintofreq() should be used.

  \b \p spread : Spectral spread

  The spectral spread is the variance of the spectral distribution around its
  centroid.

  See also <a href="http://en.wikipedia.org/wiki/Standard_deviation">Standard
  deviation</a> on Wikipedia.

  \b \p skewness : Spectral skewness

  Similarly, the skewness is computed from the third order moment of the
  spectrum. A positive skewness indicates a tail towards the frequencies above
  the centroid, a negative one a tail towards those below it.

  See also <a href="http://en.wikipedia.org/wiki/Skewness">Skewness</a> on
  Wikipedia.

  \b \p kurtosis : Spectral kurtosis

  The kurtosis is a measure of the flatness of the spectrum, computed from the
  fourth order moment.

  See also <a href="http://en.wikipedia.org/wiki/Kurtosis">Kurtosis</a> on
  Wikipedia.

  \b \p slope : Spectral slope

  The spectral slope represents decreasing rate of the spectral amplitude,
  computed using a linear regression. It is negative when the amplitude falls
  towards the high frequencies, and 0 for silence and for a spectrum of a
  single bin.

  \b \p decrease : Spectral decrease

  The spectral decrease is another representation of the decreasing rate,
  based on perceptual criteria. It is negative when the bins above the first
  are lower than the first, those near it counting most. It is 0 when the bins
  above the first have no energy, or too little to change the sum of all bins.

  \b \p rolloff : Spectral roll-off

  This function returns the index of the bin at which 95% of the spectrum
  energy is reached, from 0 to the last bin.

  \b \p flatness : Spectral flatness

  The geometric mean of the power spectrum over its arithmetic mean, from
  0 for a single tone to 1 for a flat spectrum (one frame of white noise reads
  about 0.56), as librosa.feature.spectral_flatness (every bin, power floored
  at 1e-10, so silence reads 1).
  Noise risers, cymbal washes and claps read high, held chords and bass
  low.

  \example spectral/test-specdesc.c

*/

#ifndef AUBIO_SPECDESC_H
#define AUBIO_SPECDESC_H

#ifdef __cplusplus
extern "C" {
#endif

/** spectral description structure */
typedef struct _aubio_specdesc_t aubio_specdesc_t;

/** execute spectral description function on a spectral frame

  Generic function to compute spectral description.

  \param o spectral description object as returned by new_aubio_specdesc()
  \param fftgrain input signal spectrum as computed by aubio_pvoc_do
  \param desc output vector (one sample long, to send to the peak picking)

  The methods that remember a spectrum (`complex`, `phase`, `wphase`,
  `specdiff`, `kl`, `mkl`, `specflux` and `superflux`) refuse one with more
  bins than they were made for: an error is logged, \p desc is 0 and \p o is as
  it was before the call.

*/
void aubio_specdesc_do(aubio_specdesc_t *o, const cvec_t *fftgrain,
                       fvec_t *desc);

/** creation of a spectral description object

  \param method spectral description method, not NULL
  \param buf_size length of the FFT that made the spectrum (the \p win_s of
  new_aubio_pvoc()), not its number of bins

  \return a new object, or NULL if \p method or \p buf_size is refused or memory
  can't be allocated

  The parameter \p method is a string that can be any of:

    - onset novelty functions: `complex`, `energy`, `hfc`, `kl`, `mkl`,
    `phase`, `specdiff`, `specflux`, `superflux`, `wphase`,

    - spectral descriptors: `centroid`, `decrease`, `flatness`, `kurtosis`,
    `rolloff`, `skewness`, `slope`, `spread`.

  `default` and `old_default` are `hfc`, and `complexdomain` is `complex`.

  \p buf_size must be a size new_aubio_fft() accepts. Only `superflux` checks it,
  and only refuses 0 and sizes over 2147483647.

  The spectrum given to aubio_specdesc_do() must have buf_size / 2 + 1 bins, as
  one made by new_cvec() with the same \p buf_size has. aubio_specdesc_do() says
  which other numbers of bins it refuses.

*/
aubio_specdesc_t *new_aubio_specdesc(const char_t *method, uint_t buf_size);

/** forget the input so far

  \param o spectral descriptor object as returned by new_aubio_specdesc()

  Then the object gives what a new one with the same settings gives. The
  settings stay, and no memory is allocated.

  `phase`, `wphase` and `specdiff` leave out the bins under a thousandth of the
  recent peak, which falls by half in about 700 frames. After a much louder sound
  a quiet one gives less, or 0, until then: call this between two songs.

*/
void aubio_specdesc_reset(aubio_specdesc_t *o);

/** deletion of a spectral descriptor

  \param o spectral descriptor object as returned by new_aubio_specdesc()

*/
void del_aubio_specdesc(aubio_specdesc_t *o);

/** set the sampling rate of the analysed signal

  \param o spectral descriptor object as returned by new_aubio_specdesc()
  \param samplerate sampling rate, in Hz, from 1 to 2147483647. `superflux`
  also needs more than 60, so that half of it is above its 30 Hz lowest band.

  \return 0 if successful, non-zero if \p samplerate is refused, which leaves
  the rate as it was

  Only `superflux` uses it, to place its mel bands; it is 44100 until set.
  aubio_onset_t sets it to its own sampling rate.

*/
uint_t aubio_specdesc_set_samplerate(aubio_specdesc_t *o, uint_t samplerate);

/** get the sampling rate set with aubio_specdesc_set_samplerate()

  \param o spectral descriptor object as returned by new_aubio_specdesc()

  \return sampling rate, in Hz

*/
uint_t aubio_specdesc_get_samplerate(const aubio_specdesc_t *o);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_SPECDESC_H */
