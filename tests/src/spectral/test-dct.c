#include <math.h>
#include "aubio.h"
#include "aubio_priv.h"
#include "utils_tests.h"

// do and rdo must refuse an input or an output that is not of the dct's size:
// log an error, and neither read nor write past the end of either. An output
// that was not touched still holds the value it was filled with.
static int test_wrong_lengths(uint_t size) {
  // of the input and of the output
  const uint_t lengths[][2] = {
      {1, size}, {size - 1, size},    {size + 1, size}, {4 * size, size},
      {size, 1}, {size, size - 1},    {size, size + 1}, {size, 4 * size},
      {1, 1},    {4 * size, 4 * size}};
  uint_t i, j;
  aubio_dct_t *dct = new_aubio_dct(size);
  if (!dct)
    return 1;
  for (i = 0; i < sizeof(lengths) / sizeof(lengths[0]); i++) {
    fvec_t *in = new_fvec(lengths[i][0]);
    fvec_t *out = new_fvec(lengths[i][1]);
    if (!in || !out)
      return 1;
    fvec_set_all(in, 1.);
    fvec_set_all(out, 42.);
    EXPECT_LOGGED(aubio_dct_do(dct, in, out));
    EXPECT_LOGGED(aubio_dct_rdo(dct, in, out));
    for (j = 0; j < out->length; j++) {
      if (out->data[j] != 42.) {
        PRINT_ERR("dct of size %d wrote an output of %d for an input of %d\n",
                  size, out->length, in->length);
        return 1;
      }
    }
    del_fvec(in);
    del_fvec(out);
  }
  del_aubio_dct(dct);
  return 0;
}

int main(void) {
  int return_code = 0;
  uint_t win_s = 32;         // window size
  uint_t i, j, n_iters = 10; // number of iterations
  // create dct object
  aubio_dct_t *dct = new_aubio_dct(win_s);
  aubio_dct_t *tmp;

  EXPECT_LOGGED(if (new_aubio_dct(0)) return 1);
#if !defined(HAVE_ACCELERATE) && !defined(HAVE_FFTW3) &&                       \
    !defined(HAVE_INTEL_IPP)
  // the size of ooura's table wraps around in 32 bits
  EXPECT_LOGGED(if (new_aubio_dct(1u << 30)) return 1);
#endif

  fvec_t *in = new_fvec(win_s);     // input buffer
  fvec_t *dctout = new_fvec(win_s); // output buffer
  fvec_t *out = new_fvec(win_s);    // input buffer

  if ((tmp = new_aubio_dct(1)) == 0)
    return 1;
  // aubio_dct_do(tmp, dctout, out);
  // aubio_dct_rdo(tmp, dctout, out);
  del_aubio_dct(tmp);

  // 12 is computed without an FFT, unless aubio is built with fftw3 or IPP
  if (test_wrong_lengths(12) || test_wrong_lengths(win_s))
    return 1;

  if (!dct || !in || !dctout) {
    return_code = 1;
    return return_code;
  }

  in->data[0] = 1.;
  for (i = 0; i < n_iters; i++) {
    aubio_dct_do(dct, in, dctout);
    aubio_dct_rdo(dct, dctout, out);
    for (j = 0; j < in->length; j++) {
      return_code += (ABS(in->data[j] - out->data[j]) > 10.e-4);
    }
  }

  fvec_print(in);
  fvec_print(dctout);
  fvec_print(out);

  del_fvec(dctout);
  del_fvec(in);
  del_fvec(out);
  del_aubio_dct(dct);

  return return_code;
}
