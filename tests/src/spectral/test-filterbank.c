#include <aubio.h>
#include "utils_tests.h"

int main(void) {
  uint_t win_s = 1024;   // window size
  uint_t n_filters = 13; // number of filters

  cvec_t *in_spec = new_cvec(win_s);         // input vector of samples
  fvec_t *out_filters = new_fvec(n_filters); // per-band outputs

  EXPECT_LOGGED(if (new_aubio_filterbank(0, win_s)) return 1);
  EXPECT_LOGGED(if (new_aubio_filterbank(n_filters, 0)) return 1);

  // create filterbank object
  aubio_filterbank_t *o = new_aubio_filterbank(n_filters, win_s);

  smpl_t power = aubio_filterbank_get_power(o);
  smpl_t norm = aubio_filterbank_get_norm(o);
  if (aubio_filterbank_set_power(o, power)) {
    return 1;
  }
  if (aubio_filterbank_set_norm(o, norm)) {
    return 1;
  }
  // refused, and the old values stay
  EXPECT_LOGGED(if (!aubio_filterbank_set_power(o, (smpl_t)NAN)) return 1);
  EXPECT_LOGGED(if (!aubio_filterbank_set_power(o, (smpl_t)INFINITY)) return 1);
  EXPECT_LOGGED(if (!aubio_filterbank_set_norm(o, -1.)) return 1);
  EXPECT_LOGGED(if (!aubio_filterbank_set_norm(o, (smpl_t)NAN)) return 1);
  if (aubio_filterbank_get_power(o) != power ||
      aubio_filterbank_get_norm(o) != norm) {
    return 1;
  }

  // apply filterbank ten times
  uint_t n = 10;
  while (n) {
    aubio_filterbank_do(o, in_spec, out_filters);
    n--;
  }

  // print out filterbank coeffs
  fmat_t *coeffs; // pointer to the coefficients
  coeffs = aubio_filterbank_get_coeffs(o);
  fmat_print(coeffs);

  if (aubio_filterbank_set_coeffs(o, coeffs))
    return 1;
  coeffs = aubio_filterbank_get_coeffs(o);
  fmat_print(coeffs);

  // coefficients of the wrong shape are rejected
  fmat_t *too_tall = new_fmat(n_filters + 1, win_s / 2 + 1);
  fmat_t *too_short = new_fmat(n_filters, win_s / 2);
  if (!too_tall || !too_short) {
    if (too_tall)
      del_fmat(too_tall);
    if (too_short)
      del_fmat(too_short);
    return 1;
  }
  EXPECT_LOGGED(if (!aubio_filterbank_set_coeffs(o, too_tall)) return 1);
  EXPECT_LOGGED(if (!aubio_filterbank_set_coeffs(o, too_short)) return 1);
  del_fmat(too_tall);
  del_fmat(too_short);

  // fvec_print (out_filters);

  // set_power raises a copy of the spectrum: the input, shared with other
  // objects in a pipeline, stays as it was, and calling twice gives the same
  {
    aubio_filterbank_t *p = new_aubio_filterbank(n_filters, win_s);
    cvec_t *spec = new_cvec(win_s);
    fvec_t *first = new_fvec(n_filters);
    uint_t i;
    if (!p || !spec || !first)
      return 1;
    if (aubio_filterbank_set_mel_coeffs(p, 44100., 0., 0.))
      return 1;
    if (aubio_filterbank_set_power(p, 2.))
      return 1;
    cvec_norm_set_all(spec, 2.);
    aubio_filterbank_do(p, spec, first);
    aubio_filterbank_do(p, spec, out_filters);
    for (i = 0; i < spec->length; i++) {
      if (spec->norm[i] != 2.) {
        PRINT_ERR("set_power changed the input spectrum: norm[%d] = %f\n", i,
                  spec->norm[i]);
        return 1;
      }
    }
    for (i = 0; i < n_filters; i++) {
      if (first->data[i] <= 0. || out_filters->data[i] != first->data[i]) {
        PRINT_ERR("set_power: band %d gave %f, then %f\n", i, first->data[i],
                  out_filters->data[i]);
        return 1;
      }
    }
    del_aubio_filterbank(p);
    del_cvec(spec);
    del_fvec(first);
  }

  // clean up
  del_aubio_filterbank(o);
  del_cvec(in_spec);
  del_fvec(out_filters);
  aubio_cleanup();

  return 0;
}
