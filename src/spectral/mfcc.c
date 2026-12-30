/*
  Copyright (C) 2007-2009 Paul Brossier <piem@aubio.org>
                      and Amaury Hazan <ahazan@iua.upf.edu>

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
#include "fmat.h"
#include "cvec.h"
#include "mathutils.h"
#include "vecutils.h"
#include "spectral/fft.h"
#include "spectral/filterbank.h"
#include "spectral/filterbank_mel.h"
#include "spectral/dct.h"
#include "spectral/mfcc.h"

/** Internal structure for mfcc object */

struct _aubio_mfcc_t {
  uint_t win_s;           /** grain length */
  uint_t samplerate;      /** sample rate (needed?) */
  aubio_filterbank_t *fb; /** filter bank */
  fvec_t *in_dct;         /** input buffer for dct * [n_filters] */
  aubio_dct_t *dct;       /** dct object */
  fvec_t *output;         /** dct output */
  smpl_t scale;
};

aubio_mfcc_t *new_aubio_mfcc(uint_t win_s, uint_t n_filters, uint_t n_coeffs,
                             uint_t samplerate) {

  /* allocate space for mfcc object */
  aubio_mfcc_t *mfcc = AUBIO_NEW(aubio_mfcc_t);

  if (!mfcc) {
    goto failure;
  }

  if ((sint_t)n_coeffs <= 0) {
    AUBIO_ERR("mfcc: n_coeffs should be > 0, got %d\n", n_coeffs);
    goto failure;
  }
  if ((sint_t)samplerate <= 0) {
    AUBIO_ERR("mfcc: samplerate should be > 0, got %d\n", samplerate);
    goto failure;
  }
  if ((sint_t)n_filters > 0 && n_coeffs > n_filters) {
    AUBIO_ERR("mfcc: n_coeffs (%d) is larger than n_filters (%d)\n", n_coeffs,
              n_filters);
    goto failure;
  }

  mfcc->win_s = win_s;
  mfcc->samplerate = samplerate;

  /* filterbank allocation */
  mfcc->fb = new_aubio_filterbank(n_filters, mfcc->win_s);

  if (!mfcc->fb)
    goto failure;

  if (n_filters == 40) {
    if (aubio_filterbank_set_mel_coeffs_slaney(mfcc->fb, (smpl_t)samplerate))
      goto failure;
  } else {
    if (aubio_filterbank_set_mel_coeffs(mfcc->fb, (smpl_t)samplerate, 0,
                                        (smpl_t)samplerate / 2))
      goto failure;
  }

  /* allocating buffers */
  mfcc->in_dct = new_fvec(n_filters);

  mfcc->dct = new_aubio_dct(n_filters);
  mfcc->output = new_fvec(n_filters);

  if (!mfcc->in_dct || !mfcc->dct || !mfcc->output)
    goto failure;

  mfcc->scale = 1.;

  return mfcc;

failure:
  del_aubio_mfcc(mfcc);
  return NULL;
}

void del_aubio_mfcc(aubio_mfcc_t *mf) {
  if (!mf)
    return;
  if (mf->fb)
    del_aubio_filterbank(mf->fb);
  if (mf->in_dct)
    del_fvec(mf->in_dct);
  if (mf->dct)
    del_aubio_dct(mf->dct);
  if (mf->output)
    del_fvec(mf->output);
  AUBIO_FREE(mf);
}

void aubio_mfcc_do(aubio_mfcc_t *mf, const cvec_t *in, fvec_t *out) {
  fvec_t tmp, dst;

  /* compute filterbank */
  aubio_filterbank_do(mf->fb, in, mf->in_dct);

  /* compute log10 */
  fvec_log10(mf->in_dct);

  if (mf->scale != 1)
    fvec_mul(mf->in_dct, mf->scale);

  /* compute mfccs */
  aubio_dct_do(mf->dct, mf->in_dct, mf->output);
  // copy only first n_coeffs elements, never more than the dct computed
  tmp.data = mf->output->data;
  dst.data = out->data;
  tmp.length = dst.length = MIN(out->length, mf->output->length);
  fvec_copy(&tmp, &dst);

  return;
}

static uint_t aubio_mfcc_is_finite(smpl_t value, const char_t *name) {
  if (!isfinite(value)) {
    AUBIO_ERR("mfcc: %s should be finite, got %g\n", name, (double)value);
    return 0;
  }
  return 1;
}

uint_t aubio_mfcc_set_power(aubio_mfcc_t *mf, smpl_t power) {
  if (!aubio_mfcc_is_finite(power, "power")) {
    return AUBIO_FAIL;
  }
  return aubio_filterbank_set_power(mf->fb, power);
}

smpl_t aubio_mfcc_get_power(aubio_mfcc_t *mf) {
  return aubio_filterbank_get_power(mf->fb);
}

uint_t aubio_mfcc_set_scale(aubio_mfcc_t *mf, smpl_t scale) {
  if (!aubio_mfcc_is_finite(scale, "scale")) {
    return AUBIO_FAIL;
  }
  mf->scale = scale;
  return AUBIO_OK;
}

smpl_t aubio_mfcc_get_scale(aubio_mfcc_t *mf) { return mf->scale; }

uint_t aubio_mfcc_set_mel_coeffs(aubio_mfcc_t *mf, smpl_t freq_min,
                                 smpl_t freq_max) {
  return aubio_filterbank_set_mel_coeffs(mf->fb, (smpl_t)mf->samplerate,
                                         freq_min, freq_max);
}

uint_t aubio_mfcc_set_mel_coeffs_htk(aubio_mfcc_t *mf, smpl_t freq_min,
                                     smpl_t freq_max) {
  return aubio_filterbank_set_mel_coeffs_htk(mf->fb, (smpl_t)mf->samplerate,
                                             freq_min, freq_max);
}

uint_t aubio_mfcc_set_mel_coeffs_slaney(aubio_mfcc_t *mf) {
  return aubio_filterbank_set_mel_coeffs_slaney(mf->fb, (smpl_t)mf->samplerate);
}
