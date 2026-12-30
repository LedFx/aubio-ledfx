/*
  Copyright (C) 2018 Paul Brossier <piem@aubio.org>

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
#include "spectral/dct.h"
#include "spectral/dct_priv.h"

struct _aubio_dct_plain_t {
  /** DCT type II orthonormal transform, size * size. The type III one is its
   * transpose */
  fmat_t *dct_coeffs;
  fvec_t *column; /** of dct_coeffs, for a dot product */
};

aubio_dct_plain_t *new_aubio_dct_plain(uint_t size) {
  aubio_dct_plain_t *s = AUBIO_NEW(aubio_dct_plain_t);

  if (!s) {
    return NULL;
  }
  uint_t i, j;
  double scaling;
  if (aubio_is_power_of_two(size) == 1 && size > 16) {
    AUBIO_WRN("dct_plain: using plain dct but size %d is a power of two\n",
              size);
  }
  if ((sint_t)size <= 0) {
    AUBIO_ERR("dct_plain: can only create with size > 0, requested %d\n", size);
    goto failure;
  }

  s->dct_coeffs = new_fmat(size, size);
  s->column = new_fvec(size);
  if (!s->dct_coeffs || !s->column) {
    goto failure;
  }

  /* compute DCT type-II transformation matrix
     dct_coeffs[j][i] = cos ( j * (i+.5) * PI / size )
  */
  scaling = sqrt(2. / size);
  for (i = 0; i < size; i++) {
    for (j = 1; j < size; j++) {
      s->dct_coeffs->data[j][i] =
          (smpl_t)(scaling * cos(j * (i + 0.5) * PI / size));
    }
    s->dct_coeffs->data[0][i] = (smpl_t)(1. / sqrt(size));
  }

  return s;
failure:
  del_aubio_dct_plain(s);
  return NULL;
}

void del_aubio_dct_plain(aubio_dct_plain_t *s) {
  if (s->dct_coeffs)
    del_fmat(s->dct_coeffs);
  if (s->column)
    del_fvec(s->column);
  AUBIO_FREE(s);
}

void aubio_dct_plain_do(aubio_dct_plain_t *s, const fvec_t *input,
                        fvec_t *output) {
  fmat_vecmul(s->dct_coeffs, input, output);
}

void aubio_dct_plain_rdo(aubio_dct_plain_t *s, const fvec_t *input,
                         fvec_t *output) {
  /* fmat_vecmul with the transpose: the same sums in the same order */
  const uint_t size = s->dct_coeffs->length;
  smpl_t *const *coeffs = s->dct_coeffs->data;
  uint_t j, k;
#if !defined(HAVE_ACCELERATE) && !defined(HAVE_BLAS)
  fvec_zeros(output);
  for (j = 0; j < size; j++) {
    for (k = 0; k < size; k++) {
      output->data[k] += input->data[j] * coeffs[j][k];
    }
  }
#else
  for (k = 0; k < size; k++) {
    for (j = 0; j < size; j++) {
      s->column->data[j] = coeffs[j][k];
    }
#if defined(HAVE_ACCELERATE)
    aubio_vDSP_dotpr(input->data, 1, s->column->data, 1, &output->data[k],
                     size);
#else
    output->data[k] =
        aubio_cblas_dot((int)size, input->data, 1, s->column->data, 1);
#endif
  }
#endif
}
