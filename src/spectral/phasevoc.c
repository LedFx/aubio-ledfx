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

#include "aubio_priv.h"
#include "fvec.h"
#include "cvec.h"
#include "mathutils.h"
#include "spectral/fft.h"
#include "spectral/phasevoc.h"
#include "spectral/spectral_priv.h"

/** phasevocoder internal object */
struct _aubio_pvoc_t {
  uint_t win_s;        /** grain length */
  uint_t hop_s;        /** overlap step */
  aubio_fft_t *fft;    /** fft object */
  fvec_t *data;        /** current input grain, [win_s] frames */
  fvec_t *dataold;     /** memory of past grain, [win_s-hop_s] frames */
  fvec_t *synth;       /** current output grain, [win_s] frames */
  fvec_t *synthold;    /** memory of past grain, [win_s-hop_s] frames */
  fvec_t *w;           /** grain window [win_s] */
  uint_t start;        /** where to start additive synthesis */
  uint_t end;          /** where to end it */
  smpl_t scale;        /** scaling factor for synthesis */
  uint_t end_datasize; /** size of memory to end */
  uint_t hop_datasize; /** size of memory to hop_s */
  uint_t valid;        /** the last block was used, not read as silence */
};

/** returns data and dataold slided by hop_s */
static void aubio_pvoc_swapbuffers(aubio_pvoc_t *pv, const fvec_t *new);

/** do additive synthesis from 'old' and 'cur' */
static void aubio_pvoc_addsynth(aubio_pvoc_t *pv, fvec_t *synthnew);

/* 1 if rdo weights its grains with the window too: above 50 % overlap. At 50 %
 * the default window sums to a constant without it */
static uint_t aubio_pvoc_weights_synthesis(const aubio_pvoc_t *pv) {
  return pv->hop_s * 2 < pv->win_s;
}

/* The gain of rdo. A sample of the input is in a grain every hop_s samples, each
 * time weighted by another value of the window, or by its square. So it comes
 * back times the sum of these, which is sum / hop_s on average over a hop, where
 * sum is that of the window or its squares. */
static void aubio_pvoc_set_scale(aubio_pvoc_t *pv, const char_t *window) {
  const uint_t squared = aubio_pvoc_weights_synthesis(pv);
  double sum = 0.;
  if (strcmp(window, "hanningz") == 0 || strcmp(window, "hanning") == 0 ||
      strcmp(window, "default") == 0) {
    /* exact, as the values of the window are rounded */
    sum = squared ? 3. * pv->win_s / 8. : pv->win_s / 2.;
  } else {
    uint_t i;
    for (i = 0; i < pv->win_s; i++) {
      const double w = (double)pv->w->data[i];
      sum += squared ? w * w : w;
    }
  }
  pv->scale = sum > 0 ? (smpl_t)(pv->hop_s / sum) : 0;
}

/* slide, window and shift the analysis frame, ready for the fft */
static void aubio_pvoc_frame(aubio_pvoc_t *pv, const fvec_t *datanew) {
  /* slide  */
  aubio_pvoc_swapbuffers(pv, datanew);
  /* windowing */
  fvec_weight(pv->data, pv->w);
  /* shift */
  fvec_shift(pv->data);
}

/* checked before anything changes: the fft refuses a spectrum of another
 * length, and the frame would have slid already */
static uint_t aubio_pvoc_check_grain(const aubio_pvoc_t *pv,
                                     const fvec_t *block,
                                     const cvec_t *fftgrain, uint_t exact) {
  const uint_t bins = pv->win_s / 2 + 1;
  if (fftgrain->length < bins || (exact && fftgrain->length != bins)) {
    AUBIO_ERR("pvoc: expected a spectrum of %s%d bins, got %d\n",
              exact ? "" : "at least ", bins, fftgrain->length);
    return AUBIO_FAIL;
  }
  if (block->length < pv->hop_s) {
    AUBIO_ERR("pvoc: expected a block of at least %d samples, got %d\n",
              pv->hop_s, block->length);
    return AUBIO_FAIL;
  }
  return AUBIO_OK;
}

void aubio_pvoc_do(aubio_pvoc_t *pv, const fvec_t *datanew, cvec_t *fftgrain) {
  if (aubio_pvoc_check_grain(pv, datanew, fftgrain, 1))
    return;
  aubio_pvoc_frame(pv, datanew);
  /* calculate fft */
  aubio_fft_do(pv->fft, pv->data, fftgrain);
}

void aubio_pvoc_do_norm(aubio_pvoc_t *pv, const fvec_t *datanew,
                        cvec_t *fftgrain) {
  if (aubio_pvoc_check_grain(pv, datanew, fftgrain, 1))
    return;
  aubio_pvoc_frame(pv, datanew);
  /* calculate fft, magnitudes only */
  aubio_fft_do_norm(pv->fft, pv->data, fftgrain);
}

void aubio_pvoc_rdo(aubio_pvoc_t *pv, cvec_t *fftgrain, fvec_t *synthnew) {
  if (aubio_pvoc_check_grain(pv, synthnew, fftgrain, 0))
    return;
  /* calculate rfft */
  aubio_fft_rdo(pv->fft, fftgrain, pv->synth);
  /* unshift */
  fvec_ishift(pv->synth);
  /* windowing */
  if (aubio_pvoc_weights_synthesis(pv)) {
    fvec_weight(pv->synth, pv->w);
  }
  /* additive synthesis */
  aubio_pvoc_addsynth(pv, synthnew);
}

aubio_pvoc_t *new_aubio_pvoc(uint_t win_s, uint_t hop_s) {
  aubio_pvoc_t *pv = AUBIO_NEW(aubio_pvoc_t);

  if (!pv) {
    return NULL;
  }

  if ((sint_t)hop_s < 1) {
    AUBIO_ERR("pvoc: got hop_size %d, but can not be < 1\n", hop_s);
    goto beach;
  } else if ((sint_t)win_s < 2) {
    AUBIO_ERR("pvoc: got buffer_size %d, but can not be < 2\n", win_s);
    goto beach;
  } else if (win_s < hop_s) {
    AUBIO_ERR("pvoc: hop size (%d) is larger than win size (%d)\n", hop_s,
              win_s);
    goto beach;
  }

  pv->fft = new_aubio_fft(win_s);
  if (pv->fft == NULL) {
    goto beach;
  }

  /* remember old */
  pv->data = new_fvec(win_s);
  pv->synth = new_fvec(win_s);

  /* new input output */
  if (win_s > hop_s) {
    pv->dataold = new_fvec(win_s - hop_s);
    pv->synthold = new_fvec(win_s - hop_s);
  } else {
    pv->dataold = new_fvec(1);
    pv->synthold = new_fvec(1);
  }
  pv->w = new_aubio_window("hanningz", win_s);
  if (!pv->data || !pv->synth || !pv->dataold || !pv->synthold || !pv->w) {
    goto beach;
  }

  pv->hop_s = hop_s;
  pv->win_s = win_s;

  /* less than 50% overlap, overlap anyway */
  if (win_s < 2 * hop_s)
    pv->start = 0;
  /* 50% overlap or more, reset latest grain trail */
  else
    pv->start = win_s - hop_s - hop_s;

  if (win_s > hop_s)
    pv->end = win_s - hop_s;
  else
    pv->end = 0;

  pv->end_datasize = pv->end * sizeof(smpl_t);
  pv->hop_datasize = pv->hop_s * sizeof(smpl_t);

  aubio_pvoc_set_scale(pv, "hanningz");

  return pv;

beach:
  del_aubio_pvoc(pv);
  return NULL;
}

uint_t aubio_pvoc_set_window(aubio_pvoc_t *pv, const char_t *window) {
  if (fvec_set_window(pv->w, window))
    return AUBIO_FAIL;
  aubio_pvoc_set_scale(pv, window);
  return AUBIO_OK;
}

void del_aubio_pvoc(aubio_pvoc_t *pv) {
  if (!pv)
    return;
  del_fvec(pv->data);
  del_fvec(pv->synth);
  del_fvec(pv->dataold);
  del_fvec(pv->synthold);
  del_fvec(pv->w);
  del_aubio_fft(pv->fft);
  AUBIO_FREE(pv);
}

/* A new block with a sample that is not finite, or farther from 0 than this,
 * is read as silence. Audio is within -1 to 1, and even scaled to 32 bit
 * integers it stays below; a driver or a bad cast can give infinities, NaN
 * or 1e30. One such value would stay in the running means, peaks and
 * recursive filters computed from the spectra: tempo gave no beats at all
 * after it, and drums and onset no hits. */
#define AUBIO_PVOC_INPUT_MAX ((smpl_t)1e10)

static uint_t aubio_pvoc_is_valid(const smpl_t *x, uint_t length) {
  uint_t i, bad = 0;
  /* also true of NaN */
  for (i = 0; i < length; i++)
    bad |= !(ABS(x[i]) <= AUBIO_PVOC_INPUT_MAX);
  return !bad;
}

uint_t aubio_pvoc_input_was_valid(const aubio_pvoc_t *pv) { return pv->valid; }

void aubio_pvoc_reset(aubio_pvoc_t *pv) {
  /* data and synth are written anew at each frame */
  fvec_zeros(pv->dataold);
  fvec_zeros(pv->synthold);
  pv->valid = 0;
}

static void aubio_pvoc_swapbuffers(aubio_pvoc_t *pv, const fvec_t *new) {
  /* some convenience pointers */
  smpl_t *data = pv->data->data;
  smpl_t *dataold = pv->dataold->data;
  smpl_t *datanew = new->data;
  uint_t i, valid = aubio_pvoc_is_valid(datanew, pv->hop_s);
  pv->valid = valid;
#ifndef HAVE_MEMCPY_HACKS
  for (i = 0; i < pv->end; i++)
    data[i] = dataold[i];
  for (i = 0; i < pv->hop_s; i++)
    data[pv->end + i] = valid ? datanew[i] : 0;
  for (i = 0; i < pv->end; i++)
    dataold[i] = data[i + pv->hop_s];
#else
  memcpy(data, dataold, pv->end_datasize);
  data += pv->end;
  if (valid) {
    memcpy(data, datanew, pv->hop_datasize);
  } else {
    for (i = 0; i < pv->hop_s; i++)
      data[i] = 0;
  }
  data -= pv->end;
  data += pv->hop_s;
  memcpy(dataold, data, pv->end_datasize);
#endif
}

static void aubio_pvoc_addsynth(aubio_pvoc_t *pv, fvec_t *synth_new) {
  uint_t i;
  /* some convenience pointers */
  smpl_t *synth = pv->synth->data;
  smpl_t *synthold = pv->synthold->data;
  smpl_t *synthnew = synth_new->data;

  /* put new result in synthnew */
  for (i = 0; i < pv->hop_s; i++)
    synthnew[i] = synth[i] * pv->scale;

  /* no overlap, nothing else to do */
  if (pv->end == 0)
    return;

  /* add new synth to old one; synthold holds the end = win_s - hop_s
     samples still overlapping, fewer than hop_s when hop_s > win_s / 2 */
  for (i = 0; i < MIN(pv->hop_s, pv->end); i++)
    synthnew[i] += synthold[i];

  /* shift synthold */
  for (i = 0; i < pv->start; i++)
    synthold[i] = synthold[i + pv->hop_s];

  /* erase last frame in synthold */
  for (i = pv->start; i < pv->end; i++)
    synthold[i] = 0.;

  /* additive synth */
  for (i = 0; i < pv->end; i++)
    synthold[i] += synth[i + pv->hop_s] * pv->scale;
}

uint_t aubio_pvoc_get_win(aubio_pvoc_t *pv) { return pv->win_s; }

uint_t aubio_pvoc_get_hop(aubio_pvoc_t *pv) { return pv->hop_s; }
