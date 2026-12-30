/*
  Copyright (C) 2004, 2005  Mario Lang <mlang@delysid.org>
  Copyright (C) 2003-2009 Paul Brossier <piem@aubio.org>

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

#include "aubio_priv.h"
#include "fvec.h"
#include "pitch/pitchschmitt.h"

static smpl_t aubio_schmittS16LE(aubio_pitchschmitt_t *p, uint_t nframes,
                                 signed short int *indata);

struct _aubio_pitchschmitt_t {
  uint_t blockSize;
  signed short int *schmittBuffer;
  signed short int *schmittPointer;
  signed short int *buf;
};

aubio_pitchschmitt_t *new_aubio_pitchschmitt(uint_t size) {
  aubio_pitchschmitt_t *p;

  if (size < 1) {
    AUBIO_ERR("pitchschmitt: got buffer_size %d, but can not be < 1\n", size);
    return NULL;
  }

  p = AUBIO_NEW(aubio_pitchschmitt_t);
  if (!p) {
    return NULL;
  }
  p->blockSize = size;
  p->schmittBuffer = AUBIO_ARRAY(signed short int, p->blockSize);
  p->buf = AUBIO_ARRAY(signed short int, p->blockSize);
  if (!p->schmittBuffer || !p->buf) {
    del_aubio_pitchschmitt(p);
    return NULL;
  }
  p->schmittPointer = p->schmittBuffer;
  return p;
}

void aubio_pitchschmitt_do(aubio_pitchschmitt_t *p, const fvec_t *input,
                           fvec_t *output) {
  uint_t j, nans = 0;
  /* p->buf holds blockSize samples. Fewer are fine: they are gathered until
   * there is a block of them */
  if (input->length > p->blockSize) {
    AUBIO_ERR("pitchschmitt: expected an input of at most %d, got %d\n",
              p->blockSize, input->length);
    output->data[0] = 0;
    return;
  }
  for (j = 0; j < input->length; j++) {
    // to 16 bits, clipping: a full-scale 1. would overflow a short
    smpl_t v = input->data[j] * 32768;
    nans |= v != v;
    /* NaN fails both comparisons, so it is never converted */
    p->buf[j] =
        (signed short int)(v > 32767 ? 32767 : (v >= -32768 ? v : -32768));
  }
  /* NaN counts as 0. Done apart, as in the loop above it costs a tenth of the
   * whole detection */
  if (nans) {
    for (j = 0; j < input->length; j++) {
      if (input->data[j] != input->data[j])
        p->buf[j] = 0;
    }
  }
  output->data[0] = aubio_schmittS16LE(p, input->length, p->buf);
}

static smpl_t aubio_schmittS16LE(aubio_pitchschmitt_t *p, uint_t nframes,
                                 signed short int *indata) {
  uint_t i, j;
  uint_t blockSize = p->blockSize;
  signed short int *schmittBuffer = p->schmittBuffer;
  signed short int *schmittPointer = p->schmittPointer;

  smpl_t period = 0;
  const double trigfact = 0.6;

  for (i = 0; i < nframes; i++) {
    *schmittPointer++ = indata[i];
    if (schmittPointer - schmittBuffer >= (sint_t)blockSize) {
      sint_t endpoint, startpoint, t1, t2, A1, A2, tc, schmittTriggered;

      schmittPointer = schmittBuffer;

      for (j = 0, A1 = 0, A2 = 0; j < blockSize; j++) {
        if (schmittBuffer[j] > 0 && A1 < schmittBuffer[j])
          A1 = schmittBuffer[j];
        if (schmittBuffer[j] < 0 && A2 < -schmittBuffer[j])
          A2 = -schmittBuffer[j];
      }
      t1 = (sint_t)(A1 * trigfact + 0.5);
      t2 = -(sint_t)(A2 * trigfact + 0.5);
      startpoint = 0;
      for (j = 1; j < blockSize && schmittBuffer[j] <= t1; j++)
        ;
      for (; j < blockSize - 1 &&
             !(schmittBuffer[j] >= t2 && schmittBuffer[j + 1] < t2);
           j++)
        ;
      startpoint = (sint_t)j;
      schmittTriggered = 0;
      endpoint = startpoint + 1;
      for (j = (uint_t)startpoint, tc = 0; j < blockSize - 1; j++) {
        if (!schmittTriggered) {
          schmittTriggered = (schmittBuffer[j] >= t1);
        } else if (schmittBuffer[j] >= t2 && schmittBuffer[j + 1] < t2) {
          endpoint = (sint_t)j;
          tc++;
          schmittTriggered = 0;
        }
      }
      if ((endpoint > startpoint) && (tc > 0)) {
        period = (smpl_t)(endpoint - startpoint) / (smpl_t)tc;
      }
    }
  }

  p->schmittBuffer = schmittBuffer;
  p->schmittPointer = schmittPointer;
  return period;
}

void aubio_pitchschmitt_reset(aubio_pitchschmitt_t *p) {
  /* it is read only once it has been filled */
  p->schmittPointer = p->schmittBuffer;
}

void del_aubio_pitchschmitt(aubio_pitchschmitt_t *p) {
  if (!p)
    return;
  AUBIO_FREE(p->schmittBuffer);
  AUBIO_FREE(p->buf);
  AUBIO_FREE(p);
}
