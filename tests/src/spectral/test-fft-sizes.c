#include <aubio.h>
#include "utils_tests.h"

/* aubio_fft against the DFT in double precision, for every power of two
   from 2 to 8192: sizes under 32 run on ooura, larger ones on pffft where
   it's built in. Under 32, a size the build's backend refuses is skipped:
   Accelerate takes 16 and up, Intel IPP 8 and up. Odd sizes run in the builds
   with FFTW, the only backend that takes them. Checks the layout of the
   complex spectrum, [ r0, r1, ..., rN/2, iN/2-1, ..., i1 ] with the e^-j sign
   (an odd size has no bin at half the rate, and its last bin an imaginary
   part: [ r0, ..., rN/2, iN/2, ..., i1 ]), its inverse, and input whose data
   isn't aligned for SIMD. */

static int check(uint_t n, uint_t offset) {
  uint_t i, k;
  int failed = 0;
  /* the input, offset floats into a larger buffer */
  fvec_t *store, in, *spec, *back;
  aubio_fft_t *fft = new_aubio_fft(n);
  double maxmag = 0., maxerr = 0., maxback = 0.;
  if (!fft) {
    if (n < 32) {
      PRINT_MSG("fft %d: not supported by this build's FFT, skipped\n", n);
      return 0;
    }
    return 1;
  }
  store = new_fvec(n + offset);
  spec = new_fvec(n);
  back = new_fvec(n);
  if (!spec || !back || !store)
    return 1;
  in.length = n;
  in.data = store->data + offset;
  for (i = 0; i < n; i++) {
    in.data[i] = (smpl_t)(sin(0.1 * i) + 0.5 * cos(1.3 * i + 0.2) +
                          0.25 * ((i * 7919) % 13) / 13.);
  }
  aubio_fft_do_complex(fft, &in, spec);
  for (k = 0; k <= n / 2; k++) {
    double re = 0., im = 0., gr, gi, err;
    for (i = 0; i < n; i++) {
      double a = -2. * M_PI * (double)((i * k) % n) / (double)n;
      re += in.data[i] * cos(a);
      im += in.data[i] * sin(a);
    }
    gr = spec->data[k];
    gi = (k == 0 || 2 * k == n) ? 0. : spec->data[n - k];
    err = sqrt((gr - re) * (gr - re) + (gi - im) * (gi - im));
    if (err > maxerr)
      maxerr = err;
    if (sqrt(re * re + im * im) > maxmag)
      maxmag = sqrt(re * re + im * im);
  }
  aubio_fft_rdo_complex(fft, spec, back);
  for (i = 0; i < n; i++) {
    double e = fabs((double)back->data[i] - (double)in.data[i]);
    if (e > maxback)
      maxback = e;
  }
  /* float transforms: about 1e-7 of the largest bin, a little more for
     the largest sizes */
  if (maxerr > 2e-6 * maxmag || maxback > 2e-5) {
    PRINT_ERR("fft %d (offset %d): error %g of %g, round trip %g\n", n, offset,
              maxerr, maxmag, maxback);
    failed = 1;
  }
  del_aubio_fft(fft);
  del_fvec(spec);
  del_fvec(back);
  del_fvec(store);
  return failed;
}

int main(void) {
  uint_t n, failed = 0;
  for (n = 2; n <= 8192; n *= 2) {
    failed |= check(n, 0);
    failed |= check(n, 1);
  }
#ifdef HAVE_FFTW3
  for (n = 3; n <= 1025; n = n < 33 ? n + 2 : 2 * n - 1) {
    failed |= check(n, 0);
    failed |= check(n, 1);
  }
#endif
  return failed;
}
