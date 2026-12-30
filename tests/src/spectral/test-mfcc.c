#include <aubio.h>
#include "utils_tests.h"
#include "test_signal.h"

static int test_wrong_params(void);

int main(void) {
  PRINT_MSG("running the built-in tests\n");
  return test_wrong_params();
}

// the mfcc of the test signal (test_signal.h)
static int test_on_signal(void) {
  sint_t err = 0;
  uint_t hop_s = 256;       // block size
  uint_t win_s = 2 * hop_s; // fft size
  uint_t samplerate = TEST_SIGNAL_SAMPLERATE;
  uint_t n_filters = 40; // number of filters
  uint_t n_coeffs = 13;  // number of coefficients
  uint_t read = 0, pos = 0;

  aubio_pvoc_t *pv = 0;
  aubio_mfcc_t *mfcc = 0;

  fvec_t *in = new_fvec(hop_s);       // phase vocoder input
  cvec_t *fftgrain = new_cvec(win_s); // pvoc output / mfcc input
  fvec_t *out = new_fvec(n_coeffs);   // mfcc output

  if (!in || !fftgrain || !out) {
    err = 1;
    goto failure;
  }

  // phase vocoder
  pv = new_aubio_pvoc(win_s, hop_s);
  if (!pv) {
    err = 1;
    goto failure;
  }

  // mfcc object
  mfcc = new_aubio_mfcc(win_s, n_filters, n_coeffs, samplerate);
  if (!mfcc) {
    err = 1;
    goto failure;
  }

  // processing loop
  do {
    test_signal_do(in, &pos, &read);
    aubio_pvoc_do(pv, in, fftgrain);
    aubio_mfcc_do(mfcc, fftgrain, out);
    fvec_print(out);
  } while (read == hop_s);

failure:

  if (mfcc)
    del_aubio_mfcc(mfcc);
  if (pv)
    del_aubio_pvoc(pv);
  if (in)
    del_fvec(in);
  if (fftgrain)
    del_cvec(fftgrain);
  if (out)
    del_fvec(out);
  aubio_cleanup();
  return err;
}

static int test_wrong_params(void) {
  uint_t win_s = 512;        // fft size
  uint_t n_filters = 40;     // number of filters
  uint_t n_coeffs = 13;      // number of coefficients
  uint_t samplerate = 16000; // samplerate

  EXPECT_LOGGED(
      if (new_aubio_mfcc(0, n_filters, n_coeffs, samplerate)) return 1);
  EXPECT_LOGGED(if (new_aubio_mfcc(win_s, 0, n_coeffs, samplerate)) return 1);
  EXPECT_LOGGED(if (new_aubio_mfcc(win_s, n_filters, 0, samplerate)) return 1);
  EXPECT_LOGGED(if (new_aubio_mfcc(win_s, n_filters, n_coeffs, 0)) return 1);
  // more coefficients than filters: the dct has only n_filters outputs
  EXPECT_LOGGED(if (new_aubio_mfcc(win_s, 20, 40, samplerate)) return 1);

  // as many coefficients as filters is fine
  aubio_mfcc_t *o = new_aubio_mfcc(win_s, 20, 20, samplerate);
  cvec_t *spec = new_cvec(win_s);
  fvec_t *coeffs = new_fvec(20);
  if (!o || !spec || !coeffs)
    return 1;
  cvec_norm_set_all(spec, 1.);
  aubio_mfcc_do(o, spec, coeffs);
  del_aubio_mfcc(o);
  del_cvec(spec);
  del_fvec(coeffs);

  // set_power leaves the input spectrum as it was
  {
    uint_t i;
    fvec_t *first = new_fvec(n_coeffs), *again = new_fvec(n_coeffs);
    o = new_aubio_mfcc(win_s, n_filters, n_coeffs, samplerate);
    spec = new_cvec(win_s);
    if (!o || !spec || !first || !again)
      return 1;
    if (aubio_mfcc_set_power(o, 2.) || aubio_mfcc_set_scale(o, .5))
      return 1;
    // refused, and the settings stay
    EXPECT_LOGGED(if (!aubio_mfcc_set_power(o, NAN)) return 1);
    EXPECT_LOGGED(if (!aubio_mfcc_set_power(o, -INFINITY)) return 1);
    EXPECT_LOGGED(if (!aubio_mfcc_set_scale(o, NAN)) return 1);
    EXPECT_LOGGED(if (!aubio_mfcc_set_scale(o, INFINITY)) return 1);
    if (aubio_mfcc_get_power(o) != 2. || aubio_mfcc_get_scale(o) != .5)
      return 1;
    cvec_norm_set_all(spec, 2.);
    aubio_mfcc_do(o, spec, first);
    aubio_mfcc_do(o, spec, again);
    for (i = 0; i < spec->length; i++) {
      if (spec->norm[i] != 2.) {
        PRINT_ERR("mfcc set_power changed the input spectrum: norm[%d] = %f\n",
                  i, spec->norm[i]);
        return 1;
      }
    }
    for (i = 0; i < n_coeffs; i++) {
      if (again->data[i] != first->data[i]) {
        PRINT_ERR("mfcc set_power: coefficient %d gave %f, then %f\n", i,
                  first->data[i], again->data[i]);
        return 1;
      }
    }
    del_aubio_mfcc(o);
    del_cvec(spec);
    del_fvec(first);
    del_fvec(again);
  }

  return test_on_signal();
}
