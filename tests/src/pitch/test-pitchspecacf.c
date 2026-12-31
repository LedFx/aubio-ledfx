#define AUBIO_UNSTABLE 1

// this file uses the unstable aubio api, please use aubio_pitch instead
// see src/pitch/pitch.h and tests/src/pitch/test-pitch.c

#include <aubio.h>
#include "utils_tests.h"

// Gives o a sound of n_harm harmonics of freq and compares the frequency found
// with freq. Harmonic h has the amplitude 0.2 times h to the power of slope.
// p moves the phases in steps of pi/4. They count from the middle of the
// window: the window is symmetric about its middle, so a tone that is odd about
// it has almost no real part in its spectrum. The limits leave room for the
// lowest notes, of which the buffer holds only a few periods.
static int check_sound(aubio_pitchspecacf_t *o, fvec_t *in, double freq,
                       uint_t n_harm, double slope, uint_t p, double offset) {
  double samplerate = 44100., found;
  double periods = in->length * freq / samplerate;
  double tolerance = periods < 2. ? 0.02 : 0.01;
  uint_t n, h;
  smpl_t period = 0., confidence;
  fvec_t out = {1, &period};
  for (n = 0; n < in->length; n++) {
    double t = (n - in->length / 2.) / samplerate;
    double value = offset;
    for (h = 1; h <= n_harm; h++) {
      // a sound with harmonics gets unequal phases between them
      double phase = h * p * M_PI / 4. + (n_harm > 1 ? h * h : 0);
      value += 0.2 * pow(h, slope) * sin(2. * M_PI * h * freq * t + phase);
    }
    in->data[n] = (smpl_t)value;
  }
  aubio_pitchspecacf_do(o, in, &out);
  found = samplerate / period;
  confidence = aubio_pitchspecacf_get_confidence(o);
  if (!(fabs(found - freq) <= tolerance * freq) ||
      !(confidence > 0.8 && confidence <= 1.)) {
    PRINT_ERR("size %d, %d harmonic(s), slope %.1f, phase %d pi/4, offset "
              "%.1f: found "
              "%f Hz, expected %f Hz, confidence %f\n",
              in->length, n_harm, slope, p, offset, found, freq, confidence);
    return 1;
  }
  return 0;
}

static int check_size(aubio_pitchspecacf_t *o, uint_t win_s) {
  // twice the lowest point of the autocorrelation is the period of a tone, but
  // not of a sound with even harmonics; and 3000 Hz read as 1000 Hz
  const double notes[] = {55., 82.4, 220., 440., 1000., 2000.};
  const double high[] = {3000., 3520., 5000.};
  fvec_t *in = new_fvec(win_s);
  smpl_t period;
  fvec_t out = {1, &period};
  uint_t i, p, n_harm;
  int failed = 0;

  for (p = 0; p < 8; p++) {
    for (i = 0; i < sizeof(notes) / sizeof(notes[0]); i++) {
      for (n_harm = 1; n_harm < 10; n_harm++) {
        failed |= check_sound(o, in, notes[i], n_harm, -1., p, 0.);
        failed |= check_sound(o, in, notes[i], n_harm, 0., p, 0.);
      }
      failed |= check_sound(o, in, notes[i], 1, 0., p, 0.5);
      // a second harmonic of nearly three times the strength of the first has
      // a peak at half the period, 0.78 times as high as the right one. With
      // the two and a half periods of 55 Hz the difference is too small
      if (notes[i] > 55.) {
        failed |= check_sound(o, in, notes[i], 2, 1.5, p, 0.);
      }
    }
    for (i = 0; i < sizeof(high) / sizeof(high[0]); i++) {
      failed |= check_sound(o, in, high[i], 1, 0., p, 0.);
    }
    // a period of more than half the buffer
    failed |= check_sound(o, in, 41.2, 1, 0., p, 0.);
  }

  // silence, an offset, and 30 Hz, whose period is too long for the buffer: the
  // autocorrelation still rises to its peak at the last lag. No period, and no
  // confidence in one
  for (i = 0; i < 3; i++) {
    fvec_set_all(in, i ? (smpl_t)0.3 : 0);
    for (p = 0; i == 2 && p < win_s; p++) {
      in->data[p] = (smpl_t)(0.3 * sin(2. * M_PI * 30. * p / 44100.));
    }
    period = -1.;
    aubio_pitchspecacf_do(o, in, &out);
    if (period != 0. || aubio_pitchspecacf_get_confidence(o) != 0.) {
      PRINT_ERR("size %d, %s: period %f, confidence %f\n", win_s,
                i == 0   ? "silence"
                : i == 1 ? "offset"
                         : "30 Hz",
                period, aubio_pitchspecacf_get_confidence(o));
      failed = 1;
    }
  }

  del_fvec(in);
  return failed;
}

// buffers too short to hold a period give a result nonetheless
static int check_short(void) {
  uint_t size, i;
  int failed = 0;
  aubio_pitchspecacf_t *o;
  EXPECT_LOGGED(if (new_aubio_pitchspecacf(0)) return 1);
  EXPECT_LOGGED(if (new_aubio_pitchspecacf(1)) return 1);
  for (size = 2; size <= 64; size++) {
    // the FFT refuses some sizes
    EXPECT_LOGGED_UNLESS(o = new_aubio_pitchspecacf(size), o);
    if (o) {
      smpl_t period = -1., confidence;
      fvec_t *in = new_fvec(size), out = {1, &period};
      for (i = 0; i < size; i++)
        in->data[i] = (smpl_t)(i % 3) - 1;
      aubio_pitchspecacf_do(o, in, &out);
      confidence = aubio_pitchspecacf_get_confidence(o);
      if (!(period >= 0. && period < size) ||
          !(confidence >= 0. && confidence <= 1.)) {
        PRINT_ERR("size %d: period %f, confidence %f\n", size, period,
                  confidence);
        failed = 1;
      }
      del_fvec(in);
      del_aubio_pitchspecacf(o);
    }
  }
  return failed;
}

// noise gets no pitch as long as the tolerance is at its default: a pitch
// was given whatever the sound. At 1 any pitch passes. The confidence stays the
// same, and tells noise from a note
static int check_tolerance(void) {
  aubio_pitchspecacf_t *o = new_aubio_pitchspecacf(2048);
  fvec_t *noise = new_fvec(2048), *out = new_fvec(1);
  uint_t i, frame, refused = 0, passed = 0, n_frames = 50;
  uint_t seed = 1;
  smpl_t confidence;
  int failed = 0;
  if (!o || !noise || !out)
    return 1;
  if (aubio_pitchspecacf_get_tolerance(o) != (smpl_t).5) {
    PRINT_ERR("default tolerance is %f\n", aubio_pitchspecacf_get_tolerance(o));
    failed = 1;
  }
  for (frame = 0; frame < n_frames; frame++) {
    for (i = 0; i < noise->length; i++) {
      seed = (seed * 1103515245u + 12345u) & 0x7fffffffu;
      noise->data[i] = (smpl_t)seed / (smpl_t)0x7fffffff - (smpl_t).5;
    }
    aubio_pitchspecacf_set_tolerance(o, (smpl_t).5);
    aubio_pitchspecacf_do(o, noise, out);
    refused += out->data[0] == 0;
    confidence = aubio_pitchspecacf_get_confidence(o);
    aubio_pitchspecacf_set_tolerance(o, 1);
    aubio_pitchspecacf_do(o, noise, out);
    passed += out->data[0] > 0;
    if (aubio_pitchspecacf_get_confidence(o) != confidence || confidence > .6) {
      PRINT_ERR("noise: confidence %f, then %f\n", confidence,
                aubio_pitchspecacf_get_confidence(o));
      failed = 1;
    }
  }
  if (refused < n_frames * 8 / 10 || passed < n_frames * 9 / 10) {
    PRINT_ERR("of %d frames of noise %d were refused by the default tolerance, "
              "%d passed that of 1\n",
              n_frames, refused, passed);
    failed = 1;
  }
  del_aubio_pitchspecacf(o);
  del_fvec(noise);
  del_fvec(out);
  return failed;
}

// an input of another length than the object was made for is refused: a longer
// one ran past the end of its buffers, a shorter one was mixed with the last
// input. The object goes on as before
static int check_wrong_length(void) {
  const uint_t lengths[] = {0, 1, 1024, 2047, 2049, 2050, 9000};
  uint_t k, i;
  int failed = 0;
  smpl_t expected, confidence;
  aubio_pitchspecacf_t *o = new_aubio_pitchspecacf(2048);
  fvec_t *full = new_fvec(2048), *out = new_fvec(1);
  if (!o || !full || !out)
    return 1;
  for (i = 0; i < full->length; i++) {
    full->data[i] = (smpl_t)(.5 * sin(2. * M_PI * i / 50.));
  }
  aubio_pitchspecacf_do(o, full, out);
  expected = out->data[0];
  confidence = aubio_pitchspecacf_get_confidence(o);
  if (!(expected > 0)) {
    PRINT_ERR("a tone: found nothing\n");
    failed = 1;
  }
  for (k = 0; k < sizeof(lengths) / sizeof(lengths[0]); k++) {
    fvec_t empty = {0, NULL}, *in = lengths[k] ? new_fvec(lengths[k]) : &empty;
    if (!in)
      return 1;
    for (i = 0; i < in->length; i++) {
      in->data[i] = full->data[i % full->length];
    }
    EXPECT_LOGGED(aubio_pitchspecacf_do(o, in, out));
    if (out->data[0] != 0 || aubio_pitchspecacf_get_confidence(o) != 0) {
      PRINT_ERR("an input of %d: found %f, confidence %f\n", lengths[k],
                out->data[0], aubio_pitchspecacf_get_confidence(o));
      failed = 1;
    }
    aubio_pitchspecacf_do(o, full, out);
    if (out->data[0] != expected ||
        aubio_pitchspecacf_get_confidence(o) != confidence) {
      PRINT_ERR("after an input of %d: found %f, not %f\n", lengths[k],
                out->data[0], expected);
      failed = 1;
    }
    if (in != &empty)
      del_fvec(in);
  }
  del_aubio_pitchspecacf(o);
  del_fvec(full);
  del_fvec(out);
  return failed;
}

int main(void) {
  int failed;
  uint_t n = 10;       // compute n times
  uint_t win_s = 1024; // window size
  // create some vectors
  fvec_t *in = new_fvec(win_s); // input buffer
  fvec_t *out = new_fvec(1);    // input buffer
  // create pitch object
  aubio_pitchspecacf_t *o = new_aubio_pitchspecacf(win_s);

  while (n--) {
    aubio_pitchspecacf_do(o, in, out);
  };

  del_aubio_pitchspecacf(o);
  del_fvec(in);
  del_fvec(out);

  o = new_aubio_pitchspecacf(2048);
  if (!o)
    return 1;
  failed = check_size(o, 2048);
  del_aubio_pitchspecacf(o);

  // only some FFTs take an odd size
  EXPECT_LOGGED_UNLESS(o = new_aubio_pitchspecacf(2047), o);
  if (o) {
    failed |= check_size(o, 2047);
    del_aubio_pitchspecacf(o);
  }

  failed |= check_short();
  failed |= check_wrong_length();
  failed |= check_tolerance();

  aubio_cleanup();

  return failed;
}
