#define AUBIO_UNSTABLE 1

#include <aubio.h>
#include "utils_tests.h"

// NaN, infinity and huge values are in no bin: converting one of them to the
// index is undefined, which a sanitizer (float-cast-overflow) reports. On
// x86-64 the counts were right anyway.
static int test_values_without_a_bin(void) {
  const smpl_t values[] = {
      (smpl_t)-0.,   0,          (smpl_t).5,     1,
      (smpl_t)3.999, 4,          (smpl_t)-1e-30, (smpl_t)-.5,
      NAN,           INFINITY,   -INFINITY,      (smpl_t)1e30,
      (smpl_t)-1e30, (smpl_t)2.5};
  const uint_t length = sizeof(values) / sizeof(values[0]);
  // -0., 0, .5, 1, 3.999 and 2.5; without the two zeros for notnull
  const smpl_t counted = 6, counted_notnull = 4;
  aubio_hist_t *o = new_aubio_hist(0, 4, 4);
  fvec_t *t = new_fvec(length);
  uint_t i, k, err = 0;
  if (!o || !t)
    return 1;
  for (k = 0; k < 2; k++) {
    for (i = 0; i < length; i++)
      t->data[i] = values[i];
    if (k == 0)
      aubio_hist_do(o, t);
    else
      aubio_hist_do_notnull(o, t);
    if (aubio_hist_mean(o) * 4 != (k == 0 ? counted : counted_notnull)) {
      PRINT_ERR("hist %d: counted %f\n", k, (double)aubio_hist_mean(o) * 4);
      err = 1;
    }
  }
  // the range comes from the values: with 2^100 among them, the ordinary ones
  // share the first bin, the smallest is 0 there and so not counted, and the
  // largest is just past the last bin
  t->length = 4;
  t->data[0] = 1;
  t->data[1] = 2;
  t->data[3] = 3;
  t->data[2] = (smpl_t)1267650600228229401496703205376.;
  aubio_hist_dyn_notnull(o, t);
  if (aubio_hist_mean(o) * 4 != 2) {
    PRINT_ERR("dyn: counted %f\n", (double)aubio_hist_mean(o) * 4);
    err = 1;
  }
  // NaN or infinity leaves no usable range: nothing may be read or written
  // outside the bins
  for (k = 0; k < 2; k++) {
    t->data[0] = 1;
    t->data[1] = 2;
    t->data[2] = k ? NAN : INFINITY;
    t->data[3] = 3;
    aubio_hist_dyn_notnull(o, t);
    if (!(aubio_hist_mean(o) * 4 <= 4))
      err = 1;
  }
  t->length = length;
  del_aubio_hist(o);
  del_fvec(t);
  return err;
}

int main(void) {
  uint_t length;
  if (test_values_without_a_bin())
    return 1;
  for (length = 1; length < 10; length++) {
    aubio_hist_t *o = new_aubio_hist(0, 1, length);
    fvec_t *t = new_aubio_window("hanning", length);
    aubio_hist_do(o, t);
    fvec_print(t);
    aubio_hist_do_notnull(o, t);
    fvec_print(t);
    aubio_hist_dyn_notnull(o, t);
    fvec_print(t);
    del_fvec(t);
    t = new_aubio_window("hanningz", length);
    aubio_hist_do(o, t);
    fvec_print(t);
    aubio_hist_do_notnull(o, t);
    fvec_print(t);
    aubio_hist_dyn_notnull(o, t);
    fvec_print(t);
    del_aubio_hist(o);
    del_fvec(t);
  }
  if (new_aubio_hist(0, 1, 0))
    return 1;
  return 0;
}
