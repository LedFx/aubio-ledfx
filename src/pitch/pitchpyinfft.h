/*
  Copyright (C) 2026 aubio-ledfx contributors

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

  Streaming probabilistic YIN (pYIN) on the yin function of yinfft

  Each frame, the spectrally weighted yin function of pitchyinfft.h is
  turned into pitch candidates and their probabilities with the observation
  model of pYIN: a beta(2, 18) prior over the yin threshold and a Boltzmann
  prior favouring the shortest periods. A hidden Markov model over 841 pitch
  bins (C1 to C8, 0.1 semitone apart), each voiced or unvoiced, then smooths
  the pitch track: per hop, a pitch can move by at most
  max(1, round(35.92 * 12 * hop_size / samplerate)) / 2 semitones (about 17
  octaves a second with hops of 10 ms), and the voicing switches with a
  probability of 0.01 per frame.

  The model is decoded as the audio streams in, one output per hop. With a
  lag of 0, the output is the end of the most likely path so far, and adds no
  latency. With a lag of L frames, the output describes the frame L hops ago,
  read from the most likely path through the newest frame, which lets later
  frames correct it. The output is the frequency of the decoded pitch bin, in
  Hz, or 0 when the decoded state is unvoiced. The confidence is the filtered
  probability that the output frame is voiced.

  The yin function of yinfft has its lowest point too early for a note of which
  the window holds few periods, by 33 cents in the median from 80 to 110 Hz with
  2048 samples at 44100 Hz. With a lag of 0 the bin given out is corrected for
  it, as in yinfft. With a longer lag it is not, as the spectrum of the frame is
  gone.

  The observation model and the transition matrix follow librosa.pyin
  (librosa/core/pitch.py and librosa/sequence.py, ISC licence):

  Matthias Mauch and Simon Dixon, "pYIN: A fundamental frequency estimator
  using probabilistic threshold distributions", ICASSP 2014, pp. 659-663.

  \example pitch/test-pitchpyinfft.c

*/

#ifndef AUBIO_PITCHPYINFFT_H
#define AUBIO_PITCHPYINFFT_H

#ifdef __cplusplus
extern "C" {
#endif

/** pYIN pitch detection object */
typedef struct _aubio_pitchpyinfft_t aubio_pitchpyinfft_t;

/** execute pitch detection on an input buffer

  \param o pitch detection object as returned by new_aubio_pitchpyinfft()
  \param samples_in input signal vector of length buf_size, the newest
  hop_size samples at its end
  \param pitch_out the pitch of the frame \p lag hops ago, in Hz, or 0 when
  that frame is unvoiced

*/
void aubio_pitchpyinfft_do(aubio_pitchpyinfft_t *o, const fvec_t *samples_in,
                           fvec_t *pitch_out);

/** creation of the pYIN pitch detection object

  \param samplerate samplerate of the input signal, in Hz, 66 or more
  \param buf_size size of the input buffer to analyze: even, a size
  new_aubio_fft() accepts, and long enough for \p samplerate, as described for
  new_aubio_pitch()
  \param hop_size number of new samples between two calls to
  aubio_pitchpyinfft_do(), which sets how far the pitch can move per frame,
  at least 1

  \return a new object, or NULL if a parameter is refused or memory can't be
  allocated. No parameter may be over 2147483647.

*/
aubio_pitchpyinfft_t *new_aubio_pitchpyinfft(uint_t samplerate, uint_t buf_size,
                                             uint_t hop_size);

/** forget the input so far

  \param o pitch detection object as returned by new_aubio_pitchpyinfft()

  Then the object gives what a new one with the same settings gives. The
  settings stay, and no memory is allocated.

*/
void aubio_pitchpyinfft_reset(aubio_pitchpyinfft_t *o);

/** deletion of the pYIN pitch detection object

  \param o pitch detection object as returned by new_aubio_pitchpyinfft()

*/
void del_aubio_pitchpyinfft(aubio_pitchpyinfft_t *o);

/** get the probability that the frame of the last output is voiced

  \param o pitch detection object as returned by new_aubio_pitchpyinfft()

  \return filtered probability of voicing, between 0 and 1

*/
smpl_t aubio_pitchpyinfft_get_confidence(aubio_pitchpyinfft_t *o);

/** set the decoding lag

  \param o pitch detection object as returned by new_aubio_pitchpyinfft()
  \param lag number of hops the output trails the input, from 0 to 64
  [default 0]. Each successful call restarts the decoder.

  \return 0 if successful, non-zero otherwise

*/
uint_t aubio_pitchpyinfft_set_lag(aubio_pitchpyinfft_t *o, uint_t lag);

/** get the decoding lag

  \param o pitch detection object as returned by new_aubio_pitchpyinfft()

  \return number of hops the output trails the input

*/
uint_t aubio_pitchpyinfft_get_lag(aubio_pitchpyinfft_t *o);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_PITCHPYINFFT_H */
