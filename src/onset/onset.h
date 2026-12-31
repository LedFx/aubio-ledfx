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

  Onset detection object

  The following routines compute the onset detection function and detect peaks
  in these functions. When onsets are found above a given silence threshold,
  and after a minimum inter-onset interval, the output vector returned by
  aubio_onset_do() is filled with a value above 0. Otherwise, the output vector
  remains `0`.

  The peak-picking threshold, the silence threshold, and the minimum
  inter-onset interval can be adjusted during the execution of the
  aubio_onset_do routine using the corresponding functions.

  Some methods measure each sound against the loudest of the last seconds or
  minutes, and miss onsets of a quiet song that follows a much louder one:
  `specdiff`, `complex`, `mkl`, `specflux` and, from about 30 dB, `phase`. In the
  first 20 s of songs 20 dB below the one before, `specdiff` found a third of the
  onsets that it finds from a new start and the next three three quarters, and it
  took 3 s to 13 s until the first one. With `kl` it lasts a second or two. Call
  aubio_onset_reset() between the songs for that. `default`, `hfc`, `energy`, `wphase`,
  `superflux` and `old_default` found the first onset, after a pause of 2 s, as
  early as from a new start.

  \example onset/test-onset.c

*/

#ifndef AUBIO_ONSET_H
#define AUBIO_ONSET_H

#ifdef __cplusplus
extern "C" {
#endif

/** onset detection object */
typedef struct _aubio_onset_t aubio_onset_t;

/** create onset detection object

  \param method onset detection type as specified in specdesc.h, not NULL
  \param buf_size buffer size for phase vocoder
  \param hop_size hop size for phase vocoder
  \param samplerate sampling rate of the input signal

  See aubio_onset_set_default_parameters() for the settings that each method
  starts with.

  \return newly created ::aubio_onset_t if successful, `NULL` otherwise

*/
aubio_onset_t *new_aubio_onset(const char_t *method, uint_t buf_size,
                               uint_t hop_size, uint_t samplerate);

/** execute onset detection

  \param o onset detection object as returned by new_aubio_onset()
  \param input new audio vector of length hop_size
  \param onset output vector of length 1, containing 0 if no onset was found,
  and a value above 0 otherwise

  When no onset was detected, the first element of the output vector `onset`
  is set to 0.

  When an onset is found, the first element of the output vector `onset` is set
  to `offset`, its place in hops: 1 with the low-latency peak picker (the
  default for most methods), and `1 + a` with the other one, where `a` is in
  `[-0.5, 0.5]`. With some methods, the start of the input is also reported
  when it is not silent, with `offset = delay / hop_size`.

  The final onset detection time, in samples, can be obtained with
  aubio_onset_get_last(). It can also be derived from `offset` as
  follows:

  \code
    t = total_frames + offset * hop_size - delay
  \endcode

  where `total_frames` is hop_size times the number of earlier blocks that were
  accepted (`t` is 0 if the result is negative), and
  `delay` is the current delay of the onset object, as returned by
  aubio_onset_get_delay().

  A block with a sample that is NaN, infinite or beyond 1e10 in magnitude is read
  as silence, as in aubio_pvoc_do().

  A block of fewer than hop_size samples is refused: an error is logged, the
  output is 0 and the object is as it was before the call, so the getters
  (aubio_onset_get_last() and the others) still speak of the last block that
  was accepted.

*/
void aubio_onset_do(aubio_onset_t *o, const fvec_t *input, fvec_t *onset);

/** get the time of the latest onset detected, in samples

  \param o onset detection object as returned by new_aubio_onset()

  \return onset detection timestamps (in samples), 0 before the first onset

  An onset at the start of the input is at 0 too: the output of
  aubio_onset_do() tells whether there was one.

  The time is counted on 64 bits, but returned modulo 2^32: past 2^32
  samples (27 hours at 44100 Hz, 39.8 hours at 30000 Hz), use
  aubio_onset_get_last_s() or aubio_onset_get_last_ms(), which do not wrap.

*/
uint_t aubio_onset_get_last(const aubio_onset_t *o);

/** get the time of the latest onset detected, in seconds

  \param o onset detection object as returned by new_aubio_onset()

  \return onset detection timestamps (in seconds), 0 before the first onset

*/
smpl_t aubio_onset_get_last_s(const aubio_onset_t *o);

/** get the time of the latest onset detected, in milliseconds

  \param o onset detection object as returned by new_aubio_onset()

  \return onset detection timestamps (in milliseconds), 0 before the first onset

*/
smpl_t aubio_onset_get_last_ms(const aubio_onset_t *o);

/** set onset detection adaptive whitening

  \param o onset detection object as returned by new_aubio_onset()
  \param enable 0 to disable, any other value to enable

  \return 0 if successful, 1 otherwise

*/
uint_t aubio_onset_set_awhitening(aubio_onset_t *o, uint_t enable);

/** get onset detection adaptive whitening

  \param o onset detection object as returned by new_aubio_onset()

  \return 1 if enabled, 0 otherwise

*/
smpl_t aubio_onset_get_awhitening(aubio_onset_t *o);

/** set or disable log compression

  \param o onset detection object as returned by new_aubio_onset()
  \param lambda logarithmic compression factor, 0 to disable

  \return 0 if successful, 1 otherwise

  The factor must be finite and 0 or more. Anything else is refused and
  nothing changes. Factors above 2^64 compress as 2^64 does.

 */
uint_t aubio_onset_set_compression(aubio_onset_t *o, smpl_t lambda);

/** get onset detection log compression

  \param o onset detection object as returned by new_aubio_onset()

  \returns 0 if disabled, compression factor otherwise

 */
smpl_t aubio_onset_get_compression(aubio_onset_t *o);

/** set onset detection silence threshold

  \param o onset detection object as returned by new_aubio_onset()
  \param silence new silence detection threshold, in dB

  \return 0 if successful, 1 otherwise

  A threshold that is not finite is refused and nothing changes.

*/
uint_t aubio_onset_set_silence(aubio_onset_t *o, smpl_t silence);

/** get onset detection silence threshold

  \param o onset detection object as returned by new_aubio_onset()

  \return current silence threshold

*/
smpl_t aubio_onset_get_silence(const aubio_onset_t *o);

/** get onset detection function

  \param o onset detection object as returned by new_aubio_onset()
  \return the current value of the descriptor

*/
smpl_t aubio_onset_get_descriptor(const aubio_onset_t *o);

/** get thresholded onset detection function

  \param o onset detection object as returned by new_aubio_onset()
  \return the value of the thresholded descriptor

*/
smpl_t aubio_onset_get_thresholded_descriptor(const aubio_onset_t *o);

/** set onset detection peak picking threshold

  \param o onset detection object as returned by new_aubio_onset()
  \param threshold new peak-picking threshold

*/
uint_t aubio_onset_set_threshold(aubio_onset_t *o, smpl_t threshold);

/** set minimum inter onset interval in samples

  \param o onset detection object as returned by new_aubio_onset()
  \param minioi minimum interval between two consecutive onsets (in
  samples)

*/
uint_t aubio_onset_set_minioi(aubio_onset_t *o, uint_t minioi);

/** set minimum inter onset interval in seconds

  \param o onset detection object as returned by new_aubio_onset()
  \param minioi minimum interval between two consecutive onsets (in
  seconds)

  Refused when the time is negative, not finite or, in samples, does not fit
  a uint_t.

*/
uint_t aubio_onset_set_minioi_s(aubio_onset_t *o, smpl_t minioi);

/** set minimum inter onset interval in milliseconds

  \param o onset detection object as returned by new_aubio_onset()
  \param minioi minimum interval between two consecutive onsets (in
  milliseconds)

  Refused when the time is negative, not finite or, in samples, does not fit
  a uint_t.

*/
uint_t aubio_onset_set_minioi_ms(aubio_onset_t *o, smpl_t minioi);

/** set delay in samples

  \param o onset detection object as returned by new_aubio_onset()
  \param delay constant system delay to take back from detection time
  (in samples)

*/
uint_t aubio_onset_set_delay(aubio_onset_t *o, uint_t delay);

/** set delay in seconds

  \param o onset detection object as returned by new_aubio_onset()
  \param delay constant system delay to take back from detection time
  (in seconds)

  Refused when the time is negative, not finite or, in samples, does not fit
  a uint_t.

*/
uint_t aubio_onset_set_delay_s(aubio_onset_t *o, smpl_t delay);

/** set delay in milliseconds

  \param o onset detection object as returned by new_aubio_onset()
  \param delay constant system delay to take back from detection time
  (in milliseconds)

  Refused when the time is negative, not finite or, in samples, does not fit
  a uint_t.

*/
uint_t aubio_onset_set_delay_ms(aubio_onset_t *o, smpl_t delay);

/** get minimum inter onset interval in samples

  \param o onset detection object as returned by new_aubio_onset()
  \return minimum interval between two consecutive onsets (in
  samples)

*/
uint_t aubio_onset_get_minioi(const aubio_onset_t *o);

/** get minimum inter onset interval in seconds

  \param o onset detection object as returned by new_aubio_onset()
  \return minimum interval between two consecutive onsets (in
  seconds)

*/
smpl_t aubio_onset_get_minioi_s(const aubio_onset_t *o);

/** get minimum inter onset interval in milliseconds

  \param o onset detection object as returned by new_aubio_onset()
  \return minimum interval between two consecutive onsets (in
  milliseconds)

*/
smpl_t aubio_onset_get_minioi_ms(const aubio_onset_t *o);

/** get delay in samples

  \param o onset detection object as returned by new_aubio_onset()
  \return constant system delay to take back from detection time
  (in samples)

*/
uint_t aubio_onset_get_delay(const aubio_onset_t *o);

/** get delay in seconds

  \param o onset detection object as returned by new_aubio_onset()
  \return constant system delay to take back from detection time
  (in seconds)

*/
smpl_t aubio_onset_get_delay_s(const aubio_onset_t *o);

/** get delay in milliseconds

  \param o onset detection object as returned by new_aubio_onset()
  \return constant system delay to take back from detection time
  (in milliseconds)

*/
smpl_t aubio_onset_get_delay_ms(const aubio_onset_t *o);

/** get onset peak picking threshold

  \param o onset detection object as returned by new_aubio_onset()
  \return current onset detection threshold

*/
smpl_t aubio_onset_get_threshold(const aubio_onset_t *o);

/** set the peak picker's low-latency mode

  \param o onset detection object as returned by new_aubio_onset()
  \param enable 1 to switch the low-latency mode on, 0 to switch it off

  \return 0 if successful, non-zero otherwise

  The default peak picker smooths the onset detection function over the
  frames after the current one, and reports an onset two frames after the
  peak. In low-latency mode, after librosa.util.peak_pick with post_max =
  post_avg = 1, a frame is an onset when it tops the frames of the last
  30 ms and the mean of the last 100 ms by the threshold times a running
  maximum of the function, which halves in 5 s. With `hfc` the mean is that of
  the 50 ms before the frame, so that an onset hides less of the next one.
  The onset is reported on the frame of the peak itself. With `hfc` and
  `complex`, the threshold is then higher by as much as the onset stood out,
  falling to a third in half a window, so that the tail of a sound is not
  reported again; a weaker hit in that half window can be missed. A lone spike, 10 dB louder than the sound
  before and after it, is dropped from the running maximum after half a
  second, so that a pop does not hide the onsets after it (not with
  superflux). With `hfc`, the default method, and `wphase`, louder music is
  dropped from it too, once the sound has been 15 dB quieter for a second, so
  that the onsets come back in music that gets quieter. With `wphase`, the hum
  or hiss after a song is then also reported as onsets.

  Switching the mode sets the threshold and the delay to the defaults of
  the method for that mode: call it before aubio_onset_set_threshold() and
  aubio_onset_set_delay(). The low-latency threshold depends on the window
  too: each method has one for windows of 1024, 2048 and 4096, and the
  nearest is used. It is on by default for every method but `energy` and
  `old_default`; aubio_onset_set_low_latency (o, 0) goes back to the default
  picker, with its threshold and delay.

*/
uint_t aubio_onset_set_low_latency(aubio_onset_t *o, uint_t enable);

/** get the peak picker's low-latency mode

  \param o onset detection object as returned by new_aubio_onset()

  \return 1 if the low-latency mode is on, 0 otherwise

*/
uint_t aubio_onset_get_low_latency(const aubio_onset_t *o);

/** set default parameters

  \param o onset detection object as returned by new_aubio_onset()
  \param onset_mode detection mode to adjust

  This function is called at the end of new_aubio_onset(). It changes the
  settings only: the detection function stays the one of new_aubio_onset().

  - minimum inter-onset interval 50 ms (`old_default`: 20 ms), silence -70 dB
  - compression 1 for `hfc`, `default`, `complex`, `complexdomain` and `kl`, 0.02
    for `mkl`, 10 for `specflux`, 0 (off) for the others
  - adaptive whitening on for `complex`, `complexdomain`, `mkl`, `kl` and
    `specflux`, off for the others. Its relax time is 5 s for `kl`, 100 s for
    `specflux` and 250 s for the others
  - the low-latency peak picker, except for `energy` and `old_default`:
    delay buf_size / 4, and a threshold from 0.04 to 0.4 that depends on
    the method and the window
  - without it: delay 4.3 hops (`complex`, `complexdomain`: 4.6), threshold
    0.058 for `hfc` and `default`, 0.15 for `complex` and `complexdomain`, 0.05
    for `mkl`, 0.28 for `kl`, 0.18 for `specflux`, 1 for `superflux`, 0.3 for
    the others

  \return 0 if successful, non-zero otherwise: an unknown mode, or NULL, changes
  nothing, nor does a lack of memory

 */
uint_t aubio_onset_set_default_parameters(aubio_onset_t *o,
                                          const char_t *onset_mode);

/** forget the input so far, to start on another sound

  \param o onset detection object as returned by new_aubio_onset()

  Then the object gives what a new one with the same settings gives, and counts
  the time from 0 again. All settings stay. No memory is allocated. With some
  methods a quiet song after a loud one needs this, see onset.h.

  Before version 1.2 this set only the time and the last onset to 0: the
  spectrum and the peak picker went on from the sound before.

 */
void aubio_onset_reset(aubio_onset_t *o);

/** delete onset detection object

  \param o onset detection object to delete

*/
void del_aubio_onset(aubio_onset_t *o);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_ONSET_H */
