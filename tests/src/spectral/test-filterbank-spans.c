#include <aubio.h>
#include "utils_tests.h"
#include "spectral/filterbank_priv.h"

/* aubio_filterbank_do multiplies the spectrum by the span of nonzero
   coefficients of each filter only. Check its output against every
   coefficient times every bin, after each way the coefficients can change:
   set_coeffs, the band setters, and writes through get_coeffs. */

#if defined(HAVE_ACCELERATE) || defined(HAVE_BLAS)
/* vDSP and BLAS sum the products in their own order */
#define SAME(a, b)                                                             \
  (fabs((double)(a) - (double)(b)) <= 1e-5 * (fabs((double)(b)) + 1e-6))
#else
/* the products of the span, added in the same order: exactly the same */
#define SAME(a, b) ((a) == (b))
#endif

static uint_t seed = 12345;

static smpl_t next_random(void) {
  seed = seed * 1103515245 + 12345;
  return (smpl_t)((seed >> 8) & 0xffff) / (smpl_t)0xffff;
}

/* every coefficient times every bin, in order of bins, as fmat_vecmul did */
static void dense(const fmat_t *c, const cvec_t *in, fvec_t *out) {
  uint_t k, j;
  for (k = 0; k < c->height; k++) {
    smpl_t sum = 0.;
    for (j = 0; j < c->length; j++) {
      sum += in->norm[j] * c->data[k][j];
    }
    out->data[k] = sum;
  }
}

/* returns 1 if the filterbank and the dense product differ, on a few
   spectra; reference holds a copy of the coefficients */
static int differs(const char *what, aubio_filterbank_t *o,
                   const fmat_t *reference, cvec_t *in, fvec_t *out,
                   fvec_t *expected) {
  uint_t t, j, k;
  for (t = 0; t < 4; t++) {
    for (j = 0; j < in->length; j++) {
      in->norm[j] = next_random();
    }
    aubio_filterbank_do(o, in, out);
    dense(reference, in, expected);
    for (k = 0; k < out->length; k++) {
      if (!SAME(out->data[k], expected->data[k])) {
        PRINT_ERR("%s: filter %d gave %.9g, expected %.9g\n", what, k,
                  out->data[k], expected->data[k]);
        return 1;
      }
    }
  }
  return 0;
}

int main(void) {
  uint_t win_s = 512, n_filters = 8, n_bins = win_s / 2 + 1;
  uint_t k, j;
  smpl_t samplerate = 16000.;
  aubio_filterbank_t *o = new_aubio_filterbank(n_filters, win_s);
  fmat_t *coeffs = new_fmat(n_filters, n_bins);
  fmat_t *reference = new_fmat(n_filters, n_bins);
  fmat_t *shared;
  cvec_t *in = new_cvec(win_s);
  fvec_t *out = new_fvec(n_filters);
  fvec_t *expected = new_fvec(n_filters);
  fvec_t *freqs = new_fvec(n_filters + 2);
  int failed = 0;

  /* narrow spans of different widths, an empty filter, and filters at both
     ends of the spectrum */
  fmat_zeros(coeffs);
  coeffs->data[0][0] = 1.;
  coeffs->data[1][n_bins - 1] = .5;
  coeffs->data[2][0] = .25;
  coeffs->data[2][n_bins - 1] = .75;
  /* filter 3 stays empty */
  for (k = 4; k < n_filters; k++) {
    for (j = 10 * k; j < 10 * k + 5; j++) {
      coeffs->data[k][j] = next_random();
    }
  }
  aubio_filterbank_set_coeffs(o, coeffs);
  fmat_copy(coeffs, reference);
  failed |= differs("set_coeffs, narrow", o, reference, in, out, expected);
  if (out->data[3] != 0.)
    failed = 1;

  /* wider spans: set_coeffs must make the filterbank find them again */
  for (k = 0; k < n_filters; k++) {
    for (j = 0; j < n_bins; j += 7) {
      coeffs->data[k][j] = next_random();
    }
  }
  aubio_filterbank_set_coeffs(o, coeffs);
  fmat_copy(coeffs, reference);
  failed |= differs("set_coeffs, wider", o, reference, in, out, expected);

  /* each band setter after set_coeffs */
  for (j = 0; j < freqs->length; j++) {
    freqs->data[j] = (smpl_t)(100. + 150. * (double)j);
  }
  aubio_filterbank_set_triangle_bands(o, freqs, samplerate);
  fmat_copy(aubio_filterbank_peek_coeffs(o), reference);
  failed |= differs("set_triangle_bands", o, reference, in, out, expected);

  aubio_filterbank_set_coeffs(o, coeffs);
  aubio_filterbank_set_mel_coeffs(o, samplerate, 0., samplerate / (smpl_t)2.);
  fmat_copy(aubio_filterbank_peek_coeffs(o), reference);
  failed |= differs("set_mel_coeffs", o, reference, in, out, expected);

  aubio_filterbank_set_coeffs(o, coeffs);
  aubio_filterbank_set_mel_coeffs_htk(o, samplerate, 200., 3000.);
  fmat_copy(aubio_filterbank_peek_coeffs(o), reference);
  failed |= differs("set_mel_coeffs_htk", o, reference, in, out, expected);

  {
    /* slaney always has 40 filters */
    aubio_filterbank_t *s = new_aubio_filterbank(40, win_s);
    fmat_t *sref = new_fmat(40, n_bins);
    fvec_t *sout = new_fvec(40), *sexp = new_fvec(40);
    aubio_filterbank_set_mel_coeffs_slaney(s, samplerate);
    fmat_copy(aubio_filterbank_peek_coeffs(s), sref);
    failed |= differs("set_mel_coeffs_slaney", s, sref, in, sout, sexp);
    del_fvec(sout);
    del_fvec(sexp);
    del_fmat(sref);
    del_aubio_filterbank(s);
  }

  /* writes through get_coeffs, outside every span, before and after the
     filterbank has run on them */
  aubio_filterbank_set_triangle_bands(o, freqs, samplerate);
  failed |= differs("before get_coeffs", o, aubio_filterbank_peek_coeffs(o), in,
                    out, expected);
  shared = aubio_filterbank_get_coeffs(o);
  shared->data[0][n_bins - 1] = 2.;
  fmat_copy(shared, reference);
  failed |=
      differs("write through get_coeffs", o, reference, in, out, expected);
  shared->data[1][0] = 3.;
  shared->data[n_filters - 1][n_bins / 2] = 4.;
  fmat_copy(shared, reference);
  failed |= differs("later write through get_coeffs", o, reference, in, out,
                    expected);
  /* the matrix stays shared after set_coeffs: the caller still holds it */
  aubio_filterbank_set_coeffs(o, coeffs);
  shared->data[2][n_bins - 2] = 5.;
  fmat_copy(shared, reference);
  failed |= differs("write after set_coeffs", o, reference, in, out, expected);

  /* an output longer than the filters is zero past them */
  {
    fvec_t *longer = new_fvec(n_filters + 3);
    fvec_ones(longer);
    aubio_filterbank_do(o, in, longer);
    for (k = n_filters; k < longer->length; k++) {
      if (longer->data[k] != 0.)
        failed = 1;
    }
    del_fvec(longer);
  }

  del_fvec(freqs);
  del_fvec(expected);
  del_fvec(out);
  del_cvec(in);
  del_fmat(reference);
  del_fmat(coeffs);
  del_aubio_filterbank(o);
  aubio_cleanup();
  if (failed) {
    PRINT_ERR("filterbank spans: output differs from the dense product\n");
  }
  return failed;
}
