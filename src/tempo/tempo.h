/*
  Copyright (C) 2006-2013 Paul Brossier <piem@aubio.org>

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

  Tempo detection object

  This object stores all the memory required for tempo detection algorithm
  and returns the estimated beat locations.

  \example tempo/test-tempo.c

*/

#ifndef AUBIO_TEMPO_H
#define AUBIO_TEMPO_H

#ifdef __cplusplus
extern "C" {
#endif

/** tempo detection structure */
typedef struct _aubio_tempo_t aubio_tempo_t;

/** create tempo detection object

  \param method how the beats are found, not NULL: "default", any method of
  new_aubio_specdesc(), or "beatnn".

  "default" follows how much four bands of the sound rise, and how they answer
  each other from beat to beat. What a beat looks like in them was learnt from
  music whose beats were marked by people or by a larger network. It finds
  tempos from 48 to 212 bpm, as far as a beat is 2.2 hops or longer: at 44100 Hz
  that is up to 147 bpm with a hop of 8192.

  A method of new_aubio_specdesc() is the onset detection function that the
  beats are tracked on, with a comb over its last 6 s. "default" was "specflux"
  up to version 1.1.

  "beatnn" is a small causal network (124k weights, with its own 1024-point
  FFT and 48-band mel filterbank) that outputs at every hop the probability
  that a beat fell 2 hops before the end of the hop (see
  aubio_tempo_get_activation()). It reads no input past the end of the hop.
  The beats are tracked on that probability mixed with the spectral flux.
  "beatnn" was trained at 30000 Hz with a hop of 500 samples; at other
  rates its window and filterbank are scaled to the same durations.
  \param buf_size length of FFT
  \param hop_size number of frames between two consecutive runs
  \param samplerate sampling rate of the signal to analyze

  \return newly created ::aubio_tempo_t if successful, `NULL` otherwise

*/
aubio_tempo_t *new_aubio_tempo(const char_t *method, uint_t buf_size,
                               uint_t hop_size, uint_t samplerate);

/** execute tempo detection

  \param o beat tracking object
  \param input new samples
  \param tempo output beats: `tempo->data[0]` is 0 when no beat falls in
  this hop, and otherwise where the beat falls in it, as a fraction of the
  hop, from 0 to 1. A beat on the first sample of the hop reads 1e-6, so
  that any non-zero value means a beat.

  In silence the beats go on at the last tempo for the time set with
  aubio_tempo_set_hold_s(), 2 s by default, and then stop.
  aubio_tempo_get_last() moves only when a beat is reported.

  A block of fewer than hop_size samples is refused: an error is logged, the
  output is 0 and the object is as it was before the call, so the getters
  (aubio_tempo_get_last(), aubio_tempo_was_tatum() and the others) still speak
  of the last block that was accepted.

*/
void aubio_tempo_do(aubio_tempo_t *o, const fvec_t *input, fvec_t *tempo);

/** get the detection function of the last hop

  \param o tempo detection object as returned by ::new_aubio_tempo

  \return with the "beatnn" method, the network's probability, from 0 to 1,
  that a beat fell 2 hops before the end of this hop; with "default", how much
  its four bands rose in the hop; otherwise the value of the onset detection
  function for the hop

*/
smpl_t aubio_tempo_get_activation(aubio_tempo_t *o);

/** get the downbeat activation of the last hop

  \param o tempo detection object as returned by ::new_aubio_tempo

  \return with the "beatnn" method, the network's probability, from 0 to 1,
  that a downbeat (the first beat of a bar) fell 2 hops before the end of
  this hop; 0 with any other method

*/
smpl_t aubio_tempo_get_downbeat_activation(aubio_tempo_t *o);

/** get the time of the latest beat detected, in samples

  \param o tempo detection object as returned by ::new_aubio_tempo

  \return the time of the beat plus the delay of aubio_tempo_set_delay(); before
  the first beat, the delay alone (in both cases plus the phase advance, see
  aubio_tempo_set_phase_advance_s()). 0 when a negative delay would put it
  before the start. Returned modulo 2^32: use aubio_tempo_get_last_s() or
  aubio_tempo_get_last_ms() for longer streams

*/
uint_t aubio_tempo_get_last(aubio_tempo_t *o);

/** get the time of the latest beat detected, in seconds

  \param o tempo detection object as returned by ::new_aubio_tempo

  \return the time of aubio_tempo_get_last(), but not modulo 2^32

*/
smpl_t aubio_tempo_get_last_s(aubio_tempo_t *o);

/** get the time of the latest beat detected, in milliseconds

  \param o tempo detection object as returned by ::new_aubio_tempo

  \return the time of aubio_tempo_get_last(), but not modulo 2^32

*/
smpl_t aubio_tempo_get_last_ms(aubio_tempo_t *o);

/** set tempo detection silence threshold

  A block quieter than the threshold is silence, and so is one with a sample that
  is NaN, infinite or beyond 1e10 in magnitude. In silence the beat goes on for
  the time set with aubio_tempo_set_hold_s(). After it, and before the first
  sound, until a block is louder than the threshold again:

  - aubio_tempo_do() gives no beats and aubio_tempo_was_tatum() no tatums;
    aubio_tempo_get_last() and aubio_tempo_get_last_tatum() keep the last ones;
  - aubio_tempo_get_phase(), aubio_tempo_get_pulse() and
    aubio_tempo_get_confidence() are 0;
  - aubio_tempo_get_bpm(), aubio_tempo_get_period() and
    aubio_tempo_get_period_s() keep the last tempo, 0 if there was none;
  - aubio_tempo_get_bar_beat() and aubio_tempo_get_bar_confidence() stay, and
    aubio_tempo_get_bar_position() is the bar beat, as the phase is 0.

  With the sound, all of them come back at once, from what the analysis of the
  last 6 s holds, and settle on the new music as they do after any change of
  music. The bar isn't looked for anew: its count goes on from the last beat, so
  the downbeat can be wrong until the music since has shown another one.
  aubio_tempo_set_bar_length() starts the bar again, and aubio_tempo_reset() all
  of it.

  aubio_sections_do() takes the beats that were heard only: the hold changes
  nothing there.

  \param o beat tracking object
  \param silence new silence threshold, in dB (default -90)

  \return `0` if successful, non-zero otherwise: a value that is not finite is
  refused, and the threshold is kept

*/
uint_t aubio_tempo_set_silence(aubio_tempo_t *o, smpl_t silence);

/** get tempo detection silence threshold

  \param o tempo detection object as returned by new_aubio_tempo()

  \return current silence threshold

*/
smpl_t aubio_tempo_get_silence(aubio_tempo_t *o);

/** set for how long the beat goes on in silence, in seconds

  A short stop in a song is a part of its beat, and after a long one the music is
  over. For the first beat of a silence, see aubio_tempo_set_silence(), nothing
  changes. After it the beats, the tatums, the phase, the pulse and the place in
  the bar go on evenly, at the tempo and from the phase before the silence, until
  it has lasted for this time. aubio_tempo_is_holding() tells these beats, which
  are only assumed, from those that were heard, and aubio_tempo_get_confidence()
  is 0. Then they rest, as aubio_tempo_set_silence() says.

  When the sound comes back before that, the tracker takes over at once. A beat
  within half a period of one that was assumed is the same one, and isn't
  reported again. The place in the bar counts the beats that were assumed.

  Nothing is assumed when there was no tempo before the silence.

  Each block that is louder than the silence threshold starts the time again, so
  sparse noise, as a crackle, keeps the beat going: against that, raise
  aubio_tempo_set_silence().

  \param o beat tracking object
  \param seconds from 0 to 10 (default 2), counted from the start of the silence.
  With 0, or less than a beat, nothing is assumed: the beats rest after a beat of
  silence. A new value counts from the next block on, also while the beat goes on
  in silence, but doesn't start it again once it rests

  \return `0` if successful, non-zero otherwise (the time is kept)

*/
uint_t aubio_tempo_set_hold_s(aubio_tempo_t *o, smpl_t seconds);

/** get for how long the beat goes on in silence, in seconds

  \param o beat tracking object

  \return the time set with aubio_tempo_set_hold_s()

*/
smpl_t aubio_tempo_get_hold_s(const aubio_tempo_t *o);

/** check whether the beat only goes on in silence

  \param o beat tracking object

  \return 1 if the input has been silent for longer than a beat and the beat still
  goes on, so that it is only assumed, see aubio_tempo_set_hold_s(); 0 otherwise

*/
uint_t aubio_tempo_is_holding(const aubio_tempo_t *o);

/** set tempo detection peak picking threshold

  \param o beat tracking object
  \param threshold new threshold (default 0.3)

  \return `0` if successful, non-zero otherwise

  Any finite value is accepted; NaN and infinity are refused. "default" picks no
  peaks: the threshold is kept, and changes nothing.

*/
uint_t aubio_tempo_set_threshold(aubio_tempo_t *o, smpl_t threshold);

/** get tempo peak picking threshold

  \param o tempo detection object as returned by new_aubio_tempo()

  \return current tempo detection threshold

*/
smpl_t aubio_tempo_get_threshold(aubio_tempo_t *o);

/** get current beat period in samples

  \param bt beat tracking object

  Returns the currently observed period, in samples, or 0 before the first
  estimate. In silence it stays, see aubio_tempo_set_hold_s().

*/
smpl_t aubio_tempo_get_period(aubio_tempo_t *bt);

/** get current beat period in seconds

  \param bt beat tracking object

  Returns the currently observed period, in seconds, or 0 before the first
  estimate. In silence it stays, see aubio_tempo_set_hold_s().

*/
smpl_t aubio_tempo_get_period_s(aubio_tempo_t *bt);

/** get current tempo

  \param o beat tracking object

  \return the currently observed tempo, in bpm, or `0` before the first
  estimate. In silence it stays, see aubio_tempo_set_hold_s()

*/
smpl_t aubio_tempo_get_bpm(aubio_tempo_t *o);

/** get the beat phase

  Where the beat is at the end of the last hop given to aubio_tempo_do(), in
  beat periods: 0 on the beat, 0.5 half way to the next one. It is updated
  every hop and corrects itself when the music drifts or the period changes, so
  it can drive an animation directly. The beats of aubio_tempo_do() are where it
  wraps from 1 to 0. It is advanced by the time set with
  aubio_tempo_set_phase_advance_s(), 0 by default.

  With "default" it is the phase at which the last second or so of the four
  bands looks most like the beat they were fitted on, and it runs on through a
  fill or a break. After 6 s of sound in which nothing rises, as a held tone,
  it is 0, and so is the confidence.

  With the other methods it is the phase of the beat period in the last 6 s of
  the onset detection function, turned by half a beat when the spectral flux in
  three bands (below 160Hz, 160Hz to 2kHz, above 2kHz), each counted by how
  regularly it pulses rather than by how loud it is, puts the beat on the
  other half: an off-beat hi-hat louder than the kick no longer puts the
  phase on the off-beat. Within 0.2 beat of that phase it is the strongest
  pulse at the beat period, not the centre of all of them: a swung eighth or
  a pickup before each beat no longer pulls it early. While the band below
  160Hz pulses steadily, as a
  kick on every beat makes it, and its phase is within 0.35 beat of that
  one, the phase is the low band's: hi-hats and claps between the beats no
  longer pull it off the kick. Where the low band lags the strongest pulse,
  as a long sub-bass after the click of a trance kick makes it, that lag,
  averaged over the last seconds, is taken back. With "beatnn", the three
  bands and the low band are not used: the phase comes only from the network's
  probability mixed with the spectral flux (see new_aubio_tempo()).

  \param o tempo detection object as returned by new_aubio_tempo()

  \return the beat phase, from 0 to 1 (excluded); 0 while no tempo has been
  found, and after some silence, see aubio_tempo_set_hold_s()

*/
smpl_t aubio_tempo_get_phase(aubio_tempo_t *o);

/** get the beat pulse

  \param o tempo detection object as returned by new_aubio_tempo()

  \return max (cos (2 pi phase), 0) for the phase of aubio_tempo_get_phase():
  1 on the beat, falling to 0 a quarter of a beat either side of it; 0 while
  no tempo has been found, and after some silence, see
  aubio_tempo_set_hold_s()

*/
smpl_t aubio_tempo_get_pulse(aubio_tempo_t *o);

/** set the phase advance, in seconds

  Moves the beat phase that aubio_tempo_get_phase(), aubio_tempo_get_pulse(),
  aubio_tempo_get_bar_beat() and aubio_tempo_get_bar_position() report, the
  beats aubio_tempo_do() returns and the tatums of aubio_tempo_was_tatum()
  earlier by this time, so that what is drawn or sent from them
  arrives on the beat after an output path that takes that long (a light
  show's renderer, sender and display, say). The time is turned into beats
  at the period the tracker holds at each hop, and the phase wraps into [0,
  1): a beat comes on the hop where the advanced phase wraps, once a period
  as before. The tracker's own phase, which it holds through fills, is not
  moved, so neither is anything it decides.

  aubio_tempo_get_last() and its variants give the time of the beat itself
  in the input, the advance after the position aubio_tempo_do() reported it
  at: the delay of aubio_tempo_set_delay() is for the latency before the
  input, the advance for the one after the output. Where the tracker's phase
  jumps forward by more than the advance, the reported beat cannot come
  earlier than the hop of the jump, and the time is up to the advance late.

  \param o beat tracking object
  \param advance from 0 (the default: no advance) to 0.2 s

  \return `0` if successful, non-zero otherwise (out of range)

*/
uint_t aubio_tempo_set_phase_advance_s(aubio_tempo_t *o, smpl_t advance);

/** set the phase advance, in milliseconds

  \param o beat tracking object
  \param advance from 0 to 200 ms, see aubio_tempo_set_phase_advance_s()

  \return `0` if successful, non-zero otherwise (out of range)

*/
uint_t aubio_tempo_set_phase_advance_ms(aubio_tempo_t *o, smpl_t advance);

/** get the phase advance, in seconds

  \param o beat tracking object

  \return the phase advance, in seconds

*/
smpl_t aubio_tempo_get_phase_advance_s(aubio_tempo_t *o);

/** get the phase advance, in milliseconds

  \param o beat tracking object

  \return the phase advance, in milliseconds

*/
smpl_t aubio_tempo_get_phase_advance_ms(aubio_tempo_t *o);

/** get where the beat is in the bar

  The bar is tracked beat by beat: at each beat the mean level of 9 bands
  (20 Hz to 15 kHz) over the beat just ended is compared with the beat
  before, and the change, which is largest where a bar starts (a new bass
  note, chord or part comes in on the one), is added to the slot of its
  beat in the bar. The slots forget by 1 % a beat (a time constant of 100
  beats, under a minute at 120 bpm), and the slot holding the most is the
  downbeat. On Raveform's EDM (99 tracks, 2026-12-18) this found the
  downbeats at an F-measure of 0.66 to 0.74 from the human beats, and 0.41
  from aubio's own beats, which miss or add beats; counting from the first
  beat scores 0.09.

  \param o tempo detection object as returned by new_aubio_tempo()

  \return the position in the bar of the beat that the phase is in, from 0 (the
  downbeat) to aubio_tempo_get_bar_length() - 1. This is the last beat. But the
  phase is estimated anew on each hop, and can step back over a beat that has
  just come: then it is the one before, until the phase passes that beat again

*/
uint_t aubio_tempo_get_bar_beat(aubio_tempo_t *o);

/** get the position in the bar, in beats

  \param o tempo detection object as returned by new_aubio_tempo()

  \return aubio_tempo_get_bar_beat() plus the beat phase,
  aubio_tempo_get_phase(): from 0 at a downbeat to the bar length (excluded).
  When the phase steps back over the last beat, so does this. After some
  silence it stays on the last beat, see aubio_tempo_set_hold_s()

*/
smpl_t aubio_tempo_get_bar_position(aubio_tempo_t *o);

/** get how sure the bar tracker is of the downbeat

  \param o tempo detection object as returned by new_aubio_tempo()

  \return how far the downbeat's slot is ahead of the next, over its own
  weight, from 0 (no idea) to 1

*/
smpl_t aubio_tempo_get_bar_confidence(aubio_tempo_t *o);

/** set the number of beats in a bar

  \param o tempo detection object as returned by new_aubio_tempo()
  \param beats beats in a bar, from 2 to 16 (default 4); the bar tracker
  starts again

  \return 0 on success, non-zero if \p beats is out of range

*/
uint_t aubio_tempo_set_bar_length(aubio_tempo_t *o, uint_t beats);

/** get the number of beats in a bar

  \param o tempo detection object as returned by new_aubio_tempo()

*/
uint_t aubio_tempo_get_bar_length(aubio_tempo_t *o);

/** get current tempo confidence

  \param o beat tracking object

  \return confidence with which the tempo has been observed, from 0 to 1, the
  higher the more confidence. It is `0` once a silence has lasted for a beat, see
  aubio_tempo_set_hold_s(), and until there is a tempo with "default"; with the
  other methods until the tracker has locked on a consistent period, even while
  aubio_tempo_get_bpm() already gives a tempo

*/
smpl_t aubio_tempo_get_confidence(aubio_tempo_t *o);

/** set the tempo prior

  The tempo is picked with a preference for tempos near 120 bpm, which reads
  tempos far from it, such as 87 or 174 bpm, at double or half speed some
  of the time. Centre the preference on the tempo range expected instead:
  for instance 90 for hip-hop, 128 for house, 170 for drum and bass.

  \param o tempo detection object as returned by new_aubio_tempo()
  \param centre_bpm tempo the preference peaks at, in bpm. It must lie
  within the range of tempos the tracker can find, about 41 to 1800 bpm at
  30000Hz with a hop of 500
  \param width 1 for the default shape, smaller for a narrower preference,
  larger for a wider one, above 0. With "default", one above 1 only makes
  centre_bpm count less

  \return `0` if successful, non-zero otherwise (the prior is unchanged).
  Setting the prior already in place always succeeds

  "default" finds tempos from 48 to 212 bpm only: a centre outside of them
  prefers the nearest it has. Where all hits are alike, as those of a
  metronome, each is a beat to it (at 44100 Hz with 1024/512 one of 92 or 93 bpm
  can still be read as 46): to have every other one, set the centre near that
  tempo and the width to 0.5. Music in a fast three, as a Viennese waltz, is
  often read at half its tempo or two thirds of it with a centre of 120: 170
  mends most of it.

  A new prior applies from the next tempo estimate, about a second later (a
  quarter of a second with "default"), even when a tempo had already been
  found. A wrong centre moves octave errors to the other side: a centre of 170
  bpm reads 90 bpm music at double speed more often.

*/
uint_t aubio_tempo_set_prior(aubio_tempo_t *o, smpl_t centre_bpm, smpl_t width);

/** get the centre of the tempo prior

  \param o tempo detection object as returned by new_aubio_tempo()

  \return the tempo the prior peaks at, in bpm, 120 by default

*/
smpl_t aubio_tempo_get_prior(aubio_tempo_t *o);

/** get the width of the tempo prior

  \param o tempo detection object as returned by new_aubio_tempo()

  \return the width of the prior, 1 by default

*/
smpl_t aubio_tempo_get_prior_width(aubio_tempo_t *o);

/** set whether the tempo follows changes fast

  "default" estimates the tempo four times a second, from the last seconds of
  input weighted towards the most recent. With `fast` = 0 it remembers twice as
  much of them.

  The other methods estimate it every second by default (`fast` = 1), from the
  last 6 seconds weighted towards the most recent: a tempo change is followed
  about 2 s sooner, and the first beat comes about half a second earlier, than
  with `fast` = 0, which estimates it every 1.5 s from the last 6 seconds
  weighted alike. All that follows is about them, measured with "specflux".

  The beats aubio_tempo_do() reports, with `fast` either way, are where the
  beat phase, aubio_tempo_get_phase(), wraps from 1 to 0. They used to be
  extrapolated from the phase the beat tracker's comb took at the step its
  context-dependent model started on. On grooves whose off-beat is about as
  strong as the beat (open hi-hats on house) that was the off-beat a third
  of the time with `fast` = 1 (#121), which is why 0.5.1 turned `fast` off
  by default. With `fast` = 0, which step that was depended on where the
  music fell on the 1.5 s step grid, so a second of digital silence before
  the music could put every beat on the off-beat (#128).

  At 30000Hz with a buffer of 4096 and a hop of 500, the beat F-measure of
  the 37 beat-annotated clips of a 54-clip corpus is 0.501 on its hard
  clips and 0.809 on its controls with `fast` = 1, and 0.493 and 0.805 with
  `fast` = 0 (0.476 and 0.765 from the comb, as in 0.5.1). On 99 EDM tracks
  of the Raveform dataset it is 0.752 with `fast` = 1 and 0.727 with
  `fast` = 0. With `fast` = 1 it reads 80 to 100 bpm at double speed more often, and
  160 to 180 bpm at half speed less often: aubio_tempo_set_prior() corrects
  both.

  \param o tempo detection object as returned by new_aubio_tempo()
  \param fast 1 to follow changes fast (the default), 0 for the slower
  analysis

  \return `0` if successful, non-zero otherwise: it can only be changed
  before the first call to aubio_tempo_do(), and not when the tempo set with
  aubio_tempo_set_prior() would then be out of range

*/
uint_t aubio_tempo_set_fast_response(aubio_tempo_t *o, uint_t fast);

/** get whether the tempo follows changes fast

  \param o tempo detection object as returned by new_aubio_tempo()

  \return 1 if it does (the default), 0 otherwise

*/
uint_t aubio_tempo_get_fast_response(aubio_tempo_t *o);

/** set number of tatum per beat

   \param o beat tracking object
   \param signature number of tatum per beat (between 1 and 64, default 4)

   \return `0` if successful, non-zero otherwise (the number is kept)

*/
uint_t aubio_tempo_set_tatum_signature(aubio_tempo_t *o, uint_t signature);

/** get number of tatum per beat

   \param o beat tracking object

   \return the number of tatum per beat, 4 by default

*/
uint_t aubio_tempo_get_tatum_signature(const aubio_tempo_t *o);

/** check whether a tatum was detected in the current frame

   Tatums divide the time from a beat to the next one, at the period of the
   tempo, and each is reported at the end of the hop that it falls in: only the
   latest one when several fall in one hop. One may come later when the tempo
   changes between two beats. None comes before the first beat.

   They stop with the beats, in silence after the time set with
   aubio_tempo_set_hold_s(), and there are none without a beat phase, where
   aubio_tempo_get_phase() gives 0. After a beat that was left out, or without a
   phase, the next tatum comes after the next beat. Until then
   aubio_tempo_get_last_tatum() gives the last one that was reported.

   Call this after each aubio_tempo_do(); calling it again in the same hop gives
   the same answer.

   \param o beat tracking object

   \return 2 if a beat was detected, 1 if a tatum was detected, 0 otherwise

*/
uint_t aubio_tempo_was_tatum(aubio_tempo_t *o);

/** get position of last_tatum, in samples

   \param o beat tracking object

   \return the time of the last beat, or of a tatum that
   aubio_tempo_was_tatum() reported since: the time of the tatum itself, not
   of the hop that reported it, with the delay and the phase advance added,
   as in aubio_tempo_get_last(), but a time before the start is negative. In
   single precision it is rounded past 2^24 samples

*/
smpl_t aubio_tempo_get_last_tatum(aubio_tempo_t *o);

/** get current delay

  \param o beat tracking object

  \return the delay set with aubio_tempo_set_delay(), in samples (default 0);
  the latency of the analysis is not part of it

 */
sint_t aubio_tempo_get_delay(aubio_tempo_t *o);

/** get current delay in seconds

  \param o beat tracking object

  \return current delay, in seconds

 */
smpl_t aubio_tempo_get_delay_s(aubio_tempo_t *o);

/** get current delay in ms

  \param o beat tracking object

  \return current delay, in milliseconds

 */
smpl_t aubio_tempo_get_delay_ms(aubio_tempo_t *o);

/** set current delay

  The latency of the analysis itself is already taken back from the beats. It
  is about a quarter of `buf_size` plus half of what the magnitudes rise over,
  1/30 s or a hop, with "default", and a quarter of `buf_size` (at most 6 hops)
  plus most of a hop with "specflux": use the delay for any other latency, such
  as that of the audio input. It is added to the times returned by
  aubio_tempo_get_last() and aubio_tempo_get_last_tatum().

  \param o beat tracking object
  \param delay delay to set tempo to, in samples

  \return `0` if successful, non-zero otherwise

 */
uint_t aubio_tempo_set_delay(aubio_tempo_t *o, sint_t delay);

/** set current delay in seconds

  \param o beat tracking object
  \param delay delay to set tempo to, in seconds

  \return `0` if successful, non-zero otherwise

  The time may be negative. It is refused when it is not finite or, in
  samples, does not fit a sint_t.

 */
uint_t aubio_tempo_set_delay_s(aubio_tempo_t *o, smpl_t delay);

/** set current delay

  \param o beat tracking object
  \param delay delay to set tempo to, in milliseconds

  \return `0` if successful, non-zero otherwise

  The time may be negative. It is refused when it is not finite or, in
  samples, does not fit a sint_t.

 */
uint_t aubio_tempo_set_delay_ms(aubio_tempo_t *o, smpl_t delay);

/** forget the input so far, to start on another song

  \param o beat tracking object

  Then the object gives what a new one with the same settings gives: it has no
  tempo, no phase and no bar, and counts the time from 0 again. All settings
  stay, and aubio_tempo_set_fast_response() can change its one again. No memory
  is allocated.

*/
void aubio_tempo_reset(aubio_tempo_t *o);

/** delete tempo detection object

  \param o beat tracking object

*/
void del_aubio_tempo(aubio_tempo_t *o);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_TEMPO_H */
