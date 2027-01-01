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

  Beat tracking with the network of Beat This! Live

  The network is far larger than that of the "beatnn" method of ::aubio_tempo_t,
  and its weights aren't in aubio: they come as a file of about 4 MB, which the
  caller reads. It finds the beat better in most music other than electronic
  dance music, and sooner after a start.

  It tells a beat a little before the beat is due, so aubio_livebeat_get_last()
  can be a few milliseconds ahead of the samples given so far.

*/

#ifndef AUBIO_LIVEBEAT_H
#define AUBIO_LIVEBEAT_H

#ifdef __cplusplus
extern "C" {
#endif

/** live beat tracking object */
typedef struct _aubio_livebeat_t aubio_livebeat_t;

/** create a live beat tracker

  \param model the contents of the model's file, copied
  \param size number of bytes in it
  \param hop_size number of new samples at each call
  \param samplerate sampling rate of the input, in Hz

  \return the object, or NULL if the model isn't one, or a size is 0

*/
aubio_livebeat_t *new_aubio_livebeat(const void *model, uint_t size,
                                     uint_t hop_size, uint_t samplerate);

/** process one hop of input: 50 times a second the network runs

  \param o live beat tracker
  \param input new samples, of length hop_size

  If a sample is NaN, infinite or beyond 1e10, the hop is read as silence.

  A block of fewer than hop_size samples is refused: an error is logged, and the
  object is as it was before the call.

*/
void aubio_livebeat_do(aubio_livebeat_t *o, const fvec_t *input);

/** set for how long the beat goes on through silence, in seconds

  Below -90 dB the network has nothing to go by. A short stop in a song is a
  part of its beat, and after a long one the music is over. So for this time the
  beats go on at the last tempo: aubio_livebeat_is_holding() tells them from
  those that were heard. Then there are no more, and
  aubio_livebeat_get_position() stays on the last one until the next beat is
  heard.

  Each hop that is louder starts the time again, so sparse noise, as a crackle,
  keeps the beat going.

  \param o live beat tracker
  \param seconds from 0 to 10, 2 by default. If a beat is longer than that, it
  goes on for one beat, up to 3 s. With 0 no beat is assumed, and the position
  rests after one beat's time.

  \return 0 if successful, non-zero if the value was refused

*/
uint_t aubio_livebeat_set_hold_s(aubio_livebeat_t *o, smpl_t seconds);

/** for how long the beat goes on through silence, in seconds */
smpl_t aubio_livebeat_get_hold_s(const aubio_livebeat_t *o);

/** 1 while the beat goes on through silence, so its beats are only assumed

  See aubio_livebeat_set_hold_s(). It is 1 from the first beat that is assumed,
  or after a beat of silence, until there is sound again or the hold is over.
  Not from the start of the silence: there can be digital silence between two
  hits, too.

*/
uint_t aubio_livebeat_is_holding(const aubio_livebeat_t *o);

/** how many beats there were since the start */
uint_t aubio_livebeat_get_count(const aubio_livebeat_t *o);

/** the time of the last beat, in samples since the start; 0 before the first

  Returned modulo 2^32: use aubio_livebeat_get_last_s() or
  aubio_livebeat_get_last_ms() for longer streams.

*/
uint_t aubio_livebeat_get_last(const aubio_livebeat_t *o);

/** the time of aubio_livebeat_get_last() in seconds, but not modulo 2^32 */
smpl_t aubio_livebeat_get_last_s(const aubio_livebeat_t *o);

/** the time of aubio_livebeat_get_last() in ms, but not modulo 2^32 */
smpl_t aubio_livebeat_get_last_ms(const aubio_livebeat_t *o);

/** how many beats the music is past the first one, with the part of a beat

  It runs on evenly when a beat is missed, or found where none is, so it isn't
  aubio_livebeat_get_count(). It can go back by a part of a beat. 0 before the
  first beat.

  In silence it stays on the last beat, see aubio_livebeat_set_hold_s().

*/
double aubio_livebeat_get_position(const aubio_livebeat_t *o);

/** seconds between two beats, from the last ones; 0 if not known

  A pause of more than 3 s isn't the time between two beats.

*/
smpl_t aubio_livebeat_get_period_s(const aubio_livebeat_t *o);

/** beats per minute; 0 if not known */
smpl_t aubio_livebeat_get_bpm(const aubio_livebeat_t *o);

/** how even the last beats were, from 0 to 1 */
smpl_t aubio_livebeat_get_confidence(const aubio_livebeat_t *o);

/** the network's last output for a beat, from 0 to 1: a beat is a peak of 0.73
    or more */
smpl_t aubio_livebeat_get_activation(const aubio_livebeat_t *o);

/** forget the input so far: then it gives what a new one gives */
void aubio_livebeat_reset(aubio_livebeat_t *o);

/** delete a live beat tracker */
void del_aubio_livebeat(aubio_livebeat_t *o);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_LIVEBEAT_H */
