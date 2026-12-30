#include <math.h>
#include "aubio.h"
#include "aubio_priv.h"
#include "utils_tests.h"
#include "spectral/dct_priv.h"
#include "spectral/spectral_priv.h"

#if defined(AUBIO_DCT_FFTW)
#define DCT_NAME "FFTW"
#elif defined(AUBIO_DCT_ACCELERATE)
#define DCT_NAME "Accelerate"
#elif defined(AUBIO_DCT_IPP)
#define DCT_NAME "Intel IPP"
#else
#define DCT_NAME "ooura"
#endif

// The largest error allowed, as a part of the largest output. Measured on
// x86_64: up to 1.2e-6 in float and 1.3e-13 in double. A step in float leaves
// about 1e-7, far over the limit in double.
#if HAVE_AUBIO_DOUBLE
#define DCT_TOLERANCE 1e-12
#else
#define DCT_TOLERANCE 2e-5
#endif

#define MAX_SIZE 1024

// aubio_is_vdsp_size against the list of the sizes f * 2 ** n
static int test_vdsp_sizes(void) {
  static const uint_t f[] = {1, 3, 5, 15};
  uint_t size, i, n;
  for (size = 0; size <= 4096; size++) {
    uint_t listed = 0;
    for (i = 0; i < 4; i++) {
      for (n = 4; n <= 12; n++) {
        listed |= (f[i] << n) == size;
      }
    }
    if (aubio_is_vdsp_size(size) != listed) {
      PRINT_ERR("aubio_is_vdsp_size(%d) is not %d\n", size, listed);
      return 1;
    }
  }
  return 0;
}

// the DCT type II (or its inverse, type III) with orthonormal scaling, from
// its definition, in double. cosines[m] is cos(PI * m / (2 * size)).
static void dct_definition(const double *cosines, const smpl_t *in, double *out,
                           uint_t size, int inverse) {
  double first = sqrt(1. / size), other = sqrt(2. / size);
  uint_t j, k;
  for (j = 0; j < size; j++) {
    out[j] = 0.;
  }
  for (k = 0; k < size; k++) {
    double scale = k ? other : first;
    // m is k * (2 * j + 1), modulo the period of the cosine
    uint_t m = k;
    for (j = 0; j < size; j++) {
      if (inverse) {
        out[j] += scale * in[k] * cosines[m];
      } else {
        out[k] += scale * in[j] * cosines[m];
      }
      m = (m + 2 * k) % (4 * size);
    }
  }
}

// do and rdo of one size against the definition, adding to max_error, and with
// the input as the output
static int test_size(uint_t size, double *max_error) {
  static double cosines[4 * MAX_SIZE], expected[MAX_SIZE];
  uint_t i, inverse, seed = size;
  uint_t logged = aubio_tests_logged;
  fvec_t *in = new_fvec(size);
  fvec_t *out = new_fvec(size);
  fvec_t *same = new_fvec(size);
  aubio_dct_t *dct;
  if (!in || !out || !same)
    return 1;
  for (i = 0; i < 4 * size; i++) {
    cosines[i] = cos(M_PI * i / (2. * size));
  }
  for (i = 0; i < size; i++) {
    in->data[i] = (smpl_t)utils_lcg_noise(&seed);
  }
  aubio_tests_capture_log();
  dct = new_aubio_dct(size);
  aubio_log_reset();
  if (!dct)
    return 1;
  for (inverse = 0; inverse < 2; inverse++) {
    double largest = 0., error = 0.;
    fvec_set_all(out, 0.);
    aubio_tests_capture_log();
    if (inverse) {
      aubio_dct_rdo(dct, in, out);
    } else {
      aubio_dct_do(dct, in, out);
    }
    aubio_log_reset();
    dct_definition(cosines, in->data, expected, size, inverse);
    for (i = 0; i < size; i++) {
      double difference = fabs(out->data[i] - expected[i]);
      if (fabs(expected[i]) > largest)
        largest = fabs(expected[i]);
      // a NaN is an error too, and stays: nothing is greater
      if (isnan(difference) || difference > error)
        error = difference;
    }
    error /= largest;
    if (!(error <= DCT_TOLERANCE)) {
      PRINT_ERR("dct of size %d: %s is off by %g\n", size,
                inverse ? "rdo" : "do", error);
      return 1;
    }
    if (error > *max_error)
      *max_error = error;
    fvec_copy(in, same);
    if (inverse) {
      aubio_dct_rdo(dct, same, same);
    } else {
      aubio_dct_do(dct, same, same);
    }
    for (i = 0; i < size; i++) {
      if (same->data[i] != out->data[i]) {
        PRINT_ERR("dct of size %d: %s into its input gives %f at %d, not %f\n",
                  size, inverse ? "rdo" : "do", same->data[i], i, out->data[i]);
        return 1;
      }
    }
  }
  if (aubio_tests_logged != logged) {
    PRINT_ERR("dct of size %d logged an error or a warning\n", size);
    return 1;
  }
  del_aubio_dct(dct);
  del_fvec(in);
  del_fvec(out);
  del_fvec(same);
  return 0;
}

static int test_sizes(void) {
  uint_t size;
  double max_error = 0.;
  for (size = 1; size <= MAX_SIZE; size++) {
    if (size > 128 && !aubio_is_vdsp_size(size))
      continue;
    if (test_size(size, &max_error))
      return 1;
  }
  PRINT_MSG("dct: sizes 1 to 128, and f * 2 ** n up to %d, with %s: largest "
            "error %g\n",
            MAX_SIZE, DCT_NAME, max_error);
  return 0;
}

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

static void keep_message(sint_t level, const char_t *message, void *data) {
  (void)level;
  snprintf((char *)data, 256, "%s", message);
}

// the last error is the reason
static int test_refused_size(uint_t size, const char *reason) {
  char message[256] = "";
  aubio_dct_t *dct;
  aubio_log_set_level_function(AUBIO_LOG_ERR, keep_message, message);
  dct = new_aubio_dct(size);
  aubio_log_reset();
  if (dct || !strstr(message, reason)) {
    PRINT_ERR("dct of size %u gave: %s\n", size, message);
    del_aubio_dct(dct);
    return 1;
  }
  return 0;
}

int main(void) {
  int return_code = 0;
  uint_t win_s = 32;         // window size
  uint_t i, j, n_iters = 10; // number of iterations
  // create dct object
  aubio_dct_t *dct = new_aubio_dct(win_s);
  aubio_dct_t *tmp;

  if (test_refused_size(0, "size > 0, requested 0"))
    return 1;
#ifdef AUBIO_DCT_OOURA
  // the size of ooura's table wraps around in 32 bits
  if (test_refused_size(1u << 30, "size 1073741824 is too large"))
    return 1;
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

  if (test_vdsp_sizes() || test_sizes())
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
