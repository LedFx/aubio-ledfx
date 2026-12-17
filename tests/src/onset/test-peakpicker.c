#define AUBIO_UNSTABLE 1

#include <aubio.h>
#include "utils_tests.h"

static int test_low_latency (void);

int main (void)
{
  uint_t win_s = 1024; // window size
  fvec_t * in = new_fvec (win_s); // input buffer
  fvec_t * out = new_fvec (1); // input buffer
  aubio_peakpicker_t * o = new_aubio_peakpicker();
  aubio_peakpicker_set_threshold (o, (smpl_t)0.3);

  aubio_peakpicker_do(o, in, out);
  aubio_peakpicker_do(o, in, out);
  aubio_peakpicker_do(o, in, out);
  aubio_peakpicker_do(o, in, out);

  del_aubio_peakpicker(o);
  del_fvec(out);
  del_fvec(in);
  return test_low_latency ();
}

// the low-latency mode reports a peak on the frame that holds it; the
// default picker reports it two frames later
static int test_low_latency (void)
{
  const double values[] = { 0, 0, 0, 1, .5, .2, 0, 0, 0, 0, 0, 0, .1, .8,
    .3, 0, 0, 0 };
  const uint_t n = sizeof (values) / sizeof (values[0]);
  const uint_t peaks[] = { 3, 13 };
  uint_t i, found[2] = { 0, 0 }, mode, err = 0;
  fvec_t *in = new_fvec (1), *out = new_fvec (1);
  aubio_peakpicker_t *p = new_aubio_peakpicker ();
  if (!in || !out || !p) return 1;

  // pre_max must not exceed pre_avg, pre_avg must be at least 1, and the
  // decay must be in (0, 1]
  EXPECT_LOGGED (if (!aubio_peakpicker_set_low_latency (p, 1, 3, 2, .5))
      return 1);
  EXPECT_LOGGED (if (!aubio_peakpicker_set_low_latency (p, 1, 0, 0, .5))
      return 1);
  EXPECT_LOGGED (if (!aubio_peakpicker_set_low_latency (p, 1, 1, 2, 0))
      return 1);
  EXPECT_LOGGED (if (!aubio_peakpicker_set_low_latency (p, 1, 1, 2, 2))
      return 1);
  if (aubio_peakpicker_get_low_latency (p) != 0) return 1;

  for (mode = 0; mode < 2; mode++) {
    del_aubio_peakpicker (p);
    p = new_aubio_peakpicker ();
    aubio_peakpicker_set_threshold (p, (smpl_t)(mode ? 0.1 : 0.3));
    if (mode && aubio_peakpicker_set_low_latency (p, 1, 2, 6,
          (smpl_t).99)) return 1;
    if (aubio_peakpicker_get_low_latency (p) != mode) return 1;
    found[0] = found[1] = 0;
    for (i = 0; i < n; i++) {
      in->data[0] = (smpl_t)values[i];
      aubio_peakpicker_do (p, in, out);
      if (out->data[0] != 0) {
        uint_t k = (i < 9) ? 0 : 1;
        // low latency: on the peak; default: two frames after it
        uint_t expected = peaks[k] + (mode ? 0 : 2);
        PRINT_MSG ("%s picker: peak %d found at frame %d\n",
            mode ? "low-latency" : "default", peaks[k], i);
        if (i != expected) {
          PRINT_ERR ("peak %d found at frame %d, expected %d\n", peaks[k],
              i, expected);
          err = 1;
        }
        found[k]++;
      }
    }
    if (found[0] != 1 || found[1] != 1) {
      PRINT_ERR ("%s picker found %d and %d peaks, expected 1 and 1\n",
          mode ? "low-latency" : "default", found[0], found[1]);
      err = 1;
    }
  }
  del_aubio_peakpicker (p);
  del_fvec (in);
  del_fvec (out);
  return err;
}
