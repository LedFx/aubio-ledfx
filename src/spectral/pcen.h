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

  Per-channel energy normalisation (PCEN)

  Normalises each channel of a filterbank output, frame by frame, by its own
  slowly varying level, then compresses the result:

  \code
  M[c] = (1 - b) * M[c] + b * E[c]
  P[c] = (E[c] / (eps + M[c]) ^ gain + bias) ^ power - bias ^ power
  \endcode

  where \c E is the input frame (for instance the output of
  aubio_filterbank_do()), \c M the smoothed level of each channel and \c P
  the output frame. The smoother is a causal one-pole low-pass filter, so the
  object adds no latency.

  This is librosa.pcen() run one frame at a time, with one difference: the
  smoother starts from the first frame it sees (\c M = \c E) instead of
  librosa's default initial state, which equals a constant input of 1 and
  makes a start-up transient. To get librosa's output from a whole
  spectrogram \c S, call librosa.pcen with \c zi = (1 - b) * S[:, :1].

  The default parameters are librosa's (gain 0.98, bias 2, power 0.5, time
  constant 0.4 s, eps 1e-6). They were chosen for raw audio values in the
  range [-2^31, 2^31[: with samples in [-1, 1[, scale the filterbank output
  up (by 2^31 for a magnitude spectrum) or lower \c bias and \c eps.

  The input must be non-negative: a negative, NaN or infinite value is read
  as 0.

  References:

  Y. Wang, P. Getreuer, T. Hughes, R. F. Lyon and R. A. Saurous. Trainable
  frontend for robust and far-field keyword spotting. In Proceedings of
  ICASSP 2017, pp. 5670-5674.

  V. Lostanlen, J. Salamon, M. Cartwright, B. McFee, A. Farnsworth,
  S. Kelling and J. P. Bello. Per-channel energy normalization: why and how.
  IEEE Signal Processing Letters, 26(1), pp. 39-43, 2019.

  \example spectral/test-pcen.c

*/

#ifndef AUBIO_PCEN_H
#define AUBIO_PCEN_H

#ifdef __cplusplus
extern "C" {
#endif

/** per-channel energy normalisation object */
typedef struct _aubio_pcen_t aubio_pcen_t;

/** create a per-channel energy normalisation object

  \param n_channels number of channels in each input frame, for instance the
  number of filters of an ::aubio_filterbank_t
  \param hop_size number of samples between two consecutive frames
  \param samplerate sampling rate of the audio signal

  \return a new object, or NULL if a parameter is 0

  The time constant is converted to a smoothing coefficient with
  \p hop_size and \p samplerate.

*/
aubio_pcen_t *new_aubio_pcen(uint_t n_channels, uint_t hop_size,
                             uint_t samplerate);

/** normalise one frame

  \param o object, as returned by new_aubio_pcen()
  \param in input frame of \p n_channels non-negative values
  \param out output frame of \p n_channels values; it can be \p in

  The first frame after new_aubio_pcen() or aubio_pcen_reset() sets the
  smoothed level of each channel to its input.

*/
void aubio_pcen_do(aubio_pcen_t *o, const fvec_t *in, fvec_t *out);

/** forget the input so far, to start on another sound

  \param o object, as returned by new_aubio_pcen()

  Then the object gives what a new one with the same settings gives: the next
  frame sets the smoothed levels again. The settings stay, and no memory is
  allocated.

*/
void aubio_pcen_reset(aubio_pcen_t *o);

/** set the time constant of the smoother

  \param o object, as returned by new_aubio_pcen()
  \param time_constant time constant in seconds, greater than 0 (default 0.4)

  \return 0 on success, non-zero if \p time_constant is not valid

  This sets the smoothing coefficient \c b as librosa.pcen does:
  \c b = (sqrt(1 + 4 T^2) - 1) / (2 T^2), with \c T the time constant in
  frames.

*/
uint_t aubio_pcen_set_time_constant(aubio_pcen_t *o, smpl_t time_constant);

/** get the time constant of the smoother

  \param o object, as returned by new_aubio_pcen()

  \return time constant in seconds

*/
smpl_t aubio_pcen_get_time_constant(const aubio_pcen_t *o);

/** set the smoothing coefficient directly

  \param o object, as returned by new_aubio_pcen()
  \param b smoothing coefficient, greater than 0 and at most 1 (librosa's
  \c b); 1 follows the input without smoothing

  \return 0 on success, non-zero if \p b is not valid

  The time constant is updated to match \p b.

*/
uint_t aubio_pcen_set_smoothing(aubio_pcen_t *o, smpl_t b);

/** get the smoothing coefficient

  \param o object, as returned by new_aubio_pcen()

  \return smoothing coefficient \c b

*/
smpl_t aubio_pcen_get_smoothing(const aubio_pcen_t *o);

/** set the gain, the exponent of the automatic gain control

  \param o object, as returned by new_aubio_pcen()
  \param gain gain, 0 or more (default 0.98); 0 turns the normalisation off

  \return 0 on success, non-zero if \p gain is not valid

*/
uint_t aubio_pcen_set_gain(aubio_pcen_t *o, smpl_t gain);

/** get the gain

  \param o object, as returned by new_aubio_pcen()

  \return gain

*/
smpl_t aubio_pcen_get_gain(const aubio_pcen_t *o);

/** set the bias of the compression

  \param o object, as returned by new_aubio_pcen()
  \param bias bias, 0 or more (default 2)

  \return 0 on success, non-zero if \p bias is not valid

*/
uint_t aubio_pcen_set_bias(aubio_pcen_t *o, smpl_t bias);

/** get the bias

  \param o object, as returned by new_aubio_pcen()

  \return bias

*/
smpl_t aubio_pcen_get_bias(const aubio_pcen_t *o);

/** set the power of the compression

  \param o object, as returned by new_aubio_pcen()
  \param power exponent, 0 or more (default 0.5); 0 gives log1p compression

  \return 0 on success, non-zero if \p power is not valid

*/
uint_t aubio_pcen_set_power(aubio_pcen_t *o, smpl_t power);

/** get the power

  \param o object, as returned by new_aubio_pcen()

  \return power

*/
smpl_t aubio_pcen_get_power(const aubio_pcen_t *o);

/** set eps, the floor added to the smoothed level

  \param o object, as returned by new_aubio_pcen()
  \param eps floor, greater than 0 (default 1e-6)

  \return 0 on success, non-zero if \p eps is not valid

*/
uint_t aubio_pcen_set_eps(aubio_pcen_t *o, smpl_t eps);

/** get eps

  \param o object, as returned by new_aubio_pcen()

  \return eps

*/
smpl_t aubio_pcen_get_eps(const aubio_pcen_t *o);

/** delete a per-channel energy normalisation object

  \param o object, as returned by new_aubio_pcen()

*/
void del_aubio_pcen(aubio_pcen_t *o);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_PCEN_H */
