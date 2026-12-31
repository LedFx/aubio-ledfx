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

#ifndef AUBIO_PITCH_H
#define AUBIO_PITCH_H

#ifdef __cplusplus
extern "C" {
#endif

/** \file

  Pitch detection object

  This file creates the objects required for the computation of the selected
  pitch detection algorithm and output the results, in midi note or Hz.

  \section pitch Pitch detection methods

  A list of the pitch detection methods currently available follows.

  \b \p default : use the default method

  Currently, the default method is set to \p yinfft .

  \b \p schmitt : Schmitt trigger

  A Schmitt trigger, which fires once the signal has risen far and then fallen
  far, proposes periods: the distances between its shots. The one after which the
  signal repeats best is the period. See pitch/pitchschmitt.h.

  This file was derived from the tuneit project, written by Mario Lang to
  detect the fundamental frequency of a sound.

  See http://delysid.org/tuneit.html

  \b \p fcomb : a fast harmonic comb filter

  This pitch extraction method looks for the comb of harmonics that fits the
  highest peaks of the spectrum best. See pitch/pitchfcomb.h.

  This file was derived from the tuneit project, written by Mario Lang to
  detect the fundamental frequency of a sound.

  See http://delysid.org/tuneit.html

  \b \p mcomb : multiple-comb filter

  The loudest peaks of the spectrum are each tried as the first partials of a
  pitch, and the comb that most of the peaks fit is taken. Hum and rumble below
  some 200 Hz count less. The lowest pitch it finds is
  1.5 * samplerate / buf_size. See pitch/pitchmcomb.h.

  This method goes back to one by Juan P. Bello, described in:

  Juan-Pablo Bello. "Towards the Automated Analysis of Simple Polyphonic
  Music".  PhD thesis, Centre for Digital Music, Queen Mary University of
  London, London, UK, 2003.

  \b \p yin : YIN algorithm

  This algorithm was developed by A. de Cheveigne and H. Kawahara and
  published in:

  De Cheveigné, A., Kawahara, H. (2002) "YIN, a fundamental frequency
  estimator for speech and music", J. Acoust. Soc. Am. 111, 1917-1930.

  see http://recherche.ircam.fr/equipes/pcm/pub/people/cheveign.html

  \b \p yinfast : Yinfast algorithm

  This algorithm is equivalent to the YIN algorithm, but computed in the
  spectral domain for efficiency. See also `python/demos/demo_yin_compare.py`.

  \b \p yinfft : Yinfft algorithm

  This algorithm was derived from the YIN algorithm. In this implementation, a
  Fourier transform is used to compute a tapered square difference function,
  which allows spectral weighting. Because the difference function is tapered,
  the selection of the period is simplified.

  Paul Brossier, [Automatic annotation of musical audio for interactive
  systems](http://aubio.org/phd/), Chapter 3, Pitch Analysis, PhD thesis,
  Centre for Digital music, Queen Mary University of London, London, UK, 2006.

  \b \p specacf : spectral autocorrelation

  The period is read from the autocorrelation of the windowed buffer, computed
  through its spectrum. See pitch/pitchspecacf.h.

  \b \p pyinfft : probabilistic YIN on the yin function of yinfft

  The pYIN observation model and a hidden Markov model, decoded as the audio
  streams in, smooth the pitch track. See pitch/pitchpyinfft.h.

  Matthias Mauch and Simon Dixon, "pYIN: A fundamental frequency estimator
  using probabilistic threshold distributions", ICASSP 2014, pp. 659-663.

  \example pitch/test-pitch.c

*/

/** pitch detection object */
typedef struct _aubio_pitch_t aubio_pitch_t;

/** execute pitch detection on an input signal frame

  \param o pitch detection object as returned by new_aubio_pitch()
  \param in input signal of size [hop_size]
  \param out output pitch candidates of size [1]

  `mcomb` needs a block of hop_size samples: it refuses a shorter one, and
  looks for the pitch in the first hop_size samples of a longer one, but
  compares the level of the whole block with the silence threshold. The other
  methods refuse a block of more than buf_size samples. For a refused block an
  error is logged, \p out is 0 (no pitch) and \p o is as it was before the
  call, so the confidence stays that of the last block that was accepted.

  A block with a sample that is NaN, infinite or beyond 1e10 in magnitude is read
  as silence, as in aubio_pvoc_do(): \p out is 0, and the block counts as zeros in
  the window of the next ones.

*/
void aubio_pitch_do(aubio_pitch_t *o, const fvec_t *in, fvec_t *out);

/** change the tolerance: how far a sound may be from a clear note

  \param o pitch detection object as returned by new_aubio_pitch()
  \param tol tolerance, default 0.15 for yin and yinfast, 0.85 for yinfft (and
  `default`), 0.5 for specacf, fcomb and schmitt
  \return 0 on success, non-zero if tol is not a finite number

  `yin` and `yinfast` take the first dip of their difference function under
  \p tol, or else its lowest point, so they also give a pitch to a sound that
  has no clear period, such as noise. `yinfft` gives 0 (no pitch) unless the
  lowest point is under \p tol.

  `specacf` and `fcomb` give 0 unless their confidence is over
  0.6 * (1 - \p tol), and `schmitt` unless it is over 0.8 * (1 - \p tol). So 0 is
  strict, which refuses noise and also some unclear notes, and 1 refuses nothing.
  All values between suit them, also those that suit yin and yinfft.

  With `mcomb` and `pyinfft` the call does nothing, and returns 0. `pyinfft`
  decides by itself whether there is a pitch.

*/
uint_t aubio_pitch_set_tolerance(aubio_pitch_t *o, smpl_t tol);

/** get the tolerance

  \param o pitch detection object as returned by new_aubio_pitch()
  \return tolerance (default 0.15 for yin and yinfast, 0.85 for yinfft, 0.5 for
  specacf, fcomb and schmitt), or 1 with mcomb and pyinfft

*/
smpl_t aubio_pitch_get_tolerance(aubio_pitch_t *o);

/** forget the input so far, to start on another sound

  \param o pitch detection object as returned by new_aubio_pitch()

  Then the object gives what a new one with the same settings gives. The unit,
  the tolerance and the silence threshold stay. No memory is allocated.

*/
void aubio_pitch_reset(aubio_pitch_t *o);

/** deletion of the pitch detection object

  \param o pitch detection object as returned by new_aubio_pitch()

*/
void del_aubio_pitch(aubio_pitch_t *o);

/** creation of the pitch detection object

  \param method pitch detection algorithm, one of the names below
  \param buf_size size of the input buffer to analyze; which sizes are valid
  depends on the method, see below
  \param hop_size step size between two consecutive analysis instant, from 1
  to \p buf_size
  \param samplerate sampling rate of the signal, in Hz, from 1

  \return newly created ::aubio_pitch_t, or NULL: if an argument is refused, with
  the reason logged, or if memory can't be allocated

  No number may be over 2147483647. Each method accepts these values of
  \p buf_size:

    - `yin`: 2 or more
    - `schmitt`: 1 or more, see new_aubio_pitchschmitt()
    - `yinfast`, `fcomb`: a size new_aubio_fft() accepts
    - `yinfft` (or `default`): the same, and new_aubio_fft() must accept twice
    that size too
    - `specacf`: 2 or more, where new_aubio_fft() accepts twice that size
    - `mcomb`: a size new_aubio_fft() accepts, 30 or more, so 32 is the smallest
    power of two
    - `pyinfft`: an even size new_aubio_fft() accepts, long enough for the
    sampling rate

  For `pyinfft`, long enough means at least
  2 * (max(1, floor(samplerate / 4186.009)) + 2), and \p samplerate must be 66
  or more. The smallest power of two is 32 at 44100 Hz and 64 at 96000 Hz. It
  searches periods up to buf_size / 2 samples, so low notes need a longer
  buffer: at 44100 Hz, 4096 reaches its lowest, 32.7 Hz.

*/
aubio_pitch_t *new_aubio_pitch(const char_t *method, uint_t buf_size,
                               uint_t hop_size, uint_t samplerate);

/** set the output unit of the pitch detection object

  \param o pitch detection object as returned by new_aubio_pitch()
  \param mode set pitch units for output

  mode can be one of "Hz" (also "freq", "hertz", "Hertz", "f0" or "default"),
  "midi" (MIDI note number, with a fraction), "cent" (100 times the MIDI note
  number) or "bin" (position in an FFT of buf_size points, with a fraction).
  Defaults to "Hz". In every unit, 0 means no pitch.

  \return 0 if successful, non-zero otherwise: an unknown mode, or NULL, changes
  nothing

*/
uint_t aubio_pitch_set_unit(aubio_pitch_t *o, const char_t *mode);

/** get the output unit of the pitch detection object

  \param o pitch detection object as returned by new_aubio_pitch()

  \return "Hz", "midi", "cent" or "bin": "Hz" also when it was set by one of its
  other names

*/
const char_t *aubio_pitch_get_unit(const aubio_pitch_t *o);

/** set the silence threshold of the pitch detection object

  \param o pitch detection object as returned by new_aubio_pitch()
  \param silence level threshold under which pitch should be ignored, in dB,
  from -200 to 0 (default -50), measured on the block given to aubio_pitch_do()

  \return 0 if successful, non-zero otherwise

*/
uint_t aubio_pitch_set_silence(aubio_pitch_t *o, smpl_t silence);

/** get the silence threshold of the pitch detection object

  \param o pitch detection object as returned by ::new_aubio_pitch()

  \return level threshold under which pitch should be ignored, in dB

*/
smpl_t aubio_pitch_get_silence(aubio_pitch_t *o);

/** get the current confidence

  \param o pitch detection object as returned by new_aubio_pitch()

  \return the confidence of the last block aubio_pitch_do() accepted, about 0 to
  1:
    - `yin`, `yinfast`, `yinfft`: 1 minus the difference function at the chosen
    period (0 when `yinfft` finds no period)
    - `specacf`, `fcomb`, `schmitt`: see aubio_pitchspecacf_get_confidence(),
    aubio_pitchfcomb_get_confidence() and aubio_pitchschmitt_get_confidence()
    - `pyinfft`: the probability that the frame is voiced
    - `mcomb`: see aubio_pitchmcomb_get_confidence()

  The silence threshold doesn't change it: it can be high while the pitch of a
  silent block is 0. Nor does the tolerance of specacf, fcomb and schmitt.

*/
smpl_t aubio_pitch_get_confidence(aubio_pitch_t *o);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_PITCH_H */
