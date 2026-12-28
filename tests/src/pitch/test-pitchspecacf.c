#define AUBIO_UNSTABLE 1

// this file uses the unstable aubio api, please use aubio_pitch instead
// see src/pitch/pitch.h and tests/src/pitch/test-pitch.c

#include <aubio.h>
#include "utils_tests.h"

// Gives o a sound of n_harm harmonics of freq, harmonic h at amplitude 0.3 / h,
// and compares the frequency found with freq. p moves the phases in steps of
// pi/4. They count from the middle of the window: the window is symmetric about
// its middle, so a tone that is odd about it has almost no real part in its
// spectrum, which is where using the real parts alone fails.
static int
check_sound (aubio_pitchspecacf_t * o, fvec_t * in, double freq,
    uint_t n_harm, uint_t p, double tolerance, double *found)
{
  double samplerate = 44100.;
  uint_t n, h;
  smpl_t period = 0.;
  fvec_t out = { 1, &period };
  for (n = 0; n < in->length; n++) {
    double t = (n - in->length / 2.) / samplerate;
    double value = 0.;
    for (h = 1; h <= n_harm; h++) {
      // a sound with harmonics gets unequal phases between them
      double phase = h * p * M_PI / 4. + (n_harm > 1 ? h * h : 0);
      value += 0.3 / h * sin (2. * M_PI * h * freq * t + phase);
    }
    in->data[n] = (smpl_t)value;
  }
  aubio_pitchspecacf_do (o, in, &out);
  *found = samplerate / period;
  if (!(fabs (*found - freq) <= tolerance * freq)) {
    PRINT_ERR ("size %d, %d harmonic(s), phase %d pi/4: found %f Hz, "
        "expected %f Hz\n", in->length, n_harm, p, *found, freq);
    return 1;
  }
  return 0;
}

static int
check_size (aubio_pitchspecacf_t * o, uint_t win_s)
{
  const double tones[] = { 440., 1000., 2000. };
  fvec_t *in = new_fvec (win_s);
  double found, lowest = HUGE_VAL, highest = 0.;
  uint_t i, p;
  int failed = 0;

  for (i = 0; i < sizeof (tones) / sizeof (tones[0]); i++) {
    for (p = 0; p < 8; p++) {
      failed |= check_sound (o, in, tones[i], 1, p, 0.005, &found);
    }
  }
  // the minimum of the autocorrelation of this sound lies a little before half
  // a period, hence the half semitone; but it must not move with the phases
  for (p = 0; p < 8; p++) {
    failed |= check_sound (o, in, 440., 8, p, 0.03, &found);
    if (found < lowest) lowest = found;
    if (found > highest) highest = found;
  }
  if (!(highest - lowest < 0.001 * lowest)) {
    PRINT_ERR ("size %d: 440 Hz with harmonics found from %f to %f Hz "
        "as the phases change\n", win_s, lowest, highest);
    failed = 1;
  }

  del_fvec (in);
  return failed;
}

int main (void)
{
  int failed;
  uint_t n = 10; // compute n times
  uint_t win_s = 1024; // window size
  // create some vectors
  fvec_t * in = new_fvec (win_s); // input buffer
  fvec_t * out = new_fvec (1); // input buffer
  // create pitch object
  aubio_pitchspecacf_t * o = new_aubio_pitchspecacf(win_s);

  while ( n-- ) {
    aubio_pitchspecacf_do(o,in, out);
  };

  del_aubio_pitchspecacf(o);
  del_fvec(in);
  del_fvec(out);

  o = new_aubio_pitchspecacf(2048);
  if (!o) return 1;
  failed = check_size (o, 2048);
  del_aubio_pitchspecacf(o);

  // only some FFTs take an odd size
  EXPECT_LOGGED_UNLESS(o = new_aubio_pitchspecacf(2047), o);
  if (o) {
    failed |= check_size (o, 2047);
    del_aubio_pitchspecacf(o);
  }

  aubio_cleanup();

  return failed;
}
