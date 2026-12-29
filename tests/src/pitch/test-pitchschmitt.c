#define AUBIO_UNSTABLE 1

// this file uses the unstable aubio api, please use aubio_pitch instead
// see src/pitch/pitch.h and tests/src/pitch/test-pitch.c

#include <aubio.h>
#include "utils_tests.h"

int main(void) {
  uint_t n = 10;       // compute n times
  uint_t win_s = 1024; // window size
  // create some vectors
  fvec_t *in = new_fvec(win_s); // input buffer
  fvec_t *out = new_fvec(1);    // input buffer
  // create pitch object
  aubio_pitchschmitt_t *o = new_aubio_pitchschmitt(win_s);

  while (n--) {
    aubio_pitchschmitt_do(o, in, out);
  };

  del_aubio_pitchschmitt(o);
  del_fvec(in);
  del_fvec(out);

  // size 0 is refused, size 1 is the smallest one
  EXPECT_LOGGED(if (new_aubio_pitchschmitt(0)) return 1);
  o = new_aubio_pitchschmitt(1);
  in = new_fvec(1);
  out = new_fvec(1);
  if (!o || !in || !out)
    return 1;
  in->data[0] = .5;
  aubio_pitchschmitt_do(o, in, out);
  if (!isfinite(out->data[0]))
    return 1;
  del_aubio_pitchschmitt(o);
  del_fvec(in);
  del_fvec(out);

  // a NaN sample in a tone counts as 0: the pitch is that of the tone with a
  // 0 there. Converting NaN to the 16-bit sample is undefined, which a
  // sanitizer (float-cast-overflow) reports: on x86-64 GCC's build gave 0
  // anyway, and clang's the lowest sample
  {
    fvec_t *tone = new_fvec(win_s), *zero = new_fvec(1), *nan = new_fvec(1);
    aubio_pitchschmitt_t *a = new_aubio_pitchschmitt(win_s);
    aubio_pitchschmitt_t *b = new_aubio_pitchschmitt(win_s);
    uint_t i;
    if (!tone || !zero || !nan || !a || !b)
      return 1;
    for (i = 0; i < win_s; i++)
      tone->data[i] = (smpl_t)(.5 * sin(6.283185307179586 * i / 64.));
    tone->data[100] = 0;
    aubio_pitchschmitt_do(a, tone, zero);
    tone->data[100] = NAN;
    aubio_pitchschmitt_do(b, tone, nan);
    if (!(zero->data[0] > 0) || nan->data[0] != zero->data[0])
      return 1;
    del_aubio_pitchschmitt(a);
    del_aubio_pitchschmitt(b);
    del_fvec(tone);
    del_fvec(zero);
    del_fvec(nan);
  }

  // an input longer than the size of the object is refused: it used to be
  // written past the end of a buffer of that size
  {
    fvec_t *longer = new_fvec(4 * win_s), *period = new_fvec(1);
    aubio_pitchschmitt_t *s = new_aubio_pitchschmitt(win_s);
    if (!longer || !period || !s)
      return 1;
    fvec_set_all(period, 1);
    EXPECT_LOGGED(aubio_pitchschmitt_do(s, longer, period));
    if (period->data[0] != 0)
      return 1;
    del_aubio_pitchschmitt(s);
    del_fvec(longer);
    del_fvec(period);
  }

  aubio_cleanup();

  return 0;
}
