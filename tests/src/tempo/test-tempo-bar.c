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

/* x, moved by whole beats to from -bar / 2 to bar / 2 */
static double wrapped(double x, double bar) {
  return x - bar * floor(x / bar + .5);
}

/* The position moves on every hop as the phase does. Drums whose hits are up to
   40 ms early or late make the phase step back, also over a beat that was just
   counted: the position went on a whole beat then, and back on the next hop.
   It may be moved by whole beats only where the phase passes a beat that it
   hasn't passed yet: when another beat of the bar is taken for the first, or
   tempo doesn't count this one. With an advance it is that much further. */
static int test_every_hop(const char_t *method) {
  const uint_t bar = 4;
  const double period = 60. / 126, advance = .05;
  uint_t n, i, back = 0, jumps = 0, apart = 0, wrong_beat = 0, seed = 7;
  uint_t beat = 0, again = 0;
  double hit = 0, level = 0, last = 0, last_phase = 0;
  fvec_t *in = new_fvec(HOP), *out = new_fvec(1);
  aubio_tempo_t *o = new_aubio_tempo(method, WIN, HOP, SR);
  aubio_tempo_t *early = new_aubio_tempo(method, WIN, HOP, SR);
  if (!in || !out || !o || !early ||
      aubio_tempo_set_phase_advance_s(early, (smpl_t)advance))
    return 1;
  for (n = 0; n < 120 * SR / HOP; n++) {
    double position, phase, step;
    for (i = 0; i < HOP; i++) {
      double t = (n * HOP + i) / (double)SR;
      if (t >= hit && t >= beat * period / 2 - .05) {
        /* the next hit, on an eighth */
        beat++;
        hit = beat * period / 2 + .04 * utils_lcg_noise(&seed);
        level = (beat % 2 ? .3 : .8) + .2 * utils_lcg_noise(&seed);
      }
      in->data[i] = (smpl_t)(.001 * utils_lcg_noise(&seed));
      if (t >= hit)
        in->data[i] +=
            (smpl_t)(level * exp((hit - t) / .03) * utils_lcg_noise(&seed));
    }
    aubio_tempo_do(o, in, out);
    aubio_tempo_do(early, in, out);
    position = aubio_tempo_get_bar_position(o);
    phase = aubio_tempo_get_phase(o);
    if (last_phase > 0 && phase > 0) {
      step = wrapped(phase - last_phase, 1);
      if (phase - last_phase > .5) {
        back++;
        again = 1;
      }
      if ((phase - last_phase > -.5 || again) &&
          fabs(wrapped(position - last - step, bar)) > 1e-3)
        jumps++;
      if (phase - last_phase < -.5)
        again = 0;
    }
    if (phase > 0) {
      step = advance / aubio_tempo_get_period_s(o);
      if (fabs(wrapped(aubio_tempo_get_bar_position(early) - position - step,
                       bar)) > 1e-3)
        apart++;
    }
    if (aubio_tempo_get_bar_beat(o) != (uint_t)floor(position) ||
        aubio_tempo_get_bar_beat(early) !=
            (uint_t)floor(aubio_tempo_get_bar_position(early)))
      wrong_beat++;
    last = position;
    last_phase = phase;
  }
  PRINT_MSG("%s: the phase stepped back over a beat %d times, the position "
            "jumped %d times\n",
            method, back, jumps);
  if (back == 0 || jumps || apart || wrong_beat)
    PRINT_ERR("%s: %d steps back, %d jumps, %d hops not the advance apart, %d "
              "hops with another beat than the position\n",
              method, back, jumps, apart, wrong_beat);
  del_aubio_tempo(o);
  del_aubio_tempo(early);
  del_fvec(in);
  del_fvec(out);
  return back == 0 || jumps || apart || wrong_beat;
}

int main(void) {
  int err = test_params();
  err |= test_every_hop("default");
  err |= test_every_hop("beatnn");
  err |= test_bar(4);
  err |= test_bar(3);
  aubio_cleanup();
  return err;
}
