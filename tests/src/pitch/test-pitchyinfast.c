#define AUBIO_UNSTABLE 1

// this file uses the unstable aubio api, please use aubio_pitch instead
// see src/pitch/pitch.h and tests/src/pitch/test-pitch.c

#include <aubio.h>
#include "utils_tests.h"

// yinfast computes with FFTs what yin computes from the samples: both must
// find the same period, here in noisy tones of 28 to 200 samples per period
static int test_same_as_yin(uint_t size) {
  uint_t i, k, seed = 1, different = 0;
  double worst = 0.;
  aubio_pitchyin_t *yin = new_aubio_pitchyin(size);
  aubio_pitchyinfast_t *yinfast;
  fvec_t *in = new_fvec(size), *expected = new_fvec(1), *out = new_fvec(1);
  EXPECT_LOGGED_UNLESS(yinfast = new_aubio_pitchyinfast(size), yinfast);
  if (!yin || !in || !expected || !out)
    return 1;
  if (!yinfast) {
    // every FFT takes the powers of two, and FFTW the other sizes too
#ifndef HAVE_FFTW3
    if (size % 2 == 0)
      return 1;
    PRINT_MSG("yinfast %d: not supported by this build's FFT, skipped\n", size);
#else
    return 1;
#endif
  } else {
    for (k = 0; k < 200; k++) {
      double freq = .005 + .00015 * k, difference;
      for (i = 0; i < size; i++) {
        in->data[i] = (smpl_t)(.5 * sin(2. * M_PI * freq * i) +
                               .2 * utils_lcg_noise(&seed));
      }
      aubio_pitchyin_do(yin, in, expected);
      aubio_pitchyinfast_do(yinfast, in, out);
      difference = fabs((double)out->data[0] - (double)expected->data[0]);
      if (difference > .05)
        different++;
      if (difference > worst)
        worst = difference;
    }
    PRINT_MSG("yinfast %d: %d of 200 periods differ from yin, by %g samples "
              "at most\n",
              size, different, worst);
    del_aubio_pitchyinfast(yinfast);
  }
  del_aubio_pitchyin(yin);
  del_fvec(in);
  del_fvec(expected);
  del_fvec(out);
  return different != 0;
}

int main(void) {
  int err = 0;
  err |= test_same_as_yin(1024);
  // odd sizes run in the builds with FFTW, the only backend that takes them
  err |= test_same_as_yin(511);
  err |= test_same_as_yin(1023);
  err |= test_same_as_yin(1025);
  err |= test_same_as_yin(2047);
  aubio_cleanup();
  return err;
}
