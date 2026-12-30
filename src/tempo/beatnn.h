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

  Causal beat activation network, the detection function of the "beatnn"
  tempo method (see new_aubio_tempo()). Internal: not part of the public
  API.

  Every hop, a mel filterbank of the hop's spectrum (its own phase vocoder,
  a window of about 34 ms) goes through a small causal network, a stack of
  causal convolutions, dilated to see the last four seconds, and a GRU,
  that outputs the probability of a beat and of a downbeat. It reads no future input: the output of a hop is the
  probability that a beat fell aubio_beatnn_get_latency() hops before the
  end of that hop. The weights, in beatnn_weights.h, were trained by
  distillation from larger beat trackers; see that file for what it was
  trained from and how.

*/

#ifndef AUBIO_BEATNN_H
#define AUBIO_BEATNN_H

#ifdef __cplusplus
extern "C" {
#endif

/** beat activation network object */
typedef struct _aubio_beatnn_t aubio_beatnn_t;

/** create a beat activation network

  \param hop_size number of new samples at each call
  \param samplerate sampling rate of the input, in Hz

  The network was trained at 30000 Hz with a hop of 500 samples (60 hops
  per second). Other rates run, with the filterbank and the window scaled
  to the samplerate, but its outputs are best near 60 hops per second.

*/
aubio_beatnn_t *new_aubio_beatnn(uint_t hop_size, uint_t samplerate);

/** process one hop of input

  \param o beat activation network
  \param input new samples, of length hop_size

*/
void aubio_beatnn_do(aubio_beatnn_t *o, const fvec_t *input);

/** probability of a beat at the last hop, from 0 to 1 */
smpl_t aubio_beatnn_get_beat(const aubio_beatnn_t *o);

/** probability of a downbeat aubio_beatnn_get_latency() hops before the end
    of the last hop, from 0 to 1 */
smpl_t aubio_beatnn_get_downbeat(const aubio_beatnn_t *o);

/** how many hops before the end of the last hop the activation refers to */
smpl_t aubio_beatnn_get_latency(const aubio_beatnn_t *o);

/** forget the input so far: then the network gives what a new one gives */
void aubio_beatnn_reset(aubio_beatnn_t *o);

/** delete a beat activation network */
void del_aubio_beatnn(aubio_beatnn_t *o);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_BEATNN_H */
