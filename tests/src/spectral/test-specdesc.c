#include <aubio.h>
#include "utils_tests.h"

static int test_level_independent(const char_t *method, smpl_t power);
static int test_superflux(void);
static int test_flatness(void);
static int test_no_result(void);
static int test_wphase(void);
static int test_null_method(void);
static int test_names(void);
static int test_unknown_name(void);
static int test_recovers_from_infinity(const char_t *method);

int main(void) {
  uint_t win_s = 1024;          // window size
  cvec_t *in = new_cvec(win_s); // input buffer
  fvec_t *out = new_fvec(1);    // output spectral descriptor

  aubio_specdesc_t *o;
  int err = 0;

  o = new_aubio_specdesc("energy", win_s);
  aubio_specdesc_do(o, in, out);
  del_aubio_specdesc(o);

  o = new_aubio_specdesc("energy", win_s);
  aubio_specdesc_do(o, in, out);
  del_aubio_specdesc(o);

  o = new_aubio_specdesc("hfc", win_s);
  aubio_specdesc_do(o, in, out);
  del_aubio_specdesc(o);

  o = new_aubio_specdesc("complex", win_s);
  aubio_specdesc_do(o, in, out);
  del_aubio_specdesc(o);

  o = new_aubio_specdesc("phase", win_s);
  aubio_specdesc_do(o, in, out);
  del_aubio_specdesc(o);

  o = new_aubio_specdesc("kl", win_s);
  aubio_specdesc_do(o, in, out);
  del_aubio_specdesc(o);

  o = new_aubio_specdesc("mkl", win_s);
  aubio_specdesc_do(o, in, out);
  del_aubio_specdesc(o);

  // rolloff is the index of the bin that reaches 95% of the energy, so it
  // ranges over [0, length - 1] and never reads past the last bin.
  o = new_aubio_specdesc("rolloff", win_s);
  cvec_zeros(in);
  in->norm[0] = 1.0; // all energy in the first bin
  aubio_specdesc_do(o, in, out);
  if (out->data[0] != 0) {
    fprintf(stderr, "rolloff, energy in first bin: %f != 0\n", out->data[0]);
    return 1;
  }
  cvec_zeros(in);
  in->norm[in->length - 1] = 1.0; // all energy in the last bin
  aubio_specdesc_do(o, in, out);
  if (out->data[0] != (smpl_t)(in->length - 1)) {
    fprintf(stderr, "rolloff, energy in last bin: %f != %d\n", out->data[0],
            in->length - 1);
    return 1;
  }
  cvec_zeros(in);
  // all energy in one middle bin: the running sum is 0 below it and the whole
  // energy from it on, so it is the first bin to reach 95%
  in->norm[137] = 1.0;
  aubio_specdesc_do(o, in, out);
  if (out->data[0] != 137) {
    fprintf(stderr, "rolloff, energy in bin 137: %f != 137\n", out->data[0]);
    return 1;
  }
  del_aubio_specdesc(o);

  del_cvec(in);
  del_fvec(out);

  // phase is the same at any level; wphase and specdiff scale with it
  err |= test_level_independent("phase", 0.);
  err |= test_level_independent("wphase", 1.);
  err |= test_level_independent("specdiff", 1.);
  // superflux is in dB
  err |= test_level_independent("superflux", 0.);
  err |= test_superflux();
  err |= test_flatness();
  err |= test_no_result();
  err |= test_wphase();
  err |= test_null_method();
  err |= test_names();
  err |= test_unknown_name();
  err |= test_recovers_from_infinity("phase");
  err |= test_recovers_from_infinity("wphase");
  err |= test_recovers_from_infinity("specdiff");

  aubio_cleanup();

  return err;
}

// phase, wphase and specdiff left out the bins under an absolute magnitude
// of 0.1, so the same signal 40 dB quieter gave another descriptor. Run the
// signal at full scale and at -40 dB: each frame must give the same value,
// times gain^power.
static int test_level_independent(const char_t *method, smpl_t power) {
  const uint_t win_s = 1024, hop_s = 256, n_frames = 200;
  const smpl_t gain = (smpl_t)0.01;
  uint_t f, i, seed = 1;
  double diff = 0., total = 0.;
  aubio_pvoc_t *pv[2] = {new_aubio_pvoc(win_s, hop_s),
                         new_aubio_pvoc(win_s, hop_s)};
  aubio_specdesc_t *sd[2] = {new_aubio_specdesc(method, win_s),
                             new_aubio_specdesc(method, win_s)};
  fvec_t *in[2] = {new_fvec(hop_s), new_fvec(hop_s)};
  cvec_t *grain = new_cvec(win_s);
  fvec_t *out[2] = {new_fvec(1), new_fvec(1)};
  for (f = 0; f < n_frames; f++) {
    // a decaying chord every 20 hops over noise at -50 dB
    for (i = 0; i < hop_s; i++) {
      uint_t n = f * hop_s + i;
      double since = (double)(n % (20 * hop_s));
      seed = seed * 1103515245u + 12345u;
      in[0]->data[i] =
          (smpl_t)((0.3 * sin(2. * M_PI * 440. * n / 44100.) +
                    0.2 * sin(2. * M_PI * 1250. * n / 44100.)) *
                       exp(-since / 3000.) +
                   3e-3 * ((double)((seed >> 16) & 0x7fff) / 32767. - 0.5));
      in[1]->data[i] = gain * in[0]->data[i];
    }
    for (i = 0; i < 2; i++) {
      aubio_pvoc_do(pv[i], in[i], grain);
      aubio_specdesc_do(sd[i], grain, out[i]);
    }
    diff += fabs(out[1]->data[0] - pow(gain, power) * out[0]->data[0]);
    total += fabs(pow(gain, power) * out[0]->data[0]);
  }
  PRINT_MSG("%s at -40 dB: %.2g%% off\n", method, 100. * diff / total);
  for (i = 0; i < 2; i++) {
    del_aubio_pvoc(pv[i]);
    del_aubio_specdesc(sd[i]);
    del_fvec(in[i]);
    del_fvec(out[i]);
  }
  del_cvec(grain);
  if (!(total > 0.) || diff > 1e-2 * total) {
    PRINT_ERR("%s changes with the input level: %.2g%% off\n", method,
              100. * diff / total);
    return 1;
  }
  return 0;
}

// superflux: 0 on a steady tone, and on a tone with vibrato of up to a mel
// band, which the maximum filter takes out; above 0 when a note starts
static int test_superflux(void) {
  const uint_t win_s = 2048, hop_s = 512, samplerate = 44100;
  const uint_t onset_frame = 40, n_frames = 60;
  uint_t f, i, err = 0;
  smpl_t steady = 0., at_onset = 0.;
  aubio_pvoc_t *pv = new_aubio_pvoc(win_s, hop_s);
  aubio_specdesc_t *sd = new_aubio_specdesc("superflux", win_s);
  fvec_t *in = new_fvec(hop_s), *out = new_fvec(1);
  cvec_t *grain = new_cvec(win_s);
  if (!pv || !sd || !in || !out || !grain)
    return 1;
  if (aubio_specdesc_get_samplerate(sd) != 44100)
    return 1;
  EXPECT_LOGGED(if (!aubio_specdesc_set_samplerate(sd, 0)) return 1);
  if (aubio_specdesc_set_samplerate(sd, samplerate))
    return 1;
  for (f = 0; f < n_frames; f++) {
    for (i = 0; i < hop_s; i++) {
      double t = (double)(f * hop_s + i) / samplerate;
      // 440 Hz with a 6 Hz vibrato of 30 cents, then a note at 1500 Hz
      double phase =
          2. * M_PI * 440. * t - 440. * 0.0175 / 6. * cos(2. * M_PI * 6. * t);
      in->data[i] = (smpl_t)(0.3 * sin(phase));
      if (f >= onset_frame) {
        in->data[i] += (smpl_t)(0.3 * sin(2. * M_PI * 1500. * t));
      }
    }
    aubio_pvoc_do(pv, in, grain);
    aubio_specdesc_do(sd, grain, out);
    if (f >= 8 && f < onset_frame && out->data[0] > steady) {
      steady = out->data[0];
    }
    if (f >= onset_frame && f < onset_frame + 4 && out->data[0] > at_onset) {
      at_onset = out->data[0];
    }
  }
  PRINT_MSG("superflux: at most %.3f dB before the note, %.3f dB at it\n",
            steady, at_onset);
  if (steady > 0.1 * at_onset || at_onset < 0.1) {
    PRINT_ERR("superflux: %.3f before the note, %.3f at it\n", steady,
              at_onset);
    err = 1;
  }
  del_aubio_pvoc(pv);
  del_aubio_specdesc(sd);
  del_fvec(in);
  del_fvec(out);
  del_cvec(grain);
  return err;
}

// flatness: exp (mean log p) / mean p over the power spectrum, every bin,
// p floored at 1e-10 (librosa.feature.spectral_flatness)
static double flatness_reference(const cvec_t *s) {
  double logsum = 0., sum = 0.;
  uint_t j;
  for (j = 0; j < s->length; j++) {
    double p = (double)s->norm[j] * s->norm[j];
    if (p < 1e-10)
      p = 1e-10;
    logsum += log(p);
    sum += p;
  }
  return exp(logsum / s->length) / (sum / s->length);
}

static int test_flatness(void) {
  uint_t win = 1024, j, k;
  int err = 0;
  double worst = 0.;
  cvec_t *in = new_cvec(win);
  fvec_t *out = new_fvec(1);
  aubio_specdesc_t *o = new_aubio_specdesc("flatness", win);
  if (!o)
    return 1;
  // flat: 1; one bin: near 0; silence: every bin at the floor, 1
  cvec_norm_set_all(in, 1.);
  aubio_specdesc_do(o, in, out);
  if (fabs(out->data[0] - 1.) > 1e-5)
    err = 1;
  cvec_zeros(in);
  in->norm[100] = 1.;
  aubio_specdesc_do(o, in, out);
  if (out->data[0] > 1e-6)
    err = 1;
  cvec_zeros(in);
  aubio_specdesc_do(o, in, out);
  if (fabs(out->data[0] - 1.) > 1e-5)
    err = 1;
  // random spectra, against the double-precision formula
  srand(3);
  for (k = 0; k < 20; k++) {
    for (j = 0; j < in->length; j++) {
      double r = (double)rand() / RAND_MAX;
      in->norm[j] = (smpl_t)(r * r * r);
    }
    aubio_specdesc_do(o, in, out);
    {
      double ref = flatness_reference(in);
      double e = fabs(out->data[0] - ref) / ref;
      if (e > worst)
        worst = e;
    }
  }
  PRINT_MSG("flatness: worst relative error %g\n", worst);
  if (worst > 1e-5)
    err = 1;
  if (err)
    PRINT_ERR("flatness failed\n");
  del_aubio_specdesc(o);
  del_cvec(in);
  del_fvec(out);
  return err;
}

// a descriptor of the spectrum of buf_size / 2 + 1 bins that starts with the
// n values of norm and is 0 above them
static int check_value(const char_t *method, uint_t buf_size,
                       const smpl_t *norm, uint_t n, smpl_t expected) {
  uint_t j;
  int err = 0;
  cvec_t *in = new_cvec(buf_size);
  fvec_t *out = new_fvec(1);
  aubio_specdesc_t *o = new_aubio_specdesc(method, buf_size);
  if (!in || !out || !o) {
    PRINT_ERR("%s, buf_size %d: not created\n", method, buf_size);
    err = 1;
  } else {
    for (j = 0; j < n; j++) {
      in->norm[j] = norm[j];
    }
    aubio_specdesc_do(o, in, out);
    // false for NaN
    if (!(fabs(out->data[0] - expected) <= 1e-6)) {
      PRINT_ERR("%s, buf_size %d, %d bins set: found %g, expected %g\n", method,
                buf_size, n, out->data[0], expected);
      err = 1;
    }
  }
  if (o)
    del_aubio_specdesc(o);
  if (in)
    del_cvec(in);
  if (out)
    del_fvec(out);
  return err;
}

// slope and decrease give 0 where they have no defined result
static int test_no_result(void) {
  const smpl_t dc[1] = {1.};
  const smpl_t vanishing[2] = {1., (smpl_t)1e-30};
  const smpl_t ramp[4] = {4., 3., 2., 1.};
  int err = 0;
  // a single bin
  err |= check_value("slope", 1, dc, 1, 0.);
  err |= check_value("decrease", 1, dc, 1, 0.);
  // no energy above bin 0, or too little to show in the sum
  err |= check_value("decrease", 1024, dc, 1, 0.);
  err |= check_value("decrease", 1024, vanishing, 2, 0.);
  // silence
  err |= check_value("slope", 6, ramp, 0, 0.);
  err |= check_value("decrease", 6, ramp, 0, 0.);
  // 4 bins, sum 10, sum of j * norm 10, sum of j 6, sum of j^2 14:
  // slope = (4 * 10 - 6 * 10) / (4 * 14 - 6 * 6) / 10 = -20 / 20 / 10
  err |= check_value("slope", 6, ramp, 4, (smpl_t)-0.1);
  // decrease = ((3 - 4) / 1 + (2 - 4) / 2 + (1 - 4) / 3) / (3 + 2 + 1)
  //   = -3 / 6
  err |= check_value("decrease", 6, ramp, 4, (smpl_t)-0.5);
  return err;
}

// wphase is the mean of each bin's phase deviation times its norm. It
// rescaled the deviations to their own range before it weighted them, so they
// could all be four times as large and give the same value.
static int test_wphase(void) {
  static const smpl_t norm[4] = {4., 3., 2., (smpl_t)1e-3};
  static const smpl_t deviation[4] = {(smpl_t)0.4, (smpl_t)-0.6, (smpl_t)0.7,
                                      (smpl_t)0.5};
  // the last bin is under a thousandth of the peak: it doesn't count.
  // (4 * 0.4 + 3 * 0.6 + 2 * 0.7) / 4
  const double expected = 1.2;
  uint_t i, j, f;
  int err = 0;
  cvec_t *in = new_cvec(6);
  fvec_t *out = new_fvec(1);
  if (!in || !out)
    return 1;
  for (i = 1; i <= 4; i *= 2) {
    aubio_specdesc_t *o = new_aubio_specdesc("wphase", 6);
    if (!o)
      return 1;
    // two frames that predict a phase of 0, then one that is away from it
    for (f = 0; f < 3; f++) {
      for (j = 0; j < in->length; j++) {
        in->norm[j] = norm[j];
        in->phas[j] = f == 2 ? (smpl_t)i * deviation[j] : 0;
      }
      aubio_specdesc_do(o, in, out);
    }
    if (!(fabs(out->data[0] - i * expected) <= 1e-5)) {
      PRINT_ERR("wphase, deviations times %d: found %g, expected %g\n", i,
                (double)out->data[0], i * expected);
      err = 1;
    }
    // a phase that is not a number gives 0
    in->phas[1] = NAN;
    aubio_specdesc_do(o, in, out);
    if (out->data[0] != 0) {
      PRINT_ERR("wphase, a phase of NaN: found %g, expected 0\n",
                (double)out->data[0]);
      err = 1;
    }
    del_aubio_specdesc(o);
  }
  del_cvec(in);
  del_fvec(out);
  return err;
}

static int test_null_method(void) {
  EXPECT_LOGGED(if (new_aubio_specdesc(NULL, 512)) return 1);
  return 0;
}

// every name makes the object of its own method: the value of the last of
// three frames of noise, against the one that method gives (in double
// precision; single precision is within 1e-5 of it)
static int test_names(void) {
  static const struct {
    const char_t *name;
    double expected;
  } cases[] = {
      {"energy", 521.544858},        {"hfc", 44517.9611},
      {"complexdomain", 467.488512}, {"complex", 467.488512},
      {"phase", 77.3637799},         {"wphase", 0.927023739},
      {"specdiff", 38.308773},       {"kl", 272.169029},
      {"mkl", 324.010117},           {"specflux", 99.3736037},
      {"superflux", 0.321085078},    {"centroid", 145.128834},
      {"spread", 19610.7757},        {"skewness", 0.991205518},
      {"kurtosis", 2.87512759},      {"slope", -9.8548363e-06},
      {"decrease", -0.173524771},    {"rolloff", 236},
      {"flatness", 0.103994507},     {"old_default", 44517.9611},
      {"default", 44517.9611},
  };
  const uint_t win_s = 1024, n_frames = 3;
  uint_t i, j, f;
  int err = 0;
  cvec_t *in = new_cvec(win_s);
  fvec_t *out = new_fvec(1);
  if (!in || !out)
    return 1;
  for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
    uint_t seed = 7;
    aubio_specdesc_t *o = new_aubio_specdesc(cases[i].name, win_s);
    if (!o)
      return 1;
    for (f = 0; f < n_frames; f++) {
      for (j = 0; j < in->length; j++) {
        in->norm[j] =
            (smpl_t)((1. + utils_lcg_noise(&seed)) * 100. / (j + 20.));
        in->phas[j] = (smpl_t)(M_PI * utils_lcg_noise(&seed));
      }
      aubio_specdesc_do(o, in, out);
    }
    if (!(fabs(out->data[0] - cases[i].expected) <=
          1e-4 * fabs(cases[i].expected))) {
      PRINT_ERR("%s: found %g, expected %g\n", cases[i].name,
                (double)out->data[0], cases[i].expected);
      err = 1;
    }
    del_aubio_specdesc(o);
  }
  del_cvec(in);
  del_fvec(out);
  return err;
}

// the error lists the names, once for each method
static int test_unknown_name(void) {
  char_t said[KEPT_LOG_SIZE] = "";
  const char_t *expected =
      "AUBIO ERROR: specdesc: unknown spectral descriptor type 'nope'. Onset"
      " novelty functions: energy, specdiff, hfc, complex, phase, wphase, mkl,"
      " kl, specflux, superflux, default. Spectral shape functions: centroid,"
      " spread, skewness, kurtosis, slope, decrease, rolloff, flatness.\n";
  aubio_specdesc_t *o;
  aubio_log_set_level_function(AUBIO_LOG_ERR, aubio_tests_keep_log, said);
  o = new_aubio_specdesc("nope", 1024);
  aubio_log_reset();
  if (o || strcmp(said, expected) != 0) {
    PRINT_ERR("an unknown name gave: %s", said);
    del_aubio_specdesc(o);
    return 1;
  }
  return 0;
}

// Of two objects that get the same noise, one gets an infinite magnitude in one
// frame, where the other gets none. It stayed the peak that the magnitudes are
// compared with, so every later result was 0. The result of that frame, and of
// the next one, stays finite.
static int test_recovers_from_infinity(const char_t *method) {
  const uint_t win_s = 1024;
  aubio_specdesc_t *o = new_aubio_specdesc(method, win_s);
  aubio_specdesc_t *twin = new_aubio_specdesc(method, win_s);
  cvec_t *in = new_cvec(win_s);
  fvec_t *out = new_fvec(1), *expected = new_fvec(1);
  uint_t f, j, seed = 7;
  int err = 0;
  if (!o || !twin || !in || !out || !expected)
    return 1;
  for (f = 0; f < 8; f++) {
    for (j = 0; j < in->length; j++) {
      in->norm[j] = (smpl_t)(1. + utils_lcg_noise(&seed));
      in->phas[j] = (smpl_t)(M_PI * utils_lcg_noise(&seed));
    }
    if (f == 2)
      in->norm[5] = 0;
    aubio_specdesc_do(twin, in, expected);
    if (f == 2)
      in->norm[5] = INFINITY;
    aubio_specdesc_do(o, in, out);
    // specdiff compares a frame with the one before
    if (!isfinite(out->data[0]) ||
        (f > 3 && (out->data[0] != expected->data[0] || !(out->data[0] > 0)))) {
      PRINT_ERR("%s, frame %d, with an infinite magnitude in frame 2: %g,"
                " expected %g\n",
                method, f, (double)out->data[0], (double)expected->data[0]);
      err = 1;
    }
  }
  del_aubio_specdesc(o);
  del_aubio_specdesc(twin);
  del_cvec(in);
  del_fvec(out);
  del_fvec(expected);
  return err;
}
