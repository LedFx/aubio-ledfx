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

  Peak picking utilities function

  \example onset/test-peakpicker.c

*/

#ifndef AUBIO_PEAKPICK_H
#define AUBIO_PEAKPICK_H

#ifdef __cplusplus
extern "C" {
#endif

/** peak-picker structure */
typedef struct _aubio_peakpicker_t aubio_peakpicker_t;

/** peak-picker creation function */
aubio_peakpicker_t *new_aubio_peakpicker(void);
/** real time peak picking function */
void aubio_peakpicker_do(aubio_peakpicker_t *p, fvec_t *in, fvec_t *out);
/** forget the input so far: then the picker gives what a new one with the same
 * settings gives. No memory is allocated */
void aubio_peakpicker_reset(aubio_peakpicker_t *p);
/** destroy peak picker structure */
void del_aubio_peakpicker(aubio_peakpicker_t *p);

/** get the thresholded input of the last call, a vector of one value */
fvec_t *aubio_peakpicker_get_thresholded_input(aubio_peakpicker_t *p);
/** set peak picking threshold (default 0.1) */
uint_t aubio_peakpicker_set_threshold(aubio_peakpicker_t *p, smpl_t threshold);
/** get peak picking threshold */
smpl_t aubio_peakpicker_get_threshold(aubio_peakpicker_t *p);

/** switch the low-latency mode on or off

  \param p peak picker
  \param enable 1 to decide on each frame as it comes, 0 for the default
  picker, which smooths over frames after the current one
  \param pre_max frames before the current one that it must be at least
  \param pre_avg frames before the current one in the moving mean
  \param decay factor applied at each frame to the running maximum that
  scales the threshold

  \return 0 if successful, non-zero otherwise: to switch it on, \p pre_avg
  must be 1 or more, \p pre_max at most \p pre_avg, and \p decay above 0 and
  at most 1

  In low-latency mode the threshold is a fraction of the running maximum of
  the input, and an onset is reported on the frame of the peak itself.
  pre_max, pre_avg and decay are ignored when enable is 0.

*/
uint_t aubio_peakpicker_set_low_latency(aubio_peakpicker_t *p, uint_t enable,
                                        uint_t pre_max, uint_t pre_avg,
                                        smpl_t decay);

/** get the mode set with aubio_peakpicker_set_low_latency() */
uint_t aubio_peakpicker_get_low_latency(const aubio_peakpicker_t *p);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_PEAKPICK_H */
