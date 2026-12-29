/* The phase advance, aubio_tempo_set_phase_advance_s(): clicks at 100 bpm,
   then 140 bpm, through two trackers, one with no advance and one with 26 ms.
   The advanced one should give the same beats, each 26 ms earlier within a
   hop, never two within half a period, with its phase and bar position
   moved by 26 ms in beats at the period, and the same tempo. With an advance
   of 0, the output should be the same as with none, bit for bit. */
#include <aubio.h>
#include "utils_tests.h"

#define SR 30000
#define HOP 500
#define WIN 4096
#define SECONDS 40
#define MAXBEATS 200

static smpl_t click(uint_t n) {
  /* 100 bpm for 20 s, then 140 bpm */
  double t = (double)n / SR, tb;
  if (t < 20.)
    tb = fmod(t - .5, .6);
  else
    tb = fmod(t - 20., 60. / 140.);
  if (t < .5)
    return 0.;
  return (smpl_t)(0.6 * exp(-tb / 0.004) * sin(6.283185307179586 * 1500. * tb));
}

static int test_advance(smpl_t ms) {
  uint_t n, i, na = 0, nb = 0, k, close = 0, phases = 0;
  double ta[MAXBEATS], tb[MAXBEATS], adv = ms / 1000., hop = (double)HOP / SR;
  int err = 0;
  fvec_t *in = new_fvec(HOP), *oa = new_fvec(1), *ob = new_fvec(1);
  aubio_tempo_t *a = new_aubio_tempo("default", WIN, HOP, SR),
                *b = new_aubio_tempo("default", WIN, HOP, SR);
  if (!in || !oa || !ob || !a || !b)
    return 1;
  if (aubio_tempo_set_phase_advance_ms(b, ms) != 0)
    err = 1;
  for (n = 0; n + HOP <= SECONDS * SR; n += HOP) {
    smpl_t pa, pb, period;
    double d;
    for (i = 0; i < HOP; i++)
      in->data[i] = click(n + i);
    aubio_tempo_do(a, in, oa);
    aubio_tempo_do(b, in, ob);
    if (oa->data[0] != 0 && na < MAXBEATS)
      ta[na++] = ((double)n + (oa->data[0] - 1.) * HOP) / SR;
    if (ob->data[0] != 0 && nb < MAXBEATS)
      tb[nb++] = ((double)n + (ob->data[0] - 1.) * HOP) / SR;
    if (aubio_tempo_get_bpm(a) != aubio_tempo_get_bpm(b)) {
      PRINT_ERR("advance %.0f ms moved the tempo at %.2f s\n", ms,
                (double)n / SR);
      err = 1;
    }
    pa = aubio_tempo_get_phase(a);
    pb = aubio_tempo_get_phase(b);
    period = aubio_tempo_get_period_s(a);
    if (pa <= 0 || period <= 0)
      continue;
    d = pb - pa - adv / period;
    d -= floor(d + .5);
    if (fabs(d) > 1e-4) {
      PRINT_ERR("phase %f, advanced %f at %.2f s\n", pa, pb, (double)n / SR);
      err = 1;
    }
    d = aubio_tempo_get_bar_position(b) - aubio_tempo_get_bar_position(a) -
        adv / period;
    d = fmod(d + 6., 4.) - 2.;
    if (fabs(d) > 1e-4) {
      PRINT_ERR("bar position moved by %f at %.2f s\n", d, (double)n / SR);
      err = 1;
    }
    phases++;
  }
  /* the beats of the last second may fall either side of the end */
  while (na > 0 && ta[na - 1] > SECONDS - 1.)
    na--;
  while (nb > 0 && tb[nb - 1] > SECONDS - 1. - adv)
    nb--;
  if (na != nb || na < 70) {
    PRINT_ERR("%d beats, %d with an advance of %.0f ms\n", na, nb, ms);
    err = 1;
  }
  for (k = 0; k < na && k < nb; k++) {
    double early = ta[k] - tb[k];
    /* where the phase jumps, both come on the hop of the jump */
    if (early < -1e-6 || early > adv + hop) {
      PRINT_ERR("beat at %.3f s came %.1f ms early\n", ta[k], early * 1e3);
      err = 1;
    }
    close += fabs(early - adv) < hop;
    if (k > 0 && tb[k] - tb[k - 1] < .2) {
      PRINT_ERR("two beats at %.3f and %.3f s\n", tb[k - 1], tb[k]);
      err = 1;
    }
  }
  PRINT_MSG("advance %.0f ms: %d beats, %d within a hop of %.0f ms early, "
            "%d phases checked\n",
            ms, nb, close, ms, phases);
  if (close < .95 * na || phases < 1000)
    err = 1;
  del_aubio_tempo(a);
  del_aubio_tempo(b);
  del_fvec(in);
  del_fvec(oa);
  del_fvec(ob);
  return err;
}

static int test_zero(void) {
  uint_t n, i;
  int err = 0;
  fvec_t *in = new_fvec(HOP), *oa = new_fvec(1), *ob = new_fvec(1);
  aubio_tempo_t *a = new_aubio_tempo("default", WIN, HOP, SR),
                *b = new_aubio_tempo("default", WIN, HOP, SR);
  if (!in || !oa || !ob || !a || !b)
    return 1;
  if (aubio_tempo_set_phase_advance_s(b, 0.) != 0)
    err = 1;
  for (n = 0; n + HOP <= 20 * SR; n += HOP) {
    for (i = 0; i < HOP; i++)
      in->data[i] = click(n + i);
    aubio_tempo_do(a, in, oa);
    aubio_tempo_do(b, in, ob);
    if (oa->data[0] != ob->data[0] ||
        aubio_tempo_get_phase(a) != aubio_tempo_get_phase(b) ||
        aubio_tempo_get_pulse(a) != aubio_tempo_get_pulse(b) ||
        aubio_tempo_get_bar_position(a) != aubio_tempo_get_bar_position(b) ||
        aubio_tempo_get_last(a) != aubio_tempo_get_last(b)) {
      PRINT_ERR("an advance of 0 changed the output at %.2f s\n",
                (double)n / SR);
      err = 1;
      break;
    }
  }
  del_aubio_tempo(a);
  del_aubio_tempo(b);
  del_fvec(in);
  del_fvec(oa);
  del_fvec(ob);
  return err;
}

static int test_params(void) {
  int err = 0;
  aubio_tempo_t *o = new_aubio_tempo("default", WIN, HOP, SR);
  if (!o)
    return 1;
  if (aubio_tempo_get_phase_advance_s(o) != 0)
    err = 1;
  EXPECT_LOGGED(if (!aubio_tempo_set_phase_advance_ms(o, -1.)) return 1);
  EXPECT_LOGGED(if (!aubio_tempo_set_phase_advance_s(o, (smpl_t).21)) return 1);
  if (aubio_tempo_get_phase_advance_s(o) != 0)
    err = 1;
  if (aubio_tempo_set_phase_advance_ms(o, 200.) != 0)
    err = 1;
  if (aubio_tempo_set_phase_advance_ms(o, 26.) != 0)
    err = 1;
  if (fabs(aubio_tempo_get_phase_advance_ms(o) - 26.) > 1e-3)
    err = 1;
  if (fabs(aubio_tempo_get_phase_advance_s(o) - .026) > 1e-6)
    err = 1;
  del_aubio_tempo(o);
  return err;
}

int main(void) {
  int err = 0;
  err |= test_params();
  err |= test_zero();
  err |= test_advance(15.);
  err |= test_advance(26.);
  err |= test_advance(40.);
  aubio_cleanup();
  return err;
}
