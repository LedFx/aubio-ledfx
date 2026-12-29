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
#include "vecutils.h"
#include "spectral/filterbank.h"
#include "mathutils.h"
#include "spectral/filterbank_priv.h"

/** \brief A structure to store n_filters filters of win_s / 2 + 1 bins */
struct _aubio_filterbank_t {
  uint_t win_s;
  uint_t n_filters;
  fmat_t *filters;
  smpl_t norm;
  smpl_t power;
  fvec_t *powered; /** the input spectrum raised to power, when power != 1 */
  uint_t *start;   /** first bin of each filter with a nonzero coefficient */
  uint_t *stop;    /** one past its last nonzero bin; start == stop if none */
  uint_t spans_valid; /** start and stop match the coefficients */
  uint_t shared;      /** get_coeffs handed out the matrix: read all of it */
};

aubio_filterbank_t *new_aubio_filterbank(uint_t n_filters, uint_t win_s) {
  /* allocate space for filterbank object */
  aubio_filterbank_t *fb = AUBIO_NEW(aubio_filterbank_t);

  if (!fb) {
    goto fail;
  }

  if ((sint_t)n_filters <= 0) {
    AUBIO_ERR("filterbank: n_filters should be > 0, got %d\n", n_filters);
    goto fail;
  }
  if ((sint_t)win_s <= 0) {
    AUBIO_ERR("filterbank: win_s should be > 0, got %d\n", win_s);
    goto fail;
  }
  fb->win_s = win_s;
  fb->n_filters = n_filters;

  /* allocate filter tables, a matrix of height n_filters and of length
   * win_s / 2 + 1 */
  fb->filters = new_fmat(n_filters, win_s / 2 + 1);

  /* scratch space for the powered spectrum, so that the input stays as is */
  fb->powered = new_fvec(win_s / 2 + 1);

  /* the span of nonzero coefficients of each filter, found on first use */
  fb->start = AUBIO_ARRAY(uint_t, n_filters);
  fb->stop = AUBIO_ARRAY(uint_t, n_filters);
  fb->spans_valid = 0;
  fb->shared = 0;

  if (!fb->filters || !fb->powered || !fb->start || !fb->stop) {
    goto fail;
  }

  fb->norm = 1;

  fb->power = 1;

  return fb;
fail:
  if (fb) {
    if (fb->filters)
      del_fmat(fb->filters);
    if (fb->powered)
      del_fvec(fb->powered);
    if (fb->start)
      AUBIO_FREE(fb->start);
    if (fb->stop)
      AUBIO_FREE(fb->stop);
  }
  AUBIO_FREE(fb);
  return NULL;
}

void del_aubio_filterbank(aubio_filterbank_t *fb) {
  if (!fb)
    return;
  del_fmat(fb->filters);
  del_fvec(fb->powered);
  AUBIO_FREE(fb->start);
  AUBIO_FREE(fb->stop);
  AUBIO_FREE(fb);
}

/* Each filter of a filterbank is nonzero over one band of bins, a small part
   of the spectrum for most of them: 24 mel bands up to 350 Hz of a 4096 point
   FFT at 30 kHz cover 48 of its 2049 bins. The filterbank finds the span from
   the first to the last nonzero coefficient of each filter once, after its
   coefficients change, and multiplies the spectrum by that span only. The
   products it skips are those of a zero coefficient, which add nothing to
   the sum, and it adds the others in the same order as before, so a finite
   spectrum gives the same output, bit for bit. A spectrum holding an Inf or
   a NaN outside the band of a filter no longer turns that filter's output
   into a NaN (0 * Inf). */
static void aubio_filterbank_find_spans(aubio_filterbank_t *f) {
  uint_t k;
  const uint_t length = f->filters->length;
  for (k = 0; k < f->filters->height; k++) {
    const smpl_t *row = f->filters->data[k];
    uint_t start = 0, stop = 0;
    if (f->shared) {
      /* the caller may write anywhere in the matrix, at any time */
      stop = length;
    } else {
      while (start < length && row[start] == 0)
        start++;
      stop = length;
      while (stop > start && row[stop - 1] == 0)
        stop--;
    }
    f->start[k] = start;
    f->stop[k] = stop;
  }
  /* while the matrix is shared the spans stay full, and are not re-read */
  f->spans_valid = 1;
}

void aubio_filterbank_do(aubio_filterbank_t *f, const cvec_t *in, fvec_t *out) {
  uint_t k, j, n_bins, n_out;
  // view cvec->norm as fvec->data
  fvec_t tmp;
  tmp.length = in->length;
  tmp.data = in->norm;

  if (f->power != 1) {
    // raise a copy: the input spectrum is const, and the same cvec is often
    // passed on to other filterbanks, onset or pitch objects
    fvec_t powered;
    powered.length = MIN(in->length, f->powered->length);
    powered.data = f->powered->data;
    tmp.length = powered.length;
    fvec_copy(&tmp, &powered);
    fvec_pow(&powered, f->power);
    tmp = powered;
  }

  if (!f->spans_valid) {
    aubio_filterbank_find_spans(f);
  }

  /* bins the input holds, and filters the output has room for */
  n_bins = MIN(tmp.length, f->filters->length);
  n_out = MIN(out->length, f->filters->height);

  for (k = 0; k < n_out; k++) {
    const smpl_t *row = f->filters->data[k];
    uint_t start = f->start[k], stop = MIN(f->stop[k], n_bins);
    if (stop <= start) {
      out->data[k] = 0.;
      continue;
    }
#if defined(HAVE_ACCELERATE)
    aubio_vDSP_dotpr(tmp.data + start, 1, row + start, 1, &(out->data[k]),
                     stop - start);
#elif defined(HAVE_BLAS)
    out->data[k] = aubio_cblas_dot((int)(stop - start), tmp.data + start, 1,
                                   row + start, 1);
#else
    {
      /* accumulated in smpl_t, in order of bins, as fmat_vecmul did */
      smpl_t sum = 0.;
      for (j = start; j < stop; j++) {
        sum += tmp.data[j] * row[j];
      }
      out->data[k] = sum;
    }
#endif
  }
  for (k = n_out; k < out->length; k++) {
    out->data[k] = 0.;
  }
  (void)j;
}

fmat_t *aubio_filterbank_get_coeffs(const aubio_filterbank_t *f) {
  /* the caller may now write through the returned matrix at any time, so
     aubio_filterbank_do reads every coefficient from here on. Filterbanks
     are never const objects, only this argument is (uintptr_t: no cast-qual
     warning). */
  aubio_filterbank_t *fb = (aubio_filterbank_t *)(uintptr_t)f;
  fb->shared = 1;
  fb->spans_valid = 0;
  return f->filters;
}

const fmat_t *aubio_filterbank_peek_coeffs(const aubio_filterbank_t *f) {
  return f->filters;
}

fmat_t *aubio_filterbank_coeffs_to_update(aubio_filterbank_t *f) {
  f->spans_valid = 0;
  return f->filters;
}

uint_t aubio_filterbank_set_coeffs(aubio_filterbank_t *f,
                                   const fmat_t *filter_coeffs) {
  if (!f || !filter_coeffs) {
    return AUBIO_FAIL;
  }
  if (filter_coeffs->height != f->filters->height ||
      filter_coeffs->length != f->filters->length) {
    AUBIO_ERR("filterbank: set_coeffs expected %d x %d coefficients,"
              " got %d x %d\n",
              f->filters->height, f->filters->length, filter_coeffs->height,
              filter_coeffs->length);
    return AUBIO_FAIL;
  }
  fmat_copy(filter_coeffs, f->filters);
  f->spans_valid = 0;
  return AUBIO_OK;
}

uint_t aubio_filterbank_set_norm(aubio_filterbank_t *f, smpl_t norm) {
  if (norm != 0 && norm != 1)
    return AUBIO_FAIL;
  f->norm = norm;
  return AUBIO_OK;
}

smpl_t aubio_filterbank_get_norm(aubio_filterbank_t *f) { return f->norm; }

uint_t aubio_filterbank_set_power(aubio_filterbank_t *f, smpl_t power) {
  f->power = power;
  return AUBIO_OK;
}

smpl_t aubio_filterbank_get_power(aubio_filterbank_t *f) { return f->power; }
