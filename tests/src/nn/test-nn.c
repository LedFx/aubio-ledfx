/* src/nn: the layers the learned models share */
#include <aubio.h>
#include "utils_tests.h"
#include "nn/nn.h"

static int near(double a, double b, double tol) { return fabs(a - b) <= tol; }

// y = W x + b, row by row
static int test_dense(void) {
  static const float w[6] = {1.f, 2.f, 3.f, -1.f, .5f, .25f};
  static const float b[2] = {.5f, -2.f};
  const aubio_nn_dense_t l = {3, 2, w, b};
  const float x[3] = {1.f, -1.f, 2.f};
  float y[2];
  aubio_nn_dense(&l, x, y);
  return !(y[0] == 5.5f && y[1] == -3.f);
}

// a causal convolution against the sum it stands for, over more steps than
// its history holds
static int test_conv(void) {
  enum { NIN = 2, NOUT = 2, K = 3, D = 2, N = 13 };
  static const float w[NOUT * K * NIN] = {1.f,  2.f, 3.f,  4.f,  5.f, 6.f,
                                          -1.f, .5f, .25f, -2.f, 0.f, 1.f};
  static const float b[NOUT] = {.5f, -1.f};
  const aubio_nn_conv_t c = {NIN, NOUT, K, D, w, b};
  float hist[AUBIO_NN_CONV_SPAN(K, D) * NIN] = {0.f}, y[NOUT];
  float x[N][NIN];
  uint_t n, i, j, k, pos = 0;
  for (n = 0; n < N; n++) {
    x[n][0] = (float)(n + 1);
    x[n][1] = (float)(n * n) - 3.f;
    aubio_nn_conv_step(&c, x[n], hist, &pos, y);
    for (j = 0; j < NOUT; j++) {
      double want = b[j];
      for (k = 0; k < K; k++) {
        uint_t ago = (K - 1 - k) * D;
        if (ago > n)
          continue; // before the first input: zeros
        for (i = 0; i < NIN; i++)
          want += (double)w[(j * K + k) * NIN + i] * x[n - ago][i];
      }
      if (y[j] != want) {
        PRINT_ERR("conv: step %d, output %d is %f, not %f\n", n, j, y[j], want);
        return 1;
      }
    }
  }
  return 0;
}

// one GRU step against the equations of PyTorch's nn.GRU, in double
static int test_gru(void) {
  enum { NIN = 3, H = 2 };
  static const float wih[3 * H * NIN] = {.1f,  -.2f,  .3f,  .4f,  .5f,   -.6f,
                                         -.7f, .8f,   .9f,  .15f, -.25f, .35f,
                                         .45f, -.55f, .65f, .75f, .85f,  -.95f};
  static const float whh[3 * H * H] = {.2f, -.1f, .3f,  .4f,  -.5f,  .6f,
                                       .7f, -.8f, .05f, .15f, -.25f, .35f};
  static const float bih[3 * H] = {.1f, -.1f, .2f, -.2f, .3f, -.3f};
  static const float bhh[3 * H] = {-.05f, .05f, .1f, -.1f, .15f, -.15f};
  const aubio_nn_gru_t g = {NIN, H, wih, whh, bih, bhh};
  const float x[NIN] = {.5f, -1.f, .25f};
  float h[H] = {.3f, -.4f}, scratch[AUBIO_NN_GRU_SCRATCH(H)];
  double gi[3 * H], gh[3 * H], want[H];
  uint_t i, j;
  for (i = 0; i < 3 * H; i++) {
    gi[i] = bih[i];
    gh[i] = bhh[i];
    for (j = 0; j < NIN; j++)
      gi[i] += (double)wih[i * NIN + j] * x[j];
    for (j = 0; j < H; j++)
      gh[i] += (double)whh[i * H + j] * h[j];
  }
  for (i = 0; i < H; i++) {
    double r = 1. / (1. + exp(-(gi[i] + gh[i])));
    double z = 1. / (1. + exp(-(gi[H + i] + gh[H + i])));
    double n = tanh(gi[2 * H + i] + r * gh[2 * H + i]);
    want[i] = (1. - z) * n + z * h[i];
  }
  aubio_nn_gru_step(&g, x, h, scratch);
  for (i = 0; i < H; i++)
    if (!near(h[i], want[i], 1e-6)) {
      PRINT_ERR("gru: unit %d is %f, not %f\n", i, h[i], want[i]);
      return 1;
    }
  return 0;
}

// two classes, three trees: tree t adds to class t % 2
static int test_trees(void) {
  // tree 0: x0 <= 0.5 ? leaf 0 : leaf 1; tree 1: leaf 2; tree 2: x1 <= -1 ?
  // leaf 3 : (x0 <= 2 ? leaf 4 : leaf 5)
  static const short root[3] = {0, ~2, 1};
  static const unsigned char feat[3] = {0, 1, 0};
  static const float thr[3] = {.5f, -1.f, 2.f};
  static const short left[3] = {~0, ~3, ~4};
  static const short right[3] = {~1, 2, ~5};
  static const float leaf[6] = {1.f, 2.f, 10.f, 100.f, 200.f, 300.f};
  const aubio_nn_trees_t t = {3, 2, root, feat, thr, left, right, leaf};
  const float a[2] = {.5f, 0.f}, b[2] = {3.f, -1.f};
  double s[2];
  aubio_nn_trees_sum(&t, a, s);
  if (s[0] != 201. || s[1] != 10.)
    return 1;
  aubio_nn_trees_sum(&t, b, s);
  if (s[0] != 102. || s[1] != 10.)
    return 1;
  return 0;
}

// the activations, the softmax and the scaling
static int test_activations(void) {
  static const float mu[3] = {1.f, 0.f, -1.f}, isd[3] = {2.f, .5f, 1.f};
  const aubio_nn_scale_t sc = {3, mu, isd};
  float x[3] = {2.f, 0.f, 0.f}, v[3] = {-1.f, 0.f, 2.f};
  double p[3] = {1., 2., 3.};
  x[1] = sqrtf(-1.f); // NaN reads as 0
  aubio_nn_scale(&sc, x, x);
  if (x[0] != 2.f || x[1] != 0.f || x[2] != 1.f)
    return 1;
  aubio_nn_relu(v, 3);
  if (v[0] != 0.f || v[1] != 0.f || v[2] != 2.f)
    return 1;
  aubio_nn_tanh(v, 3);
  if (v[0] != 0.f || !near(v[2], tanh(2.), 1e-6))
    return 1;
  aubio_nn_softmax(p, 3);
  if (!near(p[0] + p[1] + p[2], 1., 1e-12) || !(p[2] > p[1] && p[1] > p[0]))
    return 1;
  if (!near(p[2] / p[1], exp(1.), 1e-12))
    return 1;
  if (aubio_nn_sigmoidf(0.f) != .5f || aubio_nn_sigmoid(0.) != .5)
    return 1;
  if (!near(aubio_nn_sigmoid(2.), 1. / (1. + exp(-2.)), 1e-15))
    return 1;
  return 0;
}

int main(void) {
  int err = 0;
  if (test_dense()) {
    PRINT_ERR("dense\n");
    err = 1;
  }
  if (test_conv()) {
    PRINT_ERR("conv\n");
    err = 1;
  }
  if (test_gru()) {
    PRINT_ERR("gru\n");
    err = 1;
  }
  if (test_trees()) {
    PRINT_ERR("trees\n");
    err = 1;
  }
  if (test_activations()) {
    PRINT_ERR("activations\n");
    err = 1;
  }
  if (!err)
    PRINT_MSG("nn: dense, conv, gru, trees and activations as expected\n");
  return err;
}
