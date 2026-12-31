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

// a quiet tone, with something loud at the end of the window: the rounding of
// the loud part must not move the dip of the tone
static int test_before_loud_sound(void) {
  const uint_t size = 2048;
  uint_t i, start, level, seed = 1, err = 0;
  aubio_pitchyinfast_t *o = new_aubio_pitchyinfast(size);
  fvec_t *in = new_fvec(size), *out = new_fvec(1);
  if (!o || !in || !out)
    return 1;
  for (start = size * 3 / 4; start < size; start += 100) {
    for (level = 20; level <= 50; level += 10) {
      const double quiet = pow(10., -(level / 20.));
      for (i = 0; i < size; i++) {
        in->data[i] =
            (smpl_t)(i < start ? quiet * sin(2. * M_PI * 440. * i / 44100.)
                               : utils_lcg_noise(&seed));
      }
      aubio_pitchyinfast_do(o, in, out);
      if (!(fabs(44100. / out->data[0] - 440.) < 1.)) {
        PRINT_ERR("440 Hz %d dB below noise from sample %d on: found %f Hz\n",
                  level, start, 44100. / out->data[0]);
        err = 1;
      }
    }
  }
  // a tone that only starts in the last samples has no period yet
  for (start = size - 40; start < size; start++) {
    for (i = 0; i < size; i++) {
      in->data[i] =
          i < start
              ? 0
              : (smpl_t)(.5 * sin(2. * M_PI * 440. * (i - start + 1) / 44100.));
    }
    aubio_pitchyinfast_do(o, in, out);
    if (out->data[0] != 0) {
      PRINT_ERR("440 Hz from sample %d on: found a period of %f\n", start,
                out->data[0]);
      err = 1;
    }
  }
  del_aubio_pitchyinfast(o);
  del_fvec(in);
  del_fvec(out);
  return (int)err;
}

// an input shorter than the object was made for is refused: it was read past its
// end. The object goes on as before
static int test_short_input(void) {
  const uint_t lengths[] = {0, 1, 100, 1023, 1024, 1500, 2047};
  uint_t k, i, err = 0;
  smpl_t period, confidence;
  aubio_pitchyinfast_t *o = new_aubio_pitchyinfast(2048);
  fvec_t *full = new_fvec(2048), *out = new_fvec(1);
  if (!o || !full || !out)
    return 1;
  for (i = 0; i < full->length; i++) {
    full->data[i] = (smpl_t)sin(2. * M_PI * i / 50.);
  }
  aubio_pitchyinfast_do(o, full, out);
  period = out->data[0];
  confidence = aubio_pitchyinfast_get_confidence(o);
  for (k = 0; k < sizeof(lengths) / sizeof(lengths[0]); k++) {
    fvec_t empty = {0, NULL}, *in = lengths[k] ? new_fvec(lengths[k]) : &empty;
    if (!in)
      return 1;
    for (i = 0; i < in->length; i++) {
      in->data[i] = full->data[i];
    }
    EXPECT_LOGGED(aubio_pitchyinfast_do(o, in, out));
    if (out->data[0] != 0 || aubio_pitchyinfast_get_confidence(o) != 0) {
      PRINT_ERR("an input of %d: found a period of %f, confidence %f\n",
                lengths[k], out->data[0], aubio_pitchyinfast_get_confidence(o));
      err = 1;
    }
    aubio_pitchyinfast_do(o, full, out);
    if (out->data[0] != period ||
        aubio_pitchyinfast_get_confidence(o) != confidence) {
      PRINT_ERR("after an input of %d: found a period of %f, not %f\n",
                lengths[k], out->data[0], period);
      err = 1;
    }
    if (in != &empty)
      del_fvec(in);
  }
  // one sample more is none too few
  {
    fvec_t *longer = new_fvec(2049);
    if (!longer)
      return 1;
    for (i = 0; i < full->length; i++) {
      longer->data[i] = full->data[i];
    }
    aubio_pitchyinfast_do(o, longer, out);
    if (out->data[0] != period) {
      PRINT_ERR("an input of 2049: found a period of %f, not %f\n",
                out->data[0], period);
      err = 1;
    }
    del_fvec(longer);
  }
  del_aubio_pitchyinfast(o);
  del_fvec(full);
  del_fvec(out);
  return (int)err;
}

int main(void) {
  int err = 0;
  err |= test_short_input();
  err |= test_before_loud_sound();
  err |= test_same_as_yin(1024);
  // odd sizes run in the builds with FFTW, the only backend that takes them
  err |= test_same_as_yin(511);
  err |= test_same_as_yin(1023);
  err |= test_same_as_yin(1025);
  err |= test_same_as_yin(2047);
  aubio_cleanup();
  return err;
}
