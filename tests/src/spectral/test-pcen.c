#include <aubio.h>
#include "utils_tests.h"

#define S(x) ((smpl_t)(x))

// librosa.pcen, one frame at a time, in double precision: the reference
static void
ref_pcen (const double *e, double *m, double *p, uint_t n, int first,
    double b, double gain, double bias, double power, double eps)
{
  uint_t j;
  for (j = 0; j < n; j++) {
    double smooth;
    m[j] = first ? e[j] : b * e[j] + (1. - b) * m[j];
    smooth = exp (-gain * (log (eps) + log1p (m[j] / eps)));
    if (power == 0.) {
      p[j] = log1p (e[j] * smooth);
    } else if (bias == 0.) {
      p[j] = exp (power * (log (e[j]) + log (smooth)));
    } else {
      p[j] = pow (bias, power) * expm1 (power * log1p (e[j] * smooth / bias));
    }
  }
}

// a test signal: per-channel levels that jump by 30 dB and back
static double
test_input (uint_t j, uint_t t)
{
  double level = (t >= 100 && t < 200) ? 1.e-3 : 1.;
  double wobble = 1. + 0.5 * sin (0.37 * t + 1.3 * j) * cos (0.11 * t * (j + 1));
  return level * 1.e6 * (j + 1) * wobble;
}

static int
compare_with_reference (double gain, double bias, double power, double eps)
{
  uint_t n = 24, j, t, n_frames = 300;
  int err = 0;
  double e[24], m[24], p[24], worst = 0.;
  aubio_pcen_t *o = new_aubio_pcen (n, 500, 30000);
  fvec_t *in = new_fvec (n), *out = new_fvec (n);
  if (!o || !in || !out) return 1;
  if (aubio_pcen_set_gain (o, S(gain)) || aubio_pcen_set_bias (o, S(bias))
      || aubio_pcen_set_power (o, S(power)) || aubio_pcen_set_eps (o, S(eps))) {
    err = 1;
    goto beach;
  }
  for (t = 0; t < n_frames; t++) {
    for (j = 0; j < n; j++) {
      e[j] = test_input (j, t);
      in->data[j] = (smpl_t)e[j];
      e[j] = in->data[j];   // the reference reads the same rounded input
    }
    aubio_pcen_do (o, in, out);
    ref_pcen (e, m, p, n, t == 0, aubio_pcen_get_smoothing (o),
        aubio_pcen_get_gain (o), aubio_pcen_get_bias (o),
        aubio_pcen_get_power (o), aubio_pcen_get_eps (o));
    for (j = 0; j < n; j++) {
      double rel = fabs (out->data[j] - p[j]) / (fabs (p[j]) + 1.e-6);
      if (rel > worst) worst = rel;
    }
  }
  PRINT_MSG ("pcen gain %.2f bias %.1f power %.2f eps %g: worst relative"
      " error %g\n", gain, bias, power, eps, worst);
#if HAVE_AUBIO_DOUBLE
  if (worst > 1.e-10) err = 1;
#else
  if (worst > 1.e-4) err = 1;
#endif
beach:
  del_aubio_pcen (o);
  del_fvec (in);
  del_fvec (out);
  return err;
}

// a constant input gives a constant output from the first frame on
static int
test_no_startup_transient (void)
{
  uint_t n = 8, j, t;
  aubio_pcen_t *o = new_aubio_pcen (n, 512, 44100);
  fvec_t *in = new_fvec (n), *out = new_fvec (n), *first = new_fvec (n);
  int err = 0;
  for (j = 0; j < n; j++) in->data[j] = S(1.e3 * (j + 1));
  aubio_pcen_do (o, in, first);
  for (t = 1; t < 50 && !err; t++) {
    aubio_pcen_do (o, in, out);
    for (j = 0; j < n; j++) {
      if (fabs (out->data[j] - first->data[j]) > 1.e-5 * first->data[j]) {
        PRINT_ERR ("frame %d channel %d: %f, first frame gave %f\n",
            t, j, out->data[j], first->data[j]);
        err = 1;
      }
    }
  }
  // after a reset, the next frame seeds the smoother again
  for (j = 0; j < n; j++) in->data[j] = 1.e9;
  aubio_pcen_do (o, in, out);
  aubio_pcen_reset (o);
  for (j = 0; j < n; j++) in->data[j] = S(1.e3 * (j + 1));
  aubio_pcen_do (o, in, out);
  for (j = 0; j < n; j++) {
    if (out->data[j] != first->data[j]) {
      PRINT_ERR ("after reset, channel %d: %f, expected %f\n",
          j, out->data[j], first->data[j]);
      err = 1;
    }
  }
  del_aubio_pcen (o);
  del_fvec (in);
  del_fvec (out);
  del_fvec (first);
  return err;
}

// in == out works, and bad values do not stay in the smoother
static int
test_in_place_and_bad_input (void)
{
  uint_t n = 4, j, t;
  aubio_pcen_t *a = new_aubio_pcen (n, 512, 44100);
  aubio_pcen_t *b = new_aubio_pcen (n, 512, 44100);
  fvec_t *x = new_fvec (n), *y = new_fvec (n), *ref = new_fvec (n);
  int err = 0;
  for (t = 0; t < 20; t++) {
    for (j = 0; j < n; j++) x->data[j] = y->data[j] = S(100. * (t + j + 1));
    aubio_pcen_do (a, x, ref);
    aubio_pcen_do (b, y, y);
    for (j = 0; j < n; j++) {
      if (y->data[j] != ref->data[j]) err = 1;
    }
  }
  x->data[0] = NAN;
  x->data[1] = INFINITY;
  x->data[2] = -INFINITY;
  x->data[3] = -5.;
  aubio_pcen_do (a, x, y);
  for (t = 0; t < 5; t++) {
    for (j = 0; j < n; j++) x->data[j] = 100.;
    aubio_pcen_do (a, x, y);
    for (j = 0; j < n; j++) {
      if (!isfinite (y->data[j]) || y->data[j] <= 0.) {
        PRINT_ERR ("channel %d is %f after a bad input\n", j, y->data[j]);
        err = 1;
      }
    }
  }
  del_aubio_pcen (a);
  del_aubio_pcen (b);
  del_fvec (x);
  del_fvec (y);
  del_fvec (ref);
  return err;
}

static int
test_parameters (void)
{
  aubio_pcen_t *o;
  fvec_t *small = new_fvec (23), *right = new_fvec (24);
  double t;

  EXPECT_LOGGED (if (new_aubio_pcen (0, 512, 44100)) return 1);
  EXPECT_LOGGED (if (new_aubio_pcen (24, 0, 44100)) return 1);
  EXPECT_LOGGED (if (new_aubio_pcen (24, 512, 0)) return 1);
  EXPECT_LOGGED (if (new_aubio_pcen (-1, 512, 44100)) return 1);

  o = new_aubio_pcen (24, 500, 30000);
  if (!o) return 1;

  // librosa.pcen defaults
  if (aubio_pcen_get_gain (o) != (smpl_t)0.98) return 1;
  if (aubio_pcen_get_bias (o) != 2.) return 1;
  if (aubio_pcen_get_power (o) != 0.5) return 1;
  if (aubio_pcen_get_eps (o) != (smpl_t)1.e-6) return 1;
  if (aubio_pcen_get_time_constant (o) != (smpl_t)0.4) return 1;
  // b for 0.4 s at 30 kHz, hop 500: T = 24 frames
  t = 24.;
  if (fabs (aubio_pcen_get_smoothing (o)
        - (sqrt (1. + 4. * t * t) - 1.) / (2. * t * t)) > 1.e-7) return 1;

  EXPECT_LOGGED (if (!aubio_pcen_set_time_constant (o, 0.)) return 1);
  EXPECT_LOGGED (if (!aubio_pcen_set_time_constant (o, -1.)) return 1);
  EXPECT_LOGGED (if (!aubio_pcen_set_time_constant (o, NAN)) return 1);
  EXPECT_LOGGED (if (!aubio_pcen_set_time_constant (o, INFINITY)) return 1);
  EXPECT_LOGGED (if (!aubio_pcen_set_smoothing (o, 0.)) return 1);
  EXPECT_LOGGED (if (!aubio_pcen_set_smoothing (o, 1.5)) return 1);
  EXPECT_LOGGED (if (!aubio_pcen_set_smoothing (o, NAN)) return 1);
  EXPECT_LOGGED (if (!aubio_pcen_set_gain (o, S(-0.1))) return 1);
  EXPECT_LOGGED (if (!aubio_pcen_set_gain (o, NAN)) return 1);
  EXPECT_LOGGED (if (!aubio_pcen_set_bias (o, -1.)) return 1);
  EXPECT_LOGGED (if (!aubio_pcen_set_power (o, -0.5)) return 1);
  EXPECT_LOGGED (if (!aubio_pcen_set_power (o, INFINITY)) return 1);
  EXPECT_LOGGED (if (!aubio_pcen_set_eps (o, 0.)) return 1);
  EXPECT_LOGGED (if (!aubio_pcen_set_eps (o, S(-1.e-6))) return 1);
  // refused values leave the parameters alone
  if (aubio_pcen_get_time_constant (o) != (smpl_t)0.4) return 1;
  if (aubio_pcen_get_gain (o) != (smpl_t)0.98) return 1;
  if (aubio_pcen_get_eps (o) != (smpl_t)1.e-6) return 1;

  // smoothing and time constant are two views of the same coefficient
  if (aubio_pcen_set_time_constant (o, S(0.06))) return 1;
  t = aubio_pcen_get_smoothing (o);
  if (aubio_pcen_set_smoothing (o, S(t))) return 1;
  if (fabs (aubio_pcen_get_time_constant (o) - 0.06) > 1.e-5) return 1;
  if (aubio_pcen_set_smoothing (o, 1.)) return 1;
  if (aubio_pcen_get_time_constant (o) != 0.) return 1;
  if (aubio_pcen_set_gain (o, 0.) || aubio_pcen_set_bias (o, 0.)
      || aubio_pcen_set_power (o, 0.)) return 1;

  // frames of the wrong length are refused, the output is not written
  fvec_set_all (small, 7.);
  EXPECT_LOGGED (aubio_pcen_do (o, small, right));
  EXPECT_LOGGED (aubio_pcen_do (o, right, small));
  if (small->data[22] != 7.) return 1;

  del_aubio_pcen (o);
  del_fvec (small);
  del_fvec (right);
  return 0;
}

int main (int argc, char **argv)
{
  uint_t samplerate = 0, win_s = 1024, hop_s = 512, n_filters = 24, read = 0, j;
  aubio_source_t *source = NULL;
  aubio_pvoc_t *pv = NULL;
  aubio_filterbank_t *fb = NULL;
  aubio_pcen_t *pcen = NULL;
  fvec_t *in = NULL, *bands = NULL;
  cvec_t *fftgrain = NULL;
  int err = 0;

  if (argc < 2) {
    PRINT_MSG ("no arguments given, running the built-in tests\n");
    err = test_parameters ();
    if (!err) err = test_no_startup_transient ();
    if (!err) err = test_in_place_and_bad_input ();
    // librosa defaults, log compression, no bias
    if (!err) err = compare_with_reference (0.98, 2., 0.5, 1.e-6);
    if (!err) err = compare_with_reference (0.8, 10., 0.25, 1.e-6);
    if (!err) err = compare_with_reference (0.98, 2., 0., 1.e-6);
    if (!err) err = compare_with_reference (0.5, 0., 0.5, 1.e-3);
    if (!err) err = run_on_default_source (main);
    PRINT_MSG ("usage: %s <input_path> [samplerate] [hop_size]\n", argv[0]);
    aubio_cleanup ();
    return err;
  }

  // example: normalise the 24 mel bands of a sound file
  if (argc >= 3) samplerate = atoi (argv[2]);
  if (argc >= 4) hop_s = atoi (argv[3]);
  win_s = 2 * hop_s;

  in = new_fvec (hop_s);
  fftgrain = new_cvec (win_s);
  bands = new_fvec (n_filters);
  if (!in || !fftgrain || !bands) { err = 1; goto failure; }
  source = new_aubio_source (argv[1], samplerate, hop_s);
  if (!source) { err = 1; goto failure; }
  if (samplerate == 0) samplerate = aubio_source_get_samplerate (source);
  pv = new_aubio_pvoc (win_s, hop_s);
  fb = new_aubio_filterbank (n_filters, win_s);
  pcen = new_aubio_pcen (n_filters, hop_s, samplerate);
  if (!pv || !fb || !pcen) { err = 1; goto failure; }
  aubio_filterbank_set_mel_coeffs (fb, S(samplerate), 20., S(samplerate / 2.));

  do {
    aubio_source_do (source, in, &read);
    // librosa's defaults expect samples in [-2^31, 2^31[
    for (j = 0; j < hop_s; j++) in->data[j] *= S(2147483648.);
    aubio_pvoc_do (pv, in, fftgrain);
    aubio_filterbank_do (fb, fftgrain, bands);
    aubio_pcen_do (pcen, bands, bands);
    for (j = 0; j < n_filters; j++) {
      if (!isfinite (bands->data[j])) err = 1;
    }
  } while (read == hop_s);
  fvec_print (bands);

failure:
  if (pcen) del_aubio_pcen (pcen);
  if (fb) del_aubio_filterbank (fb);
  if (pv) del_aubio_pvoc (pv);
  if (source) del_aubio_source (source);
  if (in) del_fvec (in);
  if (fftgrain) del_cvec (fftgrain);
  if (bands) del_fvec (bands);
  return err;
}
