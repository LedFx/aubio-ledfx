#define AUBIO_UNSTABLE 1

// this file uses the unstable aubio api, please use aubio_pitch instead
// see src/pitch/pitch.h and tests/src/pitch/test-pitch.c

#include <aubio.h>
#include "utils_tests.h"

// sounds whose lowest harmonics are weak or missing, as those of a low note
// from a small speaker: a harmonic was given, or a pitch between two of them
static int check_harmonics(void) {
  static const struct {
    double freq;
    double amps[8];
  } sounds[] = {
      {110., {0, .3, .3, .2, .1}},     {110., {.05, .4, .1, .2}},
      {196., {0, .3, .2, .2, .1}},     {220., {.1, .1, .4, .1, .1}},
      {98., {.3, .15, .1, .08, .06}},  {440., {.3, .2, .1}},
      {146.8, {.02, .3, .02, .2, .1}},
  };
  aubio_pitchschmitt_t *o = new_aubio_pitchschmitt(2048);
  fvec_t *in = new_fvec(2048), *out = new_fvec(1);
  uint_t s, i, h;
  int failed = 0;
  if (!o || !in || !out)
    return 1;
  for (s = 0; s < sizeof(sounds) / sizeof(sounds[0]); s++) {
    double found;
    for (i = 0; i < in->length; i++) {
      double v = 0;
      for (h = 0; h < 8; h++) {
        v += sounds[s].amps[h] *
             sin(2. * M_PI * sounds[s].freq * (h + 1) * i / 44100. + h * h);
      }
      in->data[i] = (smpl_t)v;
    }
    aubio_pitchschmitt_do(o, in, out);
    found = 44100. / out->data[0];
    if (!(fabs(found / sounds[s].freq - 1) < .01) ||
        !(aubio_pitchschmitt_get_confidence(o) > .7)) {
      PRINT_ERR("sound %d of %f Hz: found %f Hz, confidence %f\n", s,
                sounds[s].freq, found, aubio_pitchschmitt_get_confidence(o));
      failed = 1;
    }
  }
  del_aubio_pitchschmitt(o);
  del_fvec(in);
  del_fvec(out);
  return failed;
}

// short periods that end between two samples: twice the period ends on one, or
// nearer to it, and was given
static int check_short_periods(void) {
  static const struct {
    double period;
    uint_t harmonics; // all as loud as the first
  } sounds[] = {{3.5, 1}, {4.5, 1},  {5.5, 1},  {8.5, 1},
                {8.5, 3}, {11.5, 1}, {11.5, 5}, {12.5, 5}};
  aubio_pitchschmitt_t *o = new_aubio_pitchschmitt(2048);
  fvec_t *in = new_fvec(2048), *out = new_fvec(1);
  uint_t s, i, h;
  int failed = 0;
  if (!o || !in || !out)
    return 1;
  for (s = 0; s < sizeof(sounds) / sizeof(sounds[0]); s++) {
    for (i = 0; i < in->length; i++) {
      double v = 0;
      for (h = 1; h <= sounds[s].harmonics; h++) {
        v += sin(2. * M_PI * h * i / sounds[s].period + .7 * h);
      }
      in->data[i] = (smpl_t)(.5 * v / sounds[s].harmonics);
    }
    aubio_pitchschmitt_do(o, in, out);
    if (!(fabs(out->data[0] / sounds[s].period - 1) < .05)) {
      PRINT_ERR("period of %f samples, %d harmonics: found %f\n",
                sounds[s].period, sounds[s].harmonics, out->data[0]);
      failed = 1;
    }
  }
  del_aubio_pitchschmitt(o);
  del_fvec(in);
  del_fvec(out);
  return failed;
}

// noise gets no pitch as long as the tolerance is at its default: a pitch
// was given whatever the sound. At 1 any pitch passes. The confidence stays the
// same, and tells noise from a note
static int check_tolerance(void) {
  aubio_pitchschmitt_t *o = new_aubio_pitchschmitt(2048);
  fvec_t *noise = new_fvec(2048), *out = new_fvec(1);
  uint_t i, frame, refused = 0, passed = 0, n_frames = 50;
  uint_t seed = 1;
  smpl_t confidence;
  int failed = 0;
  if (!o || !noise || !out)
    return 1;
  if (aubio_pitchschmitt_get_tolerance(o) != (smpl_t).5) {
    PRINT_ERR("default tolerance is %f\n", aubio_pitchschmitt_get_tolerance(o));
    failed = 1;
  }
  for (frame = 0; frame < n_frames; frame++) {
    for (i = 0; i < noise->length; i++) {
      seed = (seed * 1103515245u + 12345u) & 0x7fffffffu;
      noise->data[i] = (smpl_t)seed / (smpl_t)0x7fffffff - (smpl_t).5;
    }
    aubio_pitchschmitt_set_tolerance(o, (smpl_t).5);
    aubio_pitchschmitt_do(o, noise, out);
    refused += out->data[0] == 0;
    confidence = aubio_pitchschmitt_get_confidence(o);
    aubio_pitchschmitt_set_tolerance(o, 1);
    aubio_pitchschmitt_do(o, noise, out);
    passed += out->data[0] > 0;
    if (aubio_pitchschmitt_get_confidence(o) != confidence || confidence > .6) {
      PRINT_ERR("noise: confidence %f, then %f\n", confidence,
                aubio_pitchschmitt_get_confidence(o));
      failed = 1;
    }
  }
  if (refused < n_frames * 8 / 10 || passed < n_frames * 9 / 10) {
    PRINT_ERR("of %d frames of noise %d were refused by the default tolerance, "
              "%d passed that of 1\n",
              n_frames, refused, passed);
    failed = 1;
  }
  del_aubio_pitchschmitt(o);
  del_fvec(noise);
  del_fvec(out);
  return failed;
}

int main(void) {
  int failed = 0;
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

  failed |= check_harmonics();
  failed |= check_short_periods();
  failed |= check_tolerance();

  aubio_cleanup();

  return failed;
}
