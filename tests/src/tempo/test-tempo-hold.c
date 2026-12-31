/* The beat goes on through a short silence, evenly and from where it was, and
   rests after it. Without a silence, for the first beat of one, and once the sound
   is back, all is as with a hold of 0 */
#include <aubio.h>
#include <string.h>
#include "tempo/tempo_priv.h"
#include "utils_tests.h"

#define SR 30000
#define HOP 500
#define WIN 4096
/* the clicks are at 120 bpm, and stop at 0.4 of a beat */
#define STOP (102 * SR / 10)

/* clicks every click_s seconds, and a tone that changes with each bar, in noise
   that is louder than the threshold, -90 dB. They go on in time after a silence
   from STOP to back */
static double click_s = .5;
static void make_hop(fvec_t *in, uint_t n, uint_t back, uint_t *seed) {
  uint_t i;
  for (i = 0; i < HOP; i++) {
    const double at = (double)(n + i) / SR, t = fmod(at, click_s);
    const double tone = fmod(at, 4.) < 2. ? 220. : 660.;
    const double x = 1e-3 * utils_lcg_noise(seed) +
                     .1 * sin(6.283185307179586 * tone * at) +
                     .6 * exp(-t / .004) * sin(6.283185307179586 * 1500. * t);
    in->data[i] = n >= STOP && n < back ? 0 : (smpl_t)x;
  }
}

/* all that a tempo object gives */
#define VALUES 11
static void read_all(aubio_tempo_t *o, const fvec_t *out, smpl_t *v) {
  v[0] = out->data[0];
  v[1] = aubio_tempo_get_phase(o);
  v[2] = aubio_tempo_get_pulse(o);
  v[3] = aubio_tempo_get_bpm(o);
  v[4] = aubio_tempo_get_period(o);
  v[5] = aubio_tempo_get_confidence(o);
  v[6] = (smpl_t)aubio_tempo_get_bar_beat(o);
  v[7] = aubio_tempo_get_bar_position(o);
  v[8] = (smpl_t)aubio_tempo_was_tatum(o);
  v[9] = aubio_tempo_get_last_tatum(o);
  v[10] = aubio_tempo_get_last_s(o);
}

/* how far a is from b in a circle of the size round */
static double apart(double a, double b, double round) {
  return fabs(remainder(a - b, round));
}

#define FAIL_IF(what)                                                          \
  if (what) {                                                                  \
    PRINT_ERR("%s, advance %.2f s, hold %.1f s, at %.3f s: %s\n", method,      \
              (double)advance_s, (double)hold, (double)n / SR, #what);         \
    err = 1;                                                                   \
    break;                                                                     \
  }

static int test_hold(const char_t *method, smpl_t advance_s, smpl_t hold,
                     uint_t back) {
  uint_t n, seed = 1, beats = 0, tatums = 0, came_back = 0;
  double period = 0, phase = 0, position = 0, last = 0;
  smpl_t v[VALUES], w[VALUES], kept[VALUES] = {0}, rest[VALUES] = {0};
  int err = 0;
  fvec_t *in = new_fvec(HOP), *out = new_fvec(1), *unused = new_fvec(1);
  aubio_tempo_t *o = new_aubio_tempo(method, WIN, HOP, SR);
  aubio_tempo_t *ref = new_aubio_tempo(method, WIN, HOP, SR);
  if (!in || !out || !unused || !o || !ref)
    return 1;
  if (aubio_tempo_set_phase_advance_s(o, advance_s) ||
      aubio_tempo_set_phase_advance_s(ref, advance_s) ||
      aubio_tempo_set_hold_s(o, hold) || aubio_tempo_set_hold_s(ref, 0))
    return 1;
  for (n = 0; n < back + 4 * SR; n += HOP) {
    const uint_t silent = n >= STOP && n < back ? n + HOP - STOP : 0;
    make_hop(in, n, back, &seed);
    aubio_tempo_do(o, in, out);
    aubio_tempo_do(ref, in, unused);
    read_all(o, out, v);
    read_all(ref, unused, w);
    FAIL_IF(aubio_tempo_is_holding(ref));
    if (n < STOP) {
      FAIL_IF(memcmp(v, w, sizeof(v)) || aubio_tempo_is_holding(o));
      memcpy(kept, v, sizeof(v));
      period = (double)v[4];
      phase = (double)v[1];
      position = (double)v[7];
      last = (double)v[10];
    } else if (silent && aubio_tempo_get_phase(ref) > 0) {
      /* until the beats would rest: the first beat of the silence */
      FAIL_IF(memcmp(v, w, sizeof(v)) || aubio_tempo_is_holding(o));
      FAIL_IF(silent > 1.1 * period);
      beats += v[0] != 0;
      tatums += v[8] != 0;
      last = (double)v[10];
      memcpy(rest, v, sizeof(v));
    } else if (silent && silent <= (double)hold * SR) {
      const double now = phase + silent / period;
      beats += v[0] != 0;
      tatums += v[8] != 0;
      FAIL_IF(!aubio_tempo_is_holding(o) || v[5] != 0);
      FAIL_IF(v[3] != kept[3] || v[4] != kept[4]);
      FAIL_IF(apart((double)v[1], now, 1.) > 1e-3);
      FAIL_IF(apart((double)v[7], position + silent / period, 4.) > 1e-3);
      FAIL_IF((v[0] != 0) != (v[8] == 2));
      /* on each beat, and only there */
      FAIL_IF(apart(now, 0, 1.) > .05 && beats != (uint_t)now);
      FAIL_IF(abs((int)tatums - (int)(silent / period * 4.)) > 1);
      FAIL_IF(v[0] != 0 && beats > 2 &&
              fabs((double)v[10] - last - period / SR) > 1e-3);
      last = (double)v[10];
      memcpy(rest, v, sizeof(v));
    } else if (silent) {
      FAIL_IF(aubio_tempo_is_holding(o));
      FAIL_IF(v[0] != 0 || v[1] != 0 || v[2] != 0 || v[5] != 0 || v[8] != 0);
      FAIL_IF(v[3] != rest[3] || v[4] != rest[4]);
      FAIL_IF(v[6] != rest[6] || v[7] != rest[6]);
      FAIL_IF(v[9] != rest[9] || v[10] != rest[10]);
      FAIL_IF((double)hold * SR < period && memcmp(v, w, sizeof(v)));
    } else {
      const double now = position + (n + HOP - STOP) / period;
      FAIL_IF(aubio_tempo_is_holding(o));
      /* the tracker's own */
      FAIL_IF(memcmp(v + 1, w + 1, 5 * sizeof(v[0])));
      /* no beat twice */
      FAIL_IF(v[0] != 0 && (double)v[10] - last < .4 * period / SR);
      last = (double)v[10];
      came_back += v[0] != 0;
      /* the position goes on as if there had been no silence */
      FAIL_IF(n < back + SR && back - STOP <= (double)hold * SR &&
              apart((double)v[7], now, 4.) > .3);
    }
  }
  if (!err && (fabs(period / SR - .5) > .01 || beats == 0 || came_back < 6)) {
    PRINT_ERR("%s, hold %.1f s: period %f, %d beats in the silence, %d after\n",
              method, (double)hold, period, beats, came_back);
    err = 1;
  }
  del_aubio_tempo(ref);
  del_aubio_tempo(o);
  del_fvec(unused);
  del_fvec(out);
  del_fvec(in);
  return err;
}

static int test_set_hold(void) {
  const smpl_t bad[] = {(smpl_t)-.1, (smpl_t)10.1, (smpl_t)NAN,
                        (smpl_t)INFINITY, -(smpl_t)INFINITY};
  uint_t i;
  int err = 0;
  aubio_tempo_t *o = new_aubio_tempo("default", WIN, HOP, SR);
  if (!o)
    return 1;
  err |= aubio_tempo_get_hold_s(o) != 2 || aubio_tempo_is_holding(o);
  err |= aubio_tempo_set_hold_s(o, 10) || aubio_tempo_get_hold_s(o) != 10;
  err |= aubio_tempo_set_hold_s(o, 0) || aubio_tempo_get_hold_s(o) != 0;
  err |= aubio_tempo_set_hold_s(o, 3) != 0;
  for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
    EXPECT_LOGGED(if (!aubio_tempo_set_hold_s(o, bad[i])) err = 1);
    err |= aubio_tempo_get_hold_s(o) != 3;
  }
  if (err)
    PRINT_ERR("the hold is wrong, or a wrong one was taken\n");
  del_aubio_tempo(o);
  return err;
}

/* what happens while the beat goes on */
static int test_meanwhile(const char_t *method) {
  const smpl_t hold = 3, advance_s = 0;
  const uint_t back = STOP + 8 * SR;
  uint_t n, seed = 1;
  int err = 0;
  smpl_t v[VALUES], w[VALUES];
  fvec_t *in = new_fvec(HOP), *out = new_fvec(1), *few = new_fvec(HOP - 1);
  fvec_t *fresh_out = new_fvec(1);
  aubio_tempo_t *o = new_aubio_tempo(method, WIN, HOP, SR);
  aubio_tempo_t *shorter = new_aubio_tempo(method, WIN, HOP, SR);
  aubio_tempo_t *again = new_aubio_tempo(method, WIN, HOP, SR);
  aubio_tempo_t *fresh = new_aubio_tempo(method, WIN, HOP, SR);
  aubio_tempo_t *late = new_aubio_tempo(method, WIN, HOP, SR);
  if (!in || !out || !few || !fresh_out || !o || !shorter || !again || !fresh ||
      !late || aubio_tempo_set_hold_s(late, 0))
    return 1;
  if (aubio_tempo_set_hold_s(o, 1) || aubio_tempo_set_hold_s(shorter, 10) ||
      aubio_tempo_set_hold_s(again, hold) ||
      aubio_tempo_set_hold_s(fresh, hold))
    return 1;
  for (n = 0; n < back; n += HOP) {
    const uint_t since = n < STOP ? 0 : n - STOP;
    make_hop(in, n, back, &seed);
    if (n == STOP + 9 * SR / 10) {
      /* a longer hold counts at once, and a refused block changes nothing */
      smpl_t phase = aubio_tempo_get_phase(o);
      err |= aubio_tempo_set_hold_s(o, hold);
      EXPECT_LOGGED(aubio_tempo_do(o, few, out));
      FAIL_IF(out->data[0] != 0 || !aubio_tempo_is_holding(o) ||
              aubio_tempo_get_phase(o) != phase);
      /* and a shorter one, too */
      err |= aubio_tempo_set_hold_s(shorter, (smpl_t).6);
    }
    if (n == STOP + 2 * SR)
      /* it doesn't start again */
      err |= aubio_tempo_set_hold_s(shorter, 10) ||
             aubio_tempo_set_hold_s(late, 10);
    aubio_tempo_do(late, in, out);
    FAIL_IF(aubio_tempo_is_holding(late));
    if (n == STOP + SR) {
      FAIL_IF(!aubio_tempo_is_holding(again));
      aubio_tempo_reset(again);
      FAIL_IF(aubio_tempo_is_holding(again) ||
              aubio_tempo_get_bpm(again) != 0 ||
              aubio_tempo_get_hold_s(again) != hold);
    }
    aubio_tempo_do(o, in, out);
    aubio_tempo_do(shorter, in, out);
    aubio_tempo_do(again, in, out);
    if (n >= STOP + SR) {
      /* as a new one: the tempo is forgotten, and nothing is assumed */
      read_all(again, out, v);
      aubio_tempo_do(fresh, in, fresh_out);
      read_all(fresh, fresh_out, w);
      FAIL_IF(memcmp(v, w, sizeof(v)) || aubio_tempo_is_holding(again) ||
              v[0] != 0 || v[3] != 0);
    }
    /* the first beat of the silence is as it was: that ends at 0.5 s */
    if (since > 6 * SR / 10 || since < 4 * SR / 10) {
      const uint_t on = since > SR / 2;
      FAIL_IF(aubio_tempo_is_holding(o) != (on && since < hold * SR));
      FAIL_IF(aubio_tempo_is_holding(shorter) != (on && since < 9 * SR / 10));
    }
    FAIL_IF(since >= 9 * SR / 10 && aubio_tempo_get_phase(shorter) != 0);
  }
  del_aubio_tempo(late);
  del_aubio_tempo(fresh);
  del_aubio_tempo(again);
  del_aubio_tempo(shorter);
  del_aubio_tempo(o);
  del_fvec(fresh_out);
  del_fvec(few);
  del_fvec(out);
  del_fvec(in);
  return err;
}

/* a threshold that is raised over the sound begins a silence, and one that is
   lowered again ends it. Broken blocks are a silence as well */
static int test_begins_and_ends(const char_t *method, uint_t broken) {
  const smpl_t hold = 2, advance_s = 0;
  uint_t n, seed = 1, beats = 0;
  smpl_t v[VALUES], w[VALUES];
  int err = 0;
  fvec_t *in = new_fvec(HOP), *out = new_fvec(1), *unused = new_fvec(1);
  aubio_tempo_t *o = new_aubio_tempo(method, WIN, HOP, SR);
  aubio_tempo_t *ref = new_aubio_tempo(method, WIN, HOP, SR);
  if (!in || !out || !unused || !o || !ref || aubio_tempo_set_hold_s(ref, 0))
    return 1;
  for (n = 0; n < STOP + 4 * SR; n += HOP) {
    const uint_t silent = n >= STOP && n < STOP + 3 * SR / 2;
    /* clicks all the time */
    make_hop(in, n, 0, &seed);
    if (broken && silent)
      in->data[7] = (smpl_t)NAN;
    if (!broken && (n == STOP || n == STOP + 3 * SR / 2)) {
      err |= aubio_tempo_set_silence(o, silent ? 0 : -90);
      err |= aubio_tempo_set_silence(ref, silent ? 0 : -90);
    }
    aubio_tempo_do(o, in, out);
    aubio_tempo_do(ref, in, unused);
    read_all(o, out, v);
    read_all(ref, unused, w);
    if (n < STOP + 4 * SR / 10 || n > STOP + 6 * SR / 10)
      FAIL_IF(aubio_tempo_is_holding(o) != (silent && n > STOP + SR / 2));
    beats += silent && v[0] != 0;
    FAIL_IF(!silent && memcmp(v + 1, w + 1, 5 * sizeof(v[0])));
  }
  if (!err && beats != 3) {
    PRINT_ERR("%s: %d beats in 1.5 s at 120 bpm\n", method, beats);
    err = 1;
  }
  del_aubio_tempo(ref);
  del_aubio_tempo(o);
  del_fvec(unused);
  del_fvec(out);
  del_fvec(in);
  return err;
}

/* While the beat goes on, the clicks move to 67 ms later, which only the tracker
   hears: the threshold is raised over them. When it is lowered again, the tracker
   often has a beat to come that was assumed already. None is told twice */
static int test_not_twice(const char_t *method) {
  const smpl_t hold = 10, advance_s = 0;
  uint_t n, k, same = 0;
  int err = 0;
  fvec_t *in = new_fvec(HOP), *out = new_fvec(1);
  aubio_tempo_t *o = new_aubio_tempo(method, WIN, HOP, SR);
  if (!in || !out || !o || aubio_tempo_set_hold_s(o, hold))
    return 1;
  /* the phase goes back over a beat from 17 to 20 hops */
  for (k = 12; k < 25 && !err; k++) {
    const uint_t back = STOP + 6 * SR + k * HOP;
    uint_t seed = 1;
    double last = 0;
    smpl_t before = 0;
    aubio_tempo_reset(o);
    for (n = 0; n < back + SR; n += HOP) {
      make_hop(in, n < STOP ? n : n - 4 * HOP, 0, &seed);
      if (n == STOP || n == back)
        err |= aubio_tempo_set_silence(o, n == STOP ? 0 : -90);
      aubio_tempo_do(o, in, out);
      /* the phase goes back over a beat */
      same += n == back && before < .5 && aubio_tempo_get_phase(o) > .5;
      before = aubio_tempo_get_phase(o);
      if (n < STOP || out->data[0] == 0)
        continue;
      FAIL_IF((double)aubio_tempo_get_last_s(o) - last <
              .45 * (double)aubio_tempo_get_period_s(o));
      last = (double)aubio_tempo_get_last_s(o);
    }
  }
  if (!err && same == 0) {
    PRINT_ERR("%s: the phase never went back over a beat\n", method);
    err = 1;
  }
  del_aubio_tempo(o);
  del_fvec(out);
  del_fvec(in);
  return err;
}

/* A beat of sound and 1.3 beats of silence in turn: by the end of the first beat of
   a silence the tracker often has another phase or tempo than before it. The hold
   begins where the beats would rest, without a hop that has no phase, and the phase
   doesn't go back to the one from before. The advance is another part of a beat when
   the tempo changes, so it is taken off here */
static int test_never_back(const char_t *method, smpl_t advance_s) {
  const smpl_t hold = 2;
  const uint_t turn = 23 * SR / 10 * 4 / 5 / HOP * HOP, sound = 4 * SR / 5;
  uint_t n, seed = 1, holds = 0, held = 0;
  double phase = 0;
  int err = 0;
  fvec_t *in = new_fvec(HOP), *out = new_fvec(1);
  aubio_tempo_t *o = new_aubio_tempo(method, WIN, HOP, SR);
  if (!in || !out || !o || aubio_tempo_set_phase_advance_s(o, advance_s))
    return 1;
  click_s = .8;
  for (n = 0; n < 60 * SR; n += HOP) {
    const uint_t silent = n >= STOP && (n - STOP) % turn >= sound;
    double now;
    make_hop(in, n, 0, &seed);
    if (silent)
      fvec_zeros(in);
    aubio_tempo_do(o, in, out);
    FAIL_IF(n >= STOP && aubio_tempo_get_phase(o) <= 0);
    now = (double)aubio_tempo_get_phase(o);
    if (now > 0)
      now -= (double)(advance_s * SR / aubio_tempo_get_period(o));
    if (aubio_tempo_is_holding(o)) {
      holds += !held;
      FAIL_IF(remainder(now - phase, 1.) < -1e-6);
    }
    held = aubio_tempo_is_holding(o);
    phase = now;
  }
  click_s = .5;
  if (!err && holds < 10) {
    PRINT_ERR("%s: only %d holds\n", method, holds);
    err = 1;
  }
  del_aubio_tempo(o);
  del_fvec(out);
  del_fvec(in);
  return err;
}

/* the sections take the beats that were heard only, also where they hear a sound
   that is silence to the tempo object */
static int test_sections_hold(void) {
  const char_t *method = "specflux";
  const smpl_t hold = 10, advance_s = 0;
  const uint_t back = STOP + 4 * SR;
  uint_t n, seed = 1, assumed = 0;
  int err = 0;
  fvec_t *in = new_fvec(HOP), *out = new_fvec(1), *unused = new_fvec(1);
  fvec_t *a = new_fvec(AUBIO_SECTIONS_NOUT), *b = new_fvec(AUBIO_SECTIONS_NOUT);
  aubio_tempo_t *o = new_aubio_tempo(method, WIN, HOP, SR);
  aubio_tempo_t *ref = new_aubio_tempo(method, WIN, HOP, SR);
  aubio_sections_t *s = new_aubio_sections(1024, HOP, SR);
  aubio_sections_t *s_ref = new_aubio_sections(1024, HOP, SR);
  if (!in || !out || !unused || !a || !b || !o || !ref || !s || !s_ref)
    return 1;
  if (aubio_tempo_set_hold_s(o, hold) || aubio_tempo_set_hold_s(ref, 0) ||
      aubio_sections_set_provisional(s, 1) ||
      aubio_sections_set_provisional(s_ref, 1))
    return 1;
  for (n = 0; n < back + 12 * SR; n += HOP) {
    /* and then the clicks come faster */
    click_s = n < STOP ? .5 : .4;
    make_hop(in, n, 0, &seed);
    if (n == STOP || n == back) {
      err |= aubio_tempo_set_silence(o, n == STOP ? 0 : -90);
      err |= aubio_tempo_set_silence(ref, n == STOP ? 0 : -90);
    }
    aubio_tempo_do(o, in, out);
    aubio_tempo_do(ref, in, unused);
    assumed += out->data[0] != 0 && unused->data[0] == 0;
    aubio_sections_do(s, in, o, a);
    aubio_sections_do(s_ref, in, ref, b);
    FAIL_IF(memcmp(a->data, b->data, AUBIO_SECTIONS_NOUT * sizeof(smpl_t)));
    FAIL_IF(aubio_sections_get_beats(s) != aubio_sections_get_beats(s_ref));
    FAIL_IF(aubio_tempo_heard_bpm(o) != aubio_tempo_get_bpm(ref));
  }
  click_s = .5;
  if (!err && assumed < 5) {
    PRINT_ERR("only %d beats were assumed\n", assumed);
    err = 1;
  }
  del_aubio_sections(s_ref);
  del_aubio_sections(s);
  del_aubio_tempo(ref);
  del_aubio_tempo(o);
  del_fvec(b);
  del_fvec(a);
  del_fvec(unused);
  del_fvec(out);
  del_fvec(in);
  return err;
}

int main(void) {
  int err = 0;
  err |= test_set_hold();
  /* the sound comes back while the beat goes on, and after it */
  err |= test_hold("default", 0, 2, STOP + 17 * SR / 10);
  err |= test_hold("default", (smpl_t).1, 2, STOP + 5 * SR);
  err |= test_hold("default", 0, 2, STOP + 8 * SR / 10);
  err |= test_hold("default", 0, 10, STOP + 3 * SR);
  err |= test_hold("default", (smpl_t).1, 10, STOP + 6 * SR);
  err |= test_hold("specflux", 0, 2, STOP + 17 * SR / 10);
  err |= test_hold("specflux", 0, 10, STOP + 3 * SR);
  err |= test_hold("complex", (smpl_t).1, 3, STOP + 5 * SR);
  err |= test_hold("beatnn", 0, 2, STOP + 17 * SR / 10);
  /* shorter than a beat: as 0 */
  err |= test_hold("default", 0, (smpl_t).1, STOP + 2 * SR);
  err |= test_meanwhile("default");
  err |= test_meanwhile("specflux");
  err |= test_begins_and_ends("default", 0);
  err |= test_begins_and_ends("specflux", 1);
  err |= test_not_twice("default");
  err |= test_not_twice("specflux");
  err |= test_never_back("default", 0);
  err |= test_never_back("default", (smpl_t).1);
  err |= test_never_back("specflux", 0);
  err |= test_never_back("complex", (smpl_t).1);
  err |= test_never_back("beatnn", 0);
  err |= test_sections_hold();
  aubio_cleanup();
  return err;
}
