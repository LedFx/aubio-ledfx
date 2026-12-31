/* In silence the phase, the pulse and the bar position stop with the beats, the
   tempo stays, and all come back with the sound. For how the beat goes on before
   that, see test-tempo-hold.c */
#include <aubio.h>
#include "utils_tests.h"

#define SR 30000
#define HOP 500
#define WIN 4096

/* silence, 8 s of clicks at 120 bpm, 3.2 s of silence, and clicks at 140 bpm,
   which start somewhere else in a beat */
#define START (3 * SR)
#define STOP (11 * SR)
#define BACK (14 * SR + 6000)
#define END (18 * SR)

static void make_hop(fvec_t *in, uint_t n, uint_t noise, uint_t *seed) {
  uint_t i;
  for (i = 0; i < HOP; i++) {
    double t, x = noise ? 1e-4 * utils_lcg_noise(seed) : 0;
    if ((n >= START && n < STOP) || n >= BACK) {
      t = n < STOP ? fmod((double)(n + i) / SR, .5)
                   : fmod((double)(n + i - BACK) / SR, 60. / 140.);
      x += .6 * exp(-t / .004) * sin(6.283185307179586 * 1500. * t);
    }
    in->data[i] = (smpl_t)x;
  }
}

/* awake is the same object, but noise is no silence to it, which is above its
   threshold. It shows what goes on inside, and that silence doesn't change it */
static int test_silence(const char_t *method, uint_t fast, smpl_t advance_s,
                        uint_t noise) {
  uint_t n, seed = 1, beats = 0, runs_on = 0, bar_beat = 0;
  smpl_t bpm = 0, period = 0, tatum = 0, kept = 0;
  int err = 0;
  fvec_t *in = new_fvec(HOP), *out = new_fvec(1), *unused = new_fvec(1);
  aubio_tempo_t *o = new_aubio_tempo(method, WIN, HOP, SR);
  aubio_tempo_t *awake = new_aubio_tempo(method, WIN, HOP, SR);
  if (!in || !out || !unused || !o || !awake)
    return 1;
  if (aubio_tempo_set_fast_response(o, fast) ||
      aubio_tempo_set_fast_response(awake, fast) ||
      aubio_tempo_set_phase_advance_s(o, advance_s) ||
      aubio_tempo_set_phase_advance_s(awake, advance_s) ||
      aubio_tempo_set_hold_s(o, 0) || aubio_tempo_set_hold_s(awake, 0) ||
      aubio_tempo_set_silence(o, -60) || aubio_tempo_set_silence(awake, -1000))
    return 1;
  tatum = aubio_tempo_get_last_tatum(o);
  for (n = 0; n < END; n += HOP) {
    /* the last click before STOP is over in 2 hops, and it was half a second
       before: a beat period after its end nothing goes on */
    const uint_t silent = n < START || (n >= STOP + 3 * HOP && n < BACK);
    const smpl_t phase = aubio_tempo_get_phase(o);
    uint_t bad;
    make_hop(in, n, noise, &seed);
    aubio_tempo_do(o, in, out);
    aubio_tempo_do(awake, in, unused);
    if (silent) {
      bad = out->data[0] != 0 || aubio_tempo_was_tatum(o) != 0 ||
            aubio_tempo_get_phase(o) != 0 || aubio_tempo_get_pulse(o) != 0 ||
            aubio_tempo_get_confidence(o) != 0 ||
            aubio_tempo_get_bpm(o) != bpm ||
            aubio_tempo_get_period(o) != period ||
            aubio_tempo_get_period_s(o) != period / SR ||
            aubio_tempo_get_bar_beat(o) != bar_beat ||
            aubio_tempo_get_bar_position(o) != (smpl_t)bar_beat ||
            aubio_tempo_get_last_tatum(o) != tatum;
      runs_on += n >= STOP && aubio_tempo_get_phase(awake) != 0;
      kept = aubio_tempo_get_bpm(o);
    } else {
      /* bit for bit what goes on inside, or stopped: just after STOP, and between
         the first clicks, when the first tempo found is still too fast */
      const uint_t resting =
          (n < START + 5 * SR || (n >= STOP - 2 * HOP && n < BACK)) &&
          aubio_tempo_get_phase(o) == 0 && aubio_tempo_get_confidence(o) == 0;
      bad =
          !resting &&
          (aubio_tempo_get_phase(o) != aubio_tempo_get_phase(awake) ||
           aubio_tempo_get_pulse(o) != aubio_tempo_get_pulse(awake) ||
           aubio_tempo_get_bpm(o) != aubio_tempo_get_bpm(awake) ||
           aubio_tempo_get_period_s(o) != aubio_tempo_get_period_s(awake) ||
           aubio_tempo_get_confidence(o) != aubio_tempo_get_confidence(awake));
      /* the phase went through 0 without a beat */
      bad |= phase > .9 && aubio_tempo_get_phase(o) > 0 &&
             aubio_tempo_get_phase(o) < .1 && out->data[0] == 0;
      beats += n >= BACK && out->data[0] != 0;
      /* the last there was before it stopped */
      if (!resting) {
        bpm = aubio_tempo_get_bpm(o);
        period = aubio_tempo_get_period(o);
        bar_beat = aubio_tempo_get_bar_beat(o);
      }
      aubio_tempo_was_tatum(o);
      tatum = aubio_tempo_get_last_tatum(o);
    }
    if (bad) {
      PRINT_ERR(
          "%s, advance %.1f s, noise %d, %.2f s: beat %f, phase %f, pulse "
          "%f, bpm %f (%f), confidence %f, bar beat %d (%d), position "
          "%f\n",
          method, (double)advance_s, noise, (double)n / SR,
          (double)out->data[0], (double)aubio_tempo_get_phase(o),
          (double)aubio_tempo_get_pulse(o), (double)aubio_tempo_get_bpm(o),
          (double)bpm, (double)aubio_tempo_get_confidence(o),
          aubio_tempo_get_bar_beat(o), bar_beat,
          (double)aubio_tempo_get_bar_position(o));
      err = 1;
      break;
    }
  }
  /* there was a tempo to keep, something to stop, and the beats came back */
  if (!err && (!(fabs(kept - 120.) < 3) || (noise && !runs_on) || beats < 5)) {
    PRINT_ERR("%s: %f bpm in silence, the phase went on inside for %d hops, %d "
              "beats after it\n",
              method, (double)kept, runs_on, beats);
    err = 1;
  }
  del_aubio_tempo(awake);
  del_aubio_tempo(o);
  del_fvec(unused);
  del_fvec(out);
  del_fvec(in);
  return err;
}

/* one short sound at the start, and faint noise: the tempo is found in the noise,
   and a beat of it is longer than the silence so far. It isn't reported, unless
   a beat is */
static int test_short_sound(const char_t *method) {
  const uint_t sound = 3 * SR / 5;
  uint_t n, i, seed = 1, slow = 0;
  int err = 0;
  fvec_t *in = new_fvec(HOP), *out = new_fvec(1);
  aubio_tempo_t *o = new_aubio_tempo(method, WIN, HOP, SR);
  aubio_tempo_t *awake = new_aubio_tempo(method, WIN, HOP, SR);
  if (!in || !out || !o || !awake)
    return 1;
  if (aubio_tempo_set_silence(o, -60) || aubio_tempo_set_silence(awake, -1000))
    return 1;
  for (n = 0; n < START; n += HOP) {
    make_hop(in, n, 1, &seed);
    if (n < sound) {
      for (i = 0; i < HOP; i++)
        in->data[i] =
            (smpl_t)(.1 * sin(6.283185307179586 * 300. * (n + i) / SR));
    }
    aubio_tempo_do(awake, in, out);
    aubio_tempo_do(o, in, out);
    if (n < sound)
      continue;
    slow |= aubio_tempo_get_period(awake) > (smpl_t)(n + HOP - sound);
    if (out->data[0] != 0)
      break;
    if (aubio_tempo_get_phase(o) != 0 || aubio_tempo_get_bpm(o) != 0 ||
        aubio_tempo_get_confidence(o) != 0) {
      PRINT_ERR("%s, %.2f s after a short sound: phase %f, bpm %f\n", method,
                (double)(n - sound) / SR, (double)aubio_tempo_get_phase(o),
                (double)aubio_tempo_get_bpm(o));
      err = 1;
      break;
    }
  }
  if (!slow) {
    PRINT_ERR("%s: no tempo was slower than the silence\n", method);
    err = 1;
  }
  del_aubio_tempo(awake);
  del_aubio_tempo(o);
  del_fvec(out);
  del_fvec(in);
  return err;
}

/* a block with a value that no sound has is silence as well: it gives what one of
   zeros gives, then and later, and in silence it wakes nothing. Also when it is
   longer than the hop and only its end is broken */
static int test_broken_block(const char_t *method, uint_t hops) {
  const smpl_t bad[] = {(smpl_t)NAN, (smpl_t)INFINITY, -(smpl_t)INFINITY,
                        (smpl_t)1e30};
  uint_t n, i, seed = 1;
  int err = 0;
  fvec_t *in = new_fvec(hops * HOP), *hop = new_fvec(HOP);
  fvec_t *out = new_fvec(1), *expected = new_fvec(1);
  aubio_tempo_t *o = new_aubio_tempo(method, WIN, HOP, SR);
  aubio_tempo_t *ref = new_aubio_tempo(method, WIN, HOP, SR);
  if (!in || !hop || !out || !expected || !o || !ref)
    return 1;
  for (n = START; n < BACK && !err; n += HOP) {
    /* every 0.75 s, in the clicks and in the silence after them */
    const uint_t k = (n - START) / HOP;
    make_hop(hop, n, 0, &seed);
    for (i = 0; i < in->length; i++)
      in->data[i] = hop->data[i % HOP];
    if (k % 45 == 0)
      in->data[(hops - 1) * HOP + 7] = bad[k / 45 % 4];
    aubio_tempo_do(o, in, out);
    if (k % 45 == 0)
      fvec_zeros(in);
    aubio_tempo_do(ref, in, expected);
    if (out->data[0] != expected->data[0] ||
        aubio_tempo_get_phase(o) != aubio_tempo_get_phase(ref) ||
        aubio_tempo_get_pulse(o) != aubio_tempo_get_pulse(ref) ||
        aubio_tempo_get_bpm(o) != aubio_tempo_get_bpm(ref) ||
        aubio_tempo_get_confidence(o) != aubio_tempo_get_confidence(ref) ||
        aubio_tempo_get_activation(o) != aubio_tempo_get_activation(ref)) {
      PRINT_ERR("%s, broken in hop %u of a block, %.2f s: beat %f, phase %f, "
                "activation %f, with zeros %f, %f, %f\n",
                method, hops, (double)n / SR, (double)out->data[0],
                (double)aubio_tempo_get_phase(o),
                (double)aubio_tempo_get_activation(o),
                (double)expected->data[0], (double)aubio_tempo_get_phase(ref),
                (double)aubio_tempo_get_activation(ref));
      err = 1;
    }
  }
  del_aubio_tempo(ref);
  del_aubio_tempo(o);
  del_fvec(expected);
  del_fvec(out);
  del_fvec(hop);
  del_fvec(in);
  return err;
}

int main(void) {
  int err = 0;
  err |= test_broken_block("default", 1);
  err |= test_broken_block("default", 2);
  err |= test_broken_block("beatnn", 2);
  err |= test_short_sound("default");
  err |= test_short_sound("beatnn");
  err |= test_silence("default", 1, 0, 1);
  err |= test_silence("default", 0, (smpl_t).1, 0);
  err |= test_silence("beatnn", 1, 0, 0);
  err |= test_silence("beatnn", 1, (smpl_t).1, 1);
  aubio_cleanup();
  return err;
}
