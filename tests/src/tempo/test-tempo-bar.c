/* The bar position, aubio_tempo_get_bar_beat() and friends: clicks on
   every beat at 120 bpm over a bass note that changes on each downbeat. After
   20 s, the beats tempo reports should carry their place in the bar. */
#include <aubio.h>
#include "utils_tests.h"

#define SR 30000
#define HOP 500
#define WIN 4096

static int test_bar(uint_t bar) {
  const double two_pi = 6.283185307179586, period = 0.5;
  const double notes[4] = {55., 82.41, 65.41, 98.};
  uint_t n, i, right = 0, total = 0, beat;
  double phase = 0.;
  int err = 0;
  fvec_t *in = new_fvec(HOP), *out = new_fvec(1);
  aubio_tempo_t *o = new_aubio_tempo("default", WIN, HOP, SR);
  if (!in || !out || !o)
    return 1;
  if (aubio_tempo_set_bar_length(o, bar) != 0)
    err = 1;
  for (n = 0; n + HOP <= 40 * SR; n += HOP) {
    for (i = 0; i < HOP; i++) {
      double t = (double)(n + i) / SR, tb;
      beat = (uint_t)floor(t / period);
      tb = t - beat * period;
      phase += two_pi * notes[(beat / bar) % 4] / SR;
      in->data[i] = (smpl_t)(0.6 * exp(-tb / 0.01) * sin(two_pi * 1500. * tb) +
                             0.3 * sin(phase));
    }
    aubio_tempo_do(o, in, out);
    if (out->data[0] != 0) {
      smpl_t pos = aubio_tempo_get_bar_position(o);
      double t = aubio_tempo_get_last_s(o);
      if (pos < 0 || pos >= bar) {
        PRINT_ERR("bar position %f outside [0, %d)\n", pos, bar);
        err = 1;
      }
      if (t > 20.) {
        right +=
            aubio_tempo_get_bar_beat(o) == (uint_t)floor(t / period + .5) % bar;
        total++;
      }
    }
  }
  PRINT_MSG("bar of %d: %d of %d beats in place, confidence %.2f\n", bar, right,
            total, aubio_tempo_get_bar_confidence(o));
  if (total < 30 || right < 0.9 * total)
    err = 1;
  if (!(aubio_tempo_get_bar_confidence(o) > 0) ||
      aubio_tempo_get_bar_confidence(o) > 1)
    err = 1;
  del_aubio_tempo(o);
  del_fvec(in);
  del_fvec(out);
  return err;
}

static int test_params(void) {
  int err = 0;
  aubio_tempo_t *o = new_aubio_tempo("default", WIN, HOP, SR);
  if (!o)
    return 1;
  if (aubio_tempo_get_bar_length(o) != 4 || aubio_tempo_get_bar_beat(o) != 0 ||
      aubio_tempo_get_bar_position(o) != 0 ||
      aubio_tempo_get_bar_confidence(o) != 0) {
    PRINT_ERR("unexpected bar defaults\n");
    err = 1;
  }
  EXPECT_LOGGED(if (!aubio_tempo_set_bar_length(o, 1)) return 1);
  EXPECT_LOGGED(if (!aubio_tempo_set_bar_length(o, 17)) return 1);
  if (aubio_tempo_get_bar_length(o) != 4)
    err = 1;
  if (aubio_tempo_set_bar_length(o, 3) != 0)
    err = 1;
  if (aubio_tempo_get_bar_length(o) != 3)
    err = 1;
  del_aubio_tempo(o);
  return err;
}

int main(void) {
  int err = test_params();
  err |= test_bar(4);
  err |= test_bar(3);
  aubio_cleanup();
  return err;
}
