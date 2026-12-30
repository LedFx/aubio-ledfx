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

  Private: what aubio_onset_t tells the low-latency peak picker about the
  sound, so that neither a lone spike nor louder music before holds its
  threshold up. Not installed (see src/meson.build).

*/

#ifndef AUBIO_PEAKPICKER_PRIV_H
#define AUBIO_PEAKPICKER_PRIV_H

#include "fvec.h"
#include "onset/peakpicker.h"

#ifdef __cplusplus
extern "C" {
#endif

/** let the low-latency picker forget a lone spike and louder music before

  \param p peak picker
  \param hold frames without anything near the running maximum after which
  the peak that set it may be a lone spike, 0 to never forget one
  \param settle frames after a peak that still hold some of it, less than
  hold
  \param gap frames before a peak that may belong to its attack
  \param forget frames that must all be much quieter than the loudest before
  them for the louder music to be forgotten, more than settle, or 0 to never
  forget it

  \return 0 if successful, non-zero otherwise, and then nothing has changed

  See aubio_peakpicker_forget_spike and
  aubio_peakpicker_forget_louder_music in peakpicker.c. Off until this is
  called. It only acts in low-latency mode, and may be set before it.

*/
uint_t aubio_peakpicker_set_spike_recovery(aubio_peakpicker_t *p, uint_t hold,
                                           uint_t settle, uint_t gap,
                                           uint_t forget);

/** let an onset hide weaker ones right after it from the low-latency picker

  \param p peak picker
  \param decay after an onset, the threshold is higher by as much as the onset
  stood out from the frames before it, times this factor at each frame: 0 or
  more and below 1, 0 for nothing

  \return 0 if successful, non-zero otherwise, and then nothing has changed

  Off until this is called. It only acts in low-latency mode, and may be set
  before it.

*/
uint_t aubio_peakpicker_set_masking(aubio_peakpicker_t *p, smpl_t decay);

/** leave the current frame out of the moving mean of the low-latency picker

  \param p peak picker
  \param frames how many frames before the current one to take the mean of, at
  most the pre_avg of the mode, or 0 for the mean of those pre_avg frames and
  the current one

  Off until this is called. It may be set before the low-latency mode.

*/
void aubio_peakpicker_set_mean_before(aubio_peakpicker_t *p, uint_t frames);

/** aubio_peakpicker_do, with the power of the input this frame is from */
void aubio_peakpicker_do_level(aubio_peakpicker_t *p, fvec_t *in, smpl_t level,
                               fvec_t *out);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_PEAKPICKER_PRIV_H */
