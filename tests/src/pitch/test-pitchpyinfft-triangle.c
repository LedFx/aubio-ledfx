#include <aubio.h>
#include "utils_tests.h"
#include "pitch/pitchpyinfft_priv.h"

/* pitchpyinfft's forward filter spreads each state's probability over its
   transition band with running sums. Check them against the triangle
   multiplied out, bin by bin, for band widths from 0 to wider than the
   input, on random inputs and on inputs whose values span many orders of
   magnitude, as filtered probabilities do. */

static uint_t seed = 4242;

static double next_random(void) {
  seed = seed * 1103515245 + 12345;
  return (double)((seed >> 8) & 0xffff) / (double)0xffff;
}

static double direct(const smpl_t *src, uint_t n, uint_t half, uint_t j) {
  uint_t i;
  double sum = 0.;
  for (i = 0; i < n; i++) {
    uint_t d = i > j ? i - j : j - i;
    if (d <= half) {
      sum += (double)src[i] * (double)(half + 1 - d) / (double)(half + 1);
    }
  }
  return sum;
}

int main(void) {
  const uint_t sizes[] = {1, 2, 7, 64, 841};
  const uint_t halves[] = {0, 1, 3, 35, 100, 1000};
  uint_t s, h, t, j, failed = 0;
  for (s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++) {
    for (h = 0; h < sizeof(halves) / sizeof(halves[0]); h++) {
      uint_t n = sizes[s], half = halves[h];
      smpl_t *src = (smpl_t *)malloc(n * sizeof(smpl_t));
      smpl_t *dst = (smpl_t *)malloc(n * sizeof(smpl_t));
      double *prefix = (double *)malloc((n + 1) * sizeof(double));
      double *boxes = (double *)malloc((n + half + 1) * sizeof(double));
      for (t = 0; t < 3; t++) {
        double total = 0.;
        for (j = 0; j < n; j++) {
          double x = next_random();
          /* t = 0: uniform; t = 1: values from 1 down to 1e-30; t = 2: a
             few spikes over zeros */
          if (t == 1)
            x = pow(10., -30. * x);
          if (t == 2)
            x = (j % 97 == 5) ? x : 0.;
          src[j] = (smpl_t)x;
          total += (double)src[j];
        }
        aubio_pitchpyinfft_triangle(src, dst, n, half, prefix, boxes);
        for (j = 0; j < n; j++) {
          double want = direct(src, n, half, j);
          /* float output, and the running sums' rounding against the total */
          double tolerance = 1e-6 * want + 1e-12 * total;
          if (dst[j] < 0. || fabs((double)dst[j] - want) > tolerance) {
            PRINT_ERR("n %d half %d case %d bin %d: %.9g, expected %.9g\n", n,
                      half, t, j, (double)dst[j], want);
            failed = 1;
            break;
          }
        }
      }
      free(src);
      free(dst);
      free(prefix);
      free(boxes);
    }
  }
  return failed;
}
