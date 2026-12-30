/*
  Copyright (C) 2017 Paul Brossier <piem@aubio.org>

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
#include "spectral/dct.h"
#include "spectral/dct_priv.h"
#include "spectral/spectral_priv.h"

#ifdef AUBIO_DCT_ACCELERATE

struct _aubio_dct_accelerate_t {
  uint_t size;
  vDSP_DFT_Setup setup;
  vDSP_DFT_Setup setupInv;
  smpl_t *in, *out; // vDSP works on these, not on the vectors of the caller
};

aubio_dct_accelerate_t *new_aubio_dct_accelerate(uint_t size) {
  aubio_dct_accelerate_t *s = AUBIO_NEW(aubio_dct_accelerate_t);

  if (!s) {
    return NULL;
  }

  if (!aubio_is_vdsp_size(size)) {
    AUBIO_ERR("dct: can only create with sizes f * 2 ** n, where n >= 4 and f"
              " in [1, 3, 5, 15], requested %d\n",
              size);
    goto beach;
  }

  s->setup = vDSP_DCT_CreateSetup(NULL, (vDSP_Length)size, vDSP_DCT_II);
  s->setupInv = vDSP_DCT_CreateSetup(NULL, (vDSP_Length)size, vDSP_DCT_III);
  s->in = aubio_vdsp_array(size);
  s->out = aubio_vdsp_array(size);
  if (!s->setup || !s->setupInv || !s->in || !s->out) {
    goto beach;
  }

  s->size = size;

  return s;

beach:
  del_aubio_dct_accelerate(s);
  return NULL;
}

void del_aubio_dct_accelerate(aubio_dct_accelerate_t *s) {
  if (s->setup)
    vDSP_DFT_DestroySetup(s->setup);
  if (s->setupInv)
    vDSP_DFT_DestroySetup(s->setupInv);
  AUBIO_FREE(s->in);
  AUBIO_FREE(s->out);
  AUBIO_FREE(s);
}

void aubio_dct_accelerate_do(aubio_dct_accelerate_t *s, const fvec_t *input,
                             fvec_t *output) {

  memcpy(s->in, input->data, s->size * sizeof(smpl_t));
  vDSP_DCT_Execute(s->setup, s->in, s->out);

  // apply orthonormal scaling
  output->data[0] = s->out[0] * SQRT((smpl_t)(1. / s->size));
  smpl_t scaler = SQRT((smpl_t)(2. / s->size));

  aubio_vDSP_vsmul(s->out + 1, 1, &scaler, output->data + 1, 1, s->size - 1);
}

void aubio_dct_accelerate_rdo(aubio_dct_accelerate_t *s, const fvec_t *input,
                              fvec_t *output) {

  s->in[0] = input->data[0] / SQRT((smpl_t)(1. / s->size));
  smpl_t scaler = (smpl_t)(1. / (double)SQRT((smpl_t)(2. / s->size)));

  aubio_vDSP_vsmul(input->data + 1, 1, &scaler, s->in + 1, 1, s->size - 1);

  vDSP_DCT_Execute(s->setupInv, s->in, s->out);

  scaler = (smpl_t)(2. / s->size);

  aubio_vDSP_vsmul(s->out, 1, &scaler, output->data, 1, s->size);
}

#endif // AUBIO_DCT_ACCELERATE
