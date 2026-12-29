#include <aubio.h>
#include "utils_tests.h"
#include "pitch/pitchpyinfft_priv.h"

/* pitchpyinfft's Viterbi step takes, for each state, the best of its
   neighbours' scores plus the log weight of the move. Check
   aubio_pitchpyinfft_band_max against that maximum taken neighbour by
   neighbour, in the same order, so the outputs must be equal to the bit:
   for band widths from 0 to wider than the input, on random log
   probabilities, with -inf (states with no probability) and NaN among
   them. */

static uint_t seed = 1234;

static smpl_t direct(const smpl_t *src, const smpl_t *weights, uint_t n,
                     uint_t half, uint_t j) {
  uint_t k;
  smpl_t best = -INFINITY;
  for (k = 0; k < 2 * half + 1; k++) {
    sint_t i = (sint_t)j + (sint_t)half - (sint_t)k;
    smpl_t x;
    if (i < 0 || i >= (sint_t)n)
      continue;
    x = src[i] + weights[k];
    best = x > best ? x : best;
  }
  return best;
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
      smpl_t *weights = (smpl_t *)malloc((2 * half + 1) * sizeof(smpl_t));
      for (j = 0; j < 2 * half + 1; j++) {
        weights[j] = (smpl_t)(-10. * (1. + utils_lcg_noise(&seed)));
      }
      for (t = 0; t < 3; t++) {
        for (j = 0; j < n; j++) {
          /* t = 0: log probabilities; t = 1: some -inf; t = 2: some NaN */
          src[j] = (smpl_t)(-50. * (1. + utils_lcg_noise(&seed)));
          if (t == 1 && j % 5 == 2)
            src[j] = -INFINITY;
          if (t == 2 && j % 31 == 3)
            src[j] = (smpl_t)NAN;
        }
        aubio_pitchpyinfft_band_max(src, weights, dst, n, half);
        for (j = 0; j < n; j++) {
          smpl_t want = direct(src, weights, n, half, j);
          if (memcmp(&dst[j], &want, sizeof(smpl_t)) != 0) {
            PRINT_ERR("n %d half %d case %d state %d: %.9g, expected %.9g\n", n,
                      half, t, j, (double)dst[j], (double)want);
            failed = 1;
            break;
          }
        }
      }
      free(src);
      free(dst);
      free(weights);
    }
  }
  return failed;
}
