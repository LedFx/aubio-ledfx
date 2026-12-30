#include <aubio.h>
#include "utils_tests.h"

int main(void) {
  uint_t win_s = 16; // window size
  uint_t impulse_at = win_s / 2;
  fvec_t *in = new_fvec(win_s);  // input buffer
  fvec_t *out = new_fvec(win_s); // input buffer

  aubio_filter_t *o = new_aubio_filter_c_weighting(44100);

  if (new_aubio_filter(0))
    return 1;

  EXPECT_LOGGED(if (new_aubio_filter(1024)) return 1);

  if (aubio_filter_get_samplerate(o) != 44100)
    return 1;

  EXPECT_LOGGED(if (aubio_filter_set_c_weighting(o, -1) == 0) return 1);

  EXPECT_LOGGED(if (aubio_filter_set_c_weighting(0, 32000) == 0) return 1);

  in->data[impulse_at] = 0.5;
  fvec_print(in);
  aubio_filter_do(o, in);
  fvec_print(in);
  del_aubio_filter(o);

  o = new_aubio_filter_a_weighting(32000);

  EXPECT_LOGGED(if (aubio_filter_set_a_weighting(o, -1) == 0) return 1);

  EXPECT_LOGGED(if (aubio_filter_set_a_weighting(0, 32000) == 0) return 1);

  in->data[impulse_at] = 0.5;
  fvec_print(in);
  aubio_filter_do_outplace(o, in, out);
  fvec_print(out);

  // an output of another length is refused, and neither it nor the memory of
  // the filter changes
  {
    fvec_t *other = new_fvec(win_s - 1), *again = new_fvec(win_s);
    uint_t i;
    if (!other || !again)
      return 1;
    fvec_set_all(other, .25);
    aubio_filter_do_reset(o);
    EXPECT_LOGGED(aubio_filter_do_outplace(o, in, other));
    aubio_filter_do_outplace(o, in, again);
    for (i = 0; i < win_s; i++) {
      if (again->data[i] != out->data[i] ||
          (i < other->length && other->data[i] != .25)) {
        PRINT_ERR("an output of another length was filtered\n");
        return 1;
      }
    }
    del_fvec(other);
    del_fvec(again);
  }

  aubio_filter_set_a_weighting(o, 32000);
  in->data[impulse_at] = 0.5;
  fvec_print(in);
  aubio_filter_do_filtfilt(o, in, out);
  fvec_print(out);

  del_fvec(in);
  del_fvec(out);
  del_aubio_filter(o);
  aubio_cleanup();

  return 0;
}
