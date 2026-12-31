/*
  Copyright (C) 2003-2014 Paul Brossier <piem@aubio.org>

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

  Note detection object

*/

#ifndef _AUBIO_NOTES_H
#define _AUBIO_NOTES_H

#ifdef __cplusplus
extern "C" {
#endif

/** notes detection object */
typedef struct _aubio_notes_t aubio_notes_t;

/** create notes detection object

  \param method onset detection function used to find the notes, as in
  new_aubio_onset() (see specdesc.h); `default` is `hfc`
  \param buf_size buffer size for phase vocoder, in which the onsets are found.
  The pitch is found in a window of buf_size, or twice or four times that:
  whichever is nearest to 75 ms by ratio. A longer one would give each note
  later. If fewer than 6 periods of the note fit in, it is found in one twice as
  long. Of tones below about 2.4 periods, 35 Hz with 68 ms, some give no note
  \param hop_size hop size for phase vocoder
  \param samplerate sampling rate of the input signal

  \return newly created ::aubio_notes_t, or NULL if it can't be made

*/
aubio_notes_t *new_aubio_notes(const char_t *method, uint_t buf_size,
                               uint_t hop_size, uint_t samplerate);

/** forget the input so far, to start on another sound

  \param o notes detection object

  Then the object gives what a new one with the same settings gives. All
  settings stay. No memory is allocated. A note that is on isn't ended: turn it
  off before.

*/
void aubio_notes_reset(aubio_notes_t *o);

/** delete notes detection object

  \param o notes detection object to delete

*/
void del_aubio_notes(aubio_notes_t *o);

/** execute note detection on an input signal frame

  \param o note detection object as returned by new_aubio_notes()
  \param input input signal of size [hop_size]
  \param output output notes, fvec of length 3

  The notes output is a vector of length 3, with 0 for none. After an onset, a
  note comes as soon as its pitch is steady, mostly 50 to 120 ms after its
  start. An onset without a steady pitch within 140 ms gives none, and neither
  does one on the note that is on, unless the level has risen by 5 dB. A new
  pitch that is steady for about 50 ms is a new note without an onset, too. The
  way back to a note less than 3 semitones away takes about 200 ms, unless the
  level has risen, so that a vibrato is not a string of notes. A wide one, of
  more than half a semitone up and down, can still give notes too many.

  If the pitch was unclear after many of the last onsets, as in music with
  several notes at once, a less clear one is enough, from 40 ms after an onset.
  Then more onsets give a note, but only about half of all notes given in such
  music are ones that sound.

  The output contains:
   - 0. the midi note found
   - 1. the note velocity
   - 2. the midi note to turn off

  A block quieter than the threshold of aubio_notes_set_silence() is silence:
  it turns off the note that is on, and an onset whose note is still to come
  gives none. A block with a sample that is NaN, infinite or beyond 1e10 in
  magnitude is read as silence, too.

  A block of fewer than hop_size samples or of more than the window of the pitch
  (see new_aubio_notes()), and an output of fewer than 3 values, are refused: an
  error is logged, the output is 0 and the object is as it was before the call.

*/
void aubio_notes_do(aubio_notes_t *o, const fvec_t *input, fvec_t *output);

/** set notes detection silence threshold

  \param o notes detection object as returned by new_aubio_notes()
  \param silence new silence detection threshold, in dB, from -200 to 0
  (default -70)

  No note starts in a quieter block, and the first quieter block ends the note
  that is on.

  \return 0 on success, non-zero otherwise

  Any other value is refused and changes nothing.

*/
uint_t aubio_notes_set_silence(aubio_notes_t *o, smpl_t silence);

/** get notes detection silence threshold

  \param o notes detection object as returned by new_aubio_notes()

  \return current silence threshold

*/
smpl_t aubio_notes_get_silence(const aubio_notes_t *o);

/** get notes detection minimum inter-onset interval, in millisecond

  \param o notes detection object as returned by new_aubio_notes()

  \return current minimum inter onset interval

 */
smpl_t aubio_notes_get_minioi_ms(const aubio_notes_t *o);

/** set notes detection minimum inter-onset interval, in millisecond

  \param o notes detection object as returned by new_aubio_notes()
  \param minioi_ms new inter-onset interval, in milliseconds (default 30)

  \return 0 on success, non-zero otherwise

  Refused when the time is negative, not finite or, in samples, does not fit
  a uint_t.

*/
uint_t aubio_notes_set_minioi_ms(aubio_notes_t *o, smpl_t minioi_ms);

/** get notes object release drop level, in dB

  \param o notes detection object as returned by new_aubio_notes()

  \return current release drop level, in dB

 */
smpl_t aubio_notes_get_release_drop(const aubio_notes_t *o);

/** set note release drop level, in dB

  This function sets the release_drop_level parameter, in dB. At each onset and
  when a note starts, the current level in dB is measured. If the measured level
  drops under that initial level - release_drop_level, then a note-off will be
  emitted. The level is that of the last hop, or of the last period of the note
  if that is longer.

  Defaults to `10`, in dB.

  \note This parameter was added in version `0.4.8`. With a value of `100`, as in
  earlier versions, a note lasts until the next one, or until silence.

  \param o notes detection object as returned by new_aubio_notes()
  \param release_drop new release drop level, in dB, finite and above 0

  \return 0 on success, non-zero otherwise

  Any other value is refused and changes nothing.

*/
uint_t aubio_notes_set_release_drop(aubio_notes_t *o, smpl_t release_drop);

#ifdef __cplusplus
}
#endif

#endif /* _AUBIO_NOTES_H */
