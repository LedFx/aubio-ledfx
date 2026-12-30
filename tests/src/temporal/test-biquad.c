#include <aubio.h>
#include "utils_tests.h"

/* a coefficient that isn't a finite number is refused, and the filter stays as
 * it was */
static int test_refused_coefficients(aubio_filter_t *o) {
  const lsmp_t bad[] = {(lsmp_t)NAN, (lsmp_t)INFINITY, (lsmp_t)-INFINITY};
  const lvec_t *b = aubio_filter_get_feedforward(o);
  const lvec_t *a = aubio_filter_get_feedback(o);
  uint_t i, j;
  for (i = 0; i < 5; i++) {
    for (j = 0; j < 3; j++) {
      lsmp_t c[5] = {.5, .5, .5, .5, .5};
      c[i] = bad[j];
      EXPECT_LOGGED(if (!aubio_filter_set_biquad(o, c[0], c[1], c[2], c[3],
                                                 c[4])) return 1);
      EXPECT_LOGGED(
          if (new_aubio_filter_biquad(c[0], c[1], c[2], c[3], c[4])) return 1);
    }
  }
  return b->data[0] != 0.3 || b->data[1] != 0.2 || b->data[2] != 0.1 ||
         a->data[0] != 1. || a->data[1] != 0.2 || a->data[2] != 0.3;
}

int main(void) {
  uint_t win_s = 64; // window size

  // create biquad filter with `b0`, `b1`, `b2`, `a1`, `a2`
  aubio_filter_t *o = new_aubio_filter_biquad(0.3, 0.2, 0.1, 0.2, 0.3);

  fvec_t *in_vec = new_fvec(win_s);  // input buffer
  fvec_t *tmp_vec = new_fvec(win_s); // temporary buffer
  fvec_t *out_vec = new_fvec(win_s); // output buffer

  if (test_refused_coefficients(o))
    return 1;

  uint_t times = 100;
  while (times--) {
    // copy to out, then filter out
    aubio_filter_do_outplace(o, in_vec, out_vec);
    // in-place filtering
    aubio_filter_do(o, in_vec);
    // in-place filtering
    aubio_filter_do_filtfilt(o, in_vec, out_vec);
    fvec_print(in_vec);
  }

  // memory clean-up, one for each new
  del_aubio_filter(o);
  del_fvec(in_vec);
  del_fvec(tmp_vec);
  del_fvec(out_vec);

  return 0;
}
