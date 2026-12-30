#include <math.h>
#include <aubio.h>
#include "utils_tests.h"

int test_short_freqs(void);
int test_wrong_mel_params(void);
int test_refused_bands(void);
int test_bands_above_half_the_rate(void);
int test_narrow_triangles(void);
int test_htk_edges(void);
int test_mel_frequencies(void);
int test_freqs_from_coeffs(void);

// count the rows of coeffs, from row first on, that are not all zeros
static uint_t count_nonzero_rows(fmat_t *coeffs, uint_t first) {
  uint_t i, j, count = 0;
  for (i = first; i < coeffs->height; i++) {
    for (j = 0; j < coeffs->length; j++) {
      if (coeffs->data[i][j] != 0.) {
        count++;
        break;
      }
    }
  }
  return count;
}

// largest difference between the coefficients and triangles computed per bin
// in double precision from freqs, as librosa.filters.mel does, relative to
// each triangle's height
static double triangle_error(fmat_t *coeffs, const double *freqs,
                             double samplerate, uint_t norm) {
  uint_t fn, bin, win_s = (coeffs->length - 1) * 2;
  double worst = 0.;
  for (fn = 0; fn < coeffs->height; fn++) {
    double lower = freqs[fn], center = freqs[fn + 1], upper = freqs[fn + 2];
    double height = norm ? 2. / (upper - lower) : 1.;
    for (bin = 0; bin < coeffs->length; bin++) {
      double freq = bin * samplerate / win_s, expected = 0., err;
      if (freq > lower && freq < upper) {
        expected =
            height * ((freq < center) ? (freq - lower) / (center - lower)
                                      : (upper - freq) / (upper - center));
      }
      err = fabs(coeffs->data[fn][bin] - expected) / height;
      if (err > worst)
        worst = err;
    }
  }
  return worst;
}

// set_triangle_bands with fewer than n_filters + 2 frequencies fills only the
// filters it has frequencies for, and leaves the others to zero
int test_short_freqs(void) {
  uint_t win_s = 1024, n_filters = 40;
  smpl_t samplerate = 44100.;
  uint_t err = 0;
  aubio_filterbank_t *fb = new_aubio_filterbank(n_filters, win_s);
  fmat_t *coeffs;
  fvec_t *freqs3 = new_fvec(3);
  fvec_t *freqs2 = new_fvec(2);
  fvec_t *freqs1 = new_fvec(1);

  if (!fb || !freqs3 || !freqs2 || !freqs1)
    return 1;
  coeffs = aubio_filterbank_get_coeffs(fb);

  freqs3->data[0] = 100.;
  freqs3->data[1] = 200.;
  freqs3->data[2] = 300.;
  freqs2->data[0] = 100.;
  freqs2->data[1] = 200.;
  freqs1->data[0] = 100.;

  // 3 frequencies: one triangle
  EXPECT_LOGGED(
      err = aubio_filterbank_set_triangle_bands(fb, freqs3, samplerate));
  if (err != 0)
    return 1;
  if (count_nonzero_rows(coeffs, 0) != 1)
    return 1;
  if (count_nonzero_rows(coeffs, 1) != 0)
    return 1;

  // 2 frequencies, as LedFx's melbank with 0 samples sends: no triangle
  EXPECT_LOGGED(
      err = aubio_filterbank_set_triangle_bands(fb, freqs2, samplerate));
  if (err != 0)
    return 1;
  if (count_nonzero_rows(coeffs, 0) != 0)
    return 1;

  // 1 frequency: no triangle, and no unsigned underflow
  EXPECT_LOGGED(
      err = aubio_filterbank_set_triangle_bands(fb, freqs1, samplerate));
  if (err != 0)
    return 1;
  if (count_nonzero_rows(coeffs, 0) != 0)
    return 1;

  del_aubio_filterbank(fb);

  // slaney defines 40 filters; a bank of 128 gets 40 and 88 zero rows
  fb = new_aubio_filterbank(128, win_s);
  if (!fb)
    return 1;
  coeffs = aubio_filterbank_get_coeffs(fb);
  EXPECT_LOGGED(err = aubio_filterbank_set_mel_coeffs_slaney(fb, samplerate));
  if (err != 0)
    return 1;
  if (count_nonzero_rows(coeffs, 0) != 40)
    return 1;
  if (count_nonzero_rows(coeffs, 40) != 0)
    return 1;

  del_aubio_filterbank(fb);
  del_fvec(freqs3);
  del_fvec(freqs2);
  del_fvec(freqs1);
  return 0;
}

// set_triangle_bands refuses frequencies and sample rates that no band can be
// made of, and keeps the filters it had
int test_refused_bands(void) {
  const smpl_t bad[] = {(smpl_t)NAN, (smpl_t)INFINITY, -1.};
  // the last two are above half the sample rate
  static const smpl_t good[] = {100., 200., 9000., 23000., 24000.};
  const smpl_t rates[] = {(smpl_t)NAN, (smpl_t)INFINITY, 0., -44100.};
  aubio_filterbank_t *fb = new_aubio_filterbank(3, 512);
  fvec_t *freqs = new_fvec(5);
  fmat_t *before = new_fmat(3, 257);
  const fmat_t *coeffs;
  uint_t i, j, err = 0;
  if (!fb || !freqs || !before)
    return 1;
  coeffs = aubio_filterbank_get_coeffs(fb);
  for (i = 0; i < 5; i++)
    freqs->data[i] = good[i];
  EXPECT_LOGGED(err = aubio_filterbank_set_triangle_bands(fb, freqs, 44100.));
  if (err)
    return 1;
  fmat_copy(coeffs, before);
  for (i = 0; i < 5; i++) {
    for (j = 0; j < 3; j++) {
      freqs->data[i] = bad[j];
      EXPECT_LOGGED(if (!aubio_filterbank_set_triangle_bands(fb, freqs, 44100.))
                        err = 1);
    }
    freqs->data[i] = good[i];
  }
  for (i = 0; i < 4; i++) {
    EXPECT_LOGGED(if (!aubio_filterbank_set_triangle_bands(fb, freqs, rates[i]))
                      err = 1);
  }
  // not sorted, above half the sample rate too
  for (i = 1; i < 5; i++) {
    freqs->data[i] = good[i - 1];
    freqs->data[i - 1] = good[i];
    EXPECT_LOGGED(if (!aubio_filterbank_set_triangle_bands(fb, freqs, 44100.))
                      err = 1);
    freqs->data[i] = good[i];
    freqs->data[i - 1] = good[i - 1];
  }
  if (err)
    PRINT_ERR("bands that can't be made were taken\n");
  for (i = 0; i < coeffs->height; i++) {
    for (j = 0; j < coeffs->length; j++) {
      if (coeffs->data[i][j] != before->data[i][j])
        err = 1;
    }
  }
  del_aubio_filterbank(fb);
  del_fvec(freqs);
  del_fmat(before);
  return (int)err;
}

// one warning for all the frequencies above half the sample rate, and none for
// half the sample rate that came back from mel a little higher
int test_bands_above_half_the_rate(void) {
  aubio_filterbank_t *fb = new_aubio_filterbank(40, 512);
  fvec_t *freqs = new_fvec(42);
  uint_t i, before = aubio_tests_logged, err = 0;
  if (!fb || !freqs)
    return 1;
  aubio_tests_capture_log();
  for (i = 0; i < 42; i++)
    freqs->data[i] = (smpl_t)(1000. * (i + 1));
  err |= aubio_filterbank_set_triangle_bands(fb, freqs, 30000.);
  if (aubio_tests_logged != before + 1)
    err = 1;
  for (i = 0; i < 42; i++)
    freqs->data[i] = (smpl_t)(15000.02 / 41 * i);
  err |= aubio_filterbank_set_triangle_bands(fb, freqs, 30000.);
  if (aubio_tests_logged != before + 1)
    err = 1;
  aubio_log_reset();
  if (err)
    PRINT_ERR("%d warnings, not 1\n", aubio_tests_logged - before);
  del_aubio_filterbank(fb);
  del_fvec(freqs);
  return (int)err;
}

// set_mel_coeffs and set_mel_coeffs_htk reject an empty or reversed range and
// non-finite values, which gave infinite coefficients
int test_wrong_mel_params(void) {
  uint_t i, j;
  aubio_filterbank_t *fb = new_aubio_filterbank(24, 4096);
  fmat_t *coeffs;
  smpl_t nan_ = (smpl_t)NAN, inf_ = (smpl_t)INFINITY;

  if (!fb)
    return 1;
  coeffs = aubio_filterbank_get_coeffs(fb);

  EXPECT_LOGGED(
      if (!aubio_filterbank_set_mel_coeffs(fb, 30000., 1000., 1000.)) return 1);
  EXPECT_LOGGED(
      if (!aubio_filterbank_set_mel_coeffs(fb, 30000., 2000., 1000.)) return 1);
  EXPECT_LOGGED(
      if (!aubio_filterbank_set_mel_coeffs(fb, 30000., 20000., 0.)) return 1);
  EXPECT_LOGGED(
      if (!aubio_filterbank_set_mel_coeffs(fb, 30000., nan_, 1000.)) return 1);
  EXPECT_LOGGED(
      if (!aubio_filterbank_set_mel_coeffs(fb, 30000., 0., nan_)) return 1);
  EXPECT_LOGGED(
      if (!aubio_filterbank_set_mel_coeffs(fb, 30000., 0., inf_)) return 1);
  EXPECT_LOGGED(
      if (!aubio_filterbank_set_mel_coeffs(fb, 30000., -inf_, 1000.)) return 1);
  EXPECT_LOGGED(
      if (!aubio_filterbank_set_mel_coeffs(fb, nan_, 0., 1000.)) return 1);
  EXPECT_LOGGED(
      if (!aubio_filterbank_set_mel_coeffs(fb, inf_, 0., 1000.)) return 1);

  EXPECT_LOGGED(if (!aubio_filterbank_set_mel_coeffs_htk(fb, 30000., 1000.,
                                                         1000.)) return 1);
  EXPECT_LOGGED(if (!aubio_filterbank_set_mel_coeffs_htk(fb, 30000., 2000.,
                                                         1000.)) return 1);
  EXPECT_LOGGED(if (!aubio_filterbank_set_mel_coeffs_htk(fb, 30000., nan_,
                                                         1000.)) return 1);
  EXPECT_LOGGED(
      if (!aubio_filterbank_set_mel_coeffs_htk(fb, 30000., 0., inf_)) return 1);
  EXPECT_LOGGED(
      if (!aubio_filterbank_set_mel_coeffs_htk(fb, nan_, 0., 1000.)) return 1);

  EXPECT_LOGGED(
      if (!aubio_filterbank_set_mel_coeffs_slaney(fb, nan_)) return 1);
  EXPECT_LOGGED(
      if (!aubio_filterbank_set_mel_coeffs_slaney(fb, inf_)) return 1);

  // valid ranges still work, and give finite coefficients
  if (aubio_filterbank_set_mel_coeffs(fb, 30000., 20., 15000.))
    return 1;
  if (aubio_filterbank_set_mel_coeffs(fb, 30000., 0., 0.))
    return 1;
  if (aubio_filterbank_set_mel_coeffs_htk(fb, 30000., 20., 15000.))
    return 1;
  for (i = 0; i < coeffs->height; i++) {
    for (j = 0; j < coeffs->length; j++) {
      if (isnan(coeffs->data[i][j]) || isinf(coeffs->data[i][j]))
        return 1;
    }
  }

  del_aubio_filterbank(fb);
  return 0;
}

// a band with no bin on its rising edge got a rising-edge value at the first
// bin above its lower edge, even past its centre or its upper edge: wrong
// heights, and energy outside the band
int test_narrow_triangles(void) {
  uint_t i, n;
  double err;
  // 3 bands with bins 43 Hz apart: the first has no bin at all
  double narrow[5] = {100., 105., 110., 300., 600.};
  // LedFx's low melbank, matt_mel spacing from 20 to 350 Hz at 30 kHz
  uint_t samples[3] = {24, 64, 100};
  aubio_filterbank_t *fb = new_aubio_filterbank(3, 1024);
  fvec_t *freqs = new_fvec(5);
  fmat_t *coeffs;
  if (!fb || !freqs)
    return 1;
  coeffs = aubio_filterbank_get_coeffs(fb);
  for (i = 0; i < 5; i++)
    freqs->data[i] = (smpl_t)narrow[i];
  aubio_filterbank_set_norm(fb, 0);
  if (aubio_filterbank_set_triangle_bands(fb, freqs, 44100.))
    return 1;
  // bin 3, at 129.2 Hz, is outside of band 0, and on the falling edge of band 1
  if (coeffs->data[0][3] != 0.) {
    PRINT_ERR("band 0 has %f at 129.2 Hz, outside of 100-110 Hz\n",
              coeffs->data[0][3]);
    return 1;
  }
  if (fabs(coeffs->data[1][3] - (300. - 44100. * 3 / 1024) / 190.) > 1e-6) {
    PRINT_ERR("band 1 has %f at 129.2 Hz, not 0.899\n", coeffs->data[1][3]);
    return 1;
  }
  err = triangle_error(coeffs, narrow, 44100., 0);
  if (err > 1e-5) {
    PRINT_ERR("narrow triangles are off by %g of their height\n", err);
    return 1;
  }
  del_aubio_filterbank(fb);
  del_fvec(freqs);

  for (n = 0; n < 3; n++) {
    double matt[102];
    double lo = 3700. * log(1. + 20. / 230.) / log(12.);
    double hi = 3700. * log(1. + 350. / 230.) / log(12.);
    fb = new_aubio_filterbank(samples[n], 4096);
    freqs = new_fvec(samples[n] + 2);
    if (!fb || !freqs)
      return 1;
    for (i = 0; i < samples[n] + 2; i++) {
      double m = lo + (hi - lo) * i / (samples[n] + 1);
      freqs->data[i] = (smpl_t)(230. * pow(12., m / 3700.) - 230.);
      matt[i] = freqs->data[i];
    }
    if (aubio_filterbank_set_triangle_bands(fb, freqs, 30000.))
      return 1;
    err = triangle_error(aubio_filterbank_get_coeffs(fb), matt, 30000., 1);
    if (err > 1e-5) {
      PRINT_ERR("%d bands from 20 to 350 Hz are off by %g of their height\n",
                samples[n], err);
      return 1;
    }
    del_aubio_filterbank(fb);
    del_fvec(freqs);
  }
  return 0;
}

// aubio_mel_frequencies gives the edges that set_mel_coeffs and
// set_mel_coeffs_htk make their bands from, evenly spaced in mel
int test_mel_frequencies(void) {
  const smpl_t bad[] = {-1., (smpl_t)NAN, (smpl_t)INFINITY};
  const struct {
    uint_t n;
    smpl_t fmin, fmax;
  } cases[] = {
      {3, 0., 1000.}, {42, 0., 11025.}, {26, 20., 15000.}, {130, 350., 15000.}};
  uint_t c, htk, i, j;
  fvec_t *one = new_fvec(1);
  if (!one)
    return 1;
  for (c = 0; c < 4; c++) {
    for (htk = 0; htk < 2; htk++) {
      const uint_t n = cases[c].n;
      const double low = htk ? 1127. * log1p((double)cases[c].fmin / 700.)
                             : (double)aubio_hztomel(cases[c].fmin);
      const double high = htk ? 1127. * log1p((double)cases[c].fmax / 700.)
                              : (double)aubio_hztomel(cases[c].fmax);
      fvec_t *freqs = new_fvec(n);
      aubio_filterbank_t *a = new_aubio_filterbank(n - 2, 2048);
      aubio_filterbank_t *b = new_aubio_filterbank(n - 2, 2048);
      const fmat_t *x, *y;
      if (!freqs || !a || !b ||
          aubio_mel_frequencies(freqs, cases[c].fmin, cases[c].fmax, htk) ||
          aubio_filterbank_set_triangle_bands(a, freqs, 44100.))
        return 1;
      if (htk ? aubio_filterbank_set_mel_coeffs_htk(b, 44100., cases[c].fmin,
                                                    cases[c].fmax)
              : aubio_filterbank_set_mel_coeffs(b, 44100., cases[c].fmin,
                                                cases[c].fmax))
        return 1;
      x = aubio_filterbank_get_coeffs(a);
      y = aubio_filterbank_get_coeffs(b);
      for (i = 0; i < x->height; i++) {
        for (j = 0; j < x->length; j++) {
          if (x->data[i][j] != y->data[i][j]) {
            PRINT_ERR("band %d of %d isn't at the mel frequencies\n", i, n - 2);
            return 1;
          }
        }
      }
      for (i = 0; i < n; i++) {
        const double mel = low + (high - low) * i / (n - 1);
        const double hz = htk ? 700. * expm1(mel / 1127.)
                              : (double)aubio_meltohz((smpl_t)mel);
        if (fabs(freqs->data[i] - hz) > 2e-6 * hz + 1e-6) {
          PRINT_ERR("mel frequency %d of %d is %g, not %g\n", i, n,
                    freqs->data[i], hz);
          return 1;
        }
      }
      del_aubio_filterbank(a);
      del_aubio_filterbank(b);
      del_fvec(freqs);
    }
  }
  // a single one is the lowest
  if (aubio_mel_frequencies(one, 500., 1000., 0) ||
      fabs(one->data[0] - 500.) > 1e-3)
    return 1;
  // refused, and the vector stays as it was
  one->data[0] = 7.;
  for (i = 0; i < 3; i++) {
    EXPECT_LOGGED(if (!aubio_mel_frequencies(one, bad[i], 1000., 0)) return 1);
    EXPECT_LOGGED(if (!aubio_mel_frequencies(one, 0., bad[i], 1)) return 1);
  }
  EXPECT_LOGGED(if (!aubio_mel_frequencies(one, 1000., 1000., 0)) return 1);
  EXPECT_LOGGED(if (!aubio_mel_frequencies(one, 0., 0., 1)) return 1);
  if (one->data[0] != 7.)
    return 1;
  del_fvec(one);
  return 0;
}

// set_mel_coeffs_htk against band edges computed in double precision: 128
// bands at 44.1 kHz have a first band with no bin on its rising edge, and
// the edges of the others were about 1e-5 (relative) off the htk mel scale
int test_htk_edges(void) {
  struct {
    uint_t n_filters, win_s;
    double samplerate, fmin, fmax, tol;
  } cases[3] = {
      {128, 2048, 44100., 0., 22050., 1e-5},
      {40, 512, 16000., 0., 8000., 3e-6},
      {24, 4096, 30000., 20., 350., 3e-6},
  };
  uint_t c, i;
  for (c = 0; c < 3; c++) {
    double edges[130], err;
    double lo = 1127. * log(1. + cases[c].fmin / 700.);
    double hi = 1127. * log(1. + cases[c].fmax / 700.);
    aubio_filterbank_t *fb =
        new_aubio_filterbank(cases[c].n_filters, cases[c].win_s);
    if (!fb)
      return 1;
    for (i = 0; i < cases[c].n_filters + 2; i++) {
      double m = lo + (hi - lo) * i / (cases[c].n_filters + 1);
      edges[i] = 700. * (exp(m / 1127.) - 1.);
    }
    if (aubio_filterbank_set_mel_coeffs_htk(fb, (smpl_t)cases[c].samplerate,
                                            (smpl_t)cases[c].fmin,
                                            (smpl_t)cases[c].fmax))
      return 1;
    err = triangle_error(aubio_filterbank_get_coeffs(fb), edges,
                         cases[c].samplerate, 1);
    if (err > cases[c].tol) {
      PRINT_ERR("htk bank of %d filters at %.0f Hz is off by %g of a"
                " triangle's height\n",
                cases[c].n_filters, cases[c].samplerate, err);
      return 1;
    }
    del_aubio_filterbank(fb);
  }
  return 0;
}

// the frequencies may be a row of the filterbank's own coefficients: they are
// read before the matrix is cleared, and give the same bands as a vector does
int test_freqs_from_coeffs(void) {
  // 4 bands over the 6 bins of a window of 10, 100 Hz apart
  const smpl_t edges[6] = {50., 150., 250., 350., 450., 490.};
  uint_t row, i, j, norm;
  fvec_t *freqs = new_fvec(6);
  if (!freqs)
    return 1;
  for (i = 0; i < 6; i++)
    freqs->data[i] = edges[i];
  for (norm = 0; norm < 2; norm++) {
    for (row = 0; row < 4; row++) {
      aubio_filterbank_t *fb = new_aubio_filterbank(4, 10);
      aubio_filterbank_t *own = new_aubio_filterbank(4, 10);
      fmat_t *expected, *found;
      fvec_t view;
      if (!fb || !own)
        return 1;
      aubio_filterbank_set_norm(fb, (smpl_t)norm);
      aubio_filterbank_set_norm(own, (smpl_t)norm);
      expected = aubio_filterbank_get_coeffs(fb);
      found = aubio_filterbank_get_coeffs(own);
      view.length = found->length;
      view.data = found->data[row];
      for (i = 0; i < 6; i++)
        view.data[i] = edges[i];
      if (aubio_filterbank_set_triangle_bands(fb, freqs, 1000.) ||
          aubio_filterbank_set_triangle_bands(own, &view, 1000.))
        return 1;
      if (count_nonzero_rows(expected, 0) != 4)
        return 1;
      for (i = 0; i < 4; i++) {
        for (j = 0; j < 6; j++) {
          if (found->data[i][j] != expected->data[i][j]) {
            PRINT_ERR("frequencies from row %d: filter %d has %f at bin %d,"
                      " not %f\n",
                      row, i, (double)found->data[i][j], j,
                      (double)expected->data[i][j]);
            return 1;
          }
        }
      }
      del_aubio_filterbank(fb);
      del_aubio_filterbank(own);
    }
  }
  del_fvec(freqs);
  return 0;
}

int main(void) {
  uint_t samplerate = 16000; // samplerate of signal to filter
  uint_t win_s = 512;        // fft size
  uint_t n_filters = 40;     // number of filters

  if (test_short_freqs())
    return 1;
  if (test_wrong_mel_params())
    return 1;
  if (test_refused_bands())
    return 1;
  if (test_bands_above_half_the_rate())
    return 1;
  if (test_narrow_triangles())
    return 1;
  if (test_htk_edges())
    return 1;
  if (test_mel_frequencies())
    return 1;
  if (test_freqs_from_coeffs())
    return 1;

  cvec_t *in_spec = new_cvec(win_s);         // input vector of samples
  fvec_t *out_filters = new_fvec(n_filters); // per-band outputs

  // create filterbank object
  aubio_filterbank_t *o = new_aubio_filterbank(n_filters, win_s);

  // assign Mel-frequency coefficients
  aubio_filterbank_set_mel_coeffs_slaney(o, (smpl_t)samplerate);

  // apply filterbank ten times
  uint_t n = 10;
  while (n) {
    aubio_filterbank_do(o, in_spec, out_filters);
    n--;
  }

  // print out filter coefficients
  fmat_t *coeffs; // pointer to the coefficients
  coeffs = aubio_filterbank_get_coeffs(o);
  fmat_print(coeffs);

  // fvec_print (out_filters);

  del_aubio_filterbank(o);
  del_cvec(in_spec);
  del_fvec(out_filters);
  aubio_cleanup();

  return 0;
}
