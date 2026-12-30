/* Tempo after invalid input: two blocks of NaN, of infinities, of huge values
   or of random bits read as floats, 10 s into a groove. The beats must come
   back within 3 s and match those of the same groove without them. The huge
   values used to stay in the running mean of the detection function, and no
   beat came for the rest of the stream.
   Also settings that are huge or not finite: a huge threshold used to leave
   the tempo NaN, and a delay that does not fit was converted anyway. */

#include <float.h>
#include <limits.h>
#include <aubio.h>
#include "utils_tests.h"

#define SR 30000
#define HOP 500
#define SECONDS 24
#define BPM 125.
#define NHOPS (SECONDS * SR / HOP)
#define BAD_HOP (10 * SR / HOP)

enum {
  CLEAN,
  BAD_NAN,
  BAD_INF,
  BAD_MINUS_INF,
  BAD_1E30,
  BAD_3E38,
  BAD_BITS,
  N_KINDS
};
static const char_t *names[N_KINDS] = {"clean", "NaN",  "inf",        "-inf",
                                       "1e30",  "3e38", "random bits"};

/* a sample of the invalid blocks: random bits have any exponent, so most
   blocks of them also hold values that are merely large */
static smpl_t bad_sample(uint_t kind, uint_t *seed) {
  union {
    uint_t i;
    float f;
  } u;
  switch (kind) {
  case BAD_NAN:
    return (smpl_t)NAN;
  case BAD_INF:
    return (smpl_t)INFINITY;
  case BAD_MINUS_INF:
    return (smpl_t)-INFINITY;
  case BAD_1E30:
    return (smpl_t)1e30;
  case BAD_3E38:
    return (smpl_t)3e38;
  default:
    utils_lcg_noise(seed);
    u.i = *seed;
    return (smpl_t)u.f;
  }
}

/* the hops of the beats, at most n of them; returns how many */
static uint_t beats_of(const char_t *method, uint_t kind, uint_t *hops,
                       uint_t n) {
  const double two_pi = 6.283185307179586, beat = 60. / BPM;
  aubio_tempo_t *o = new_aubio_tempo(method, 4096, HOP, SR);
  fvec_t *in = new_fvec(HOP), *out = new_fvec(1);
  uint_t k, j, count = 0, seed = 1, bits = 1;
  if (!o || !in || !out)
    return 0;
  for (k = 0; k < NHOPS; k++) {
    for (j = 0; j < HOP; j++) {
      double t = (double)(k * HOP + j) / SR, tb = fmod(t, beat);
      double s = .6 * exp(-tb / .06) * sin(two_pi * 55. * tb);
      s += .003 * utils_lcg_noise(&seed);
      in->data[j] = kind != CLEAN && k >= BAD_HOP && k < BAD_HOP + 2
                        ? bad_sample(kind, &bits)
                        : (smpl_t)s;
    }
    aubio_tempo_do(o, in, out);
    if (out->data[0] != 0 && count < n)
      hops[count++] = k;
  }
  del_aubio_tempo(o);
  del_fvec(in);
  del_fvec(out);
  return count;
}

/* one hop of a click track at 120 bpm */
static void clicks(fvec_t *in, uint_t samplerate, double amplitude, uint_t *n,
                   uint_t *seed) {
  uint_t j;
  for (j = 0; j < in->length; j++, (*n)++)
    in->data[j] = *n % (samplerate / 2) < 400
                      ? (smpl_t)(amplitude * utils_lcg_noise(seed))
                      : 0;
}

static uint_t tempo_is_finite(aubio_tempo_t *o, const fvec_t *out) {
  return isfinite(out->data[0]) && isfinite(aubio_tempo_get_period(o)) &&
         isfinite(aubio_tempo_get_bpm(o)) &&
         isfinite(aubio_tempo_get_phase(o)) &&
         isfinite(aubio_tempo_get_confidence(o)) &&
         isfinite(aubio_tempo_get_bar_position(o)) &&
         isfinite(aubio_tempo_get_last_s(o));
}

/* 10 s with the threshold, then 7 s with the default again, enough for the
 * tracker's window of 6 s to fill anew. Returns the bpm before the change, or -1
 * if anything was not finite. */
static smpl_t bpm_with_threshold(const char_t *method, double amplitude,
                                 uint_t buf, uint_t hop, uint_t samplerate,
                                 smpl_t threshold, smpl_t *after) {
  aubio_tempo_t *o = new_aubio_tempo(method, buf, hop, samplerate);
  fvec_t *in = new_fvec(hop), *out = new_fvec(1);
  uint_t k, n = 0, seed = 1, bad = 0;
  const uint_t change = 10 * samplerate / hop, end = 17 * samplerate / hop;
  smpl_t bpm = 0;
  if (!o || !in || !out || aubio_tempo_set_threshold(o, threshold))
    return -1;
  for (k = 0; k < end; k++) {
    if (k == change) {
      bpm = aubio_tempo_get_bpm(o);
      aubio_tempo_set_threshold(o, (smpl_t).3);
    }
    clicks(in, samplerate, amplitude, &n, &seed);
    aubio_tempo_do(o, in, out);
    if (!tempo_is_finite(o, out))
      bad++;
  }
  *after = aubio_tempo_get_bpm(o);
  if (bad) {
    PRINT_ERR("threshold %g: %d hops not finite\n", (double)threshold, bad);
    bpm = -1;
  }
  del_aubio_tempo(o);
  del_fvec(in);
  del_fvec(out);
  return bpm;
}

static uint_t test_huge_threshold(void) {
  const smpl_t largest =
      sizeof(smpl_t) == sizeof(float) ? (smpl_t)FLT_MAX : (smpl_t)DBL_MAX;
  /* two for each configuration, as each run takes time under valgrind */
  const smpl_t thresholds[2][2] = {{(smpl_t)1e20, -largest},
                                   {(smpl_t)-1e20, largest}};
  const uint_t cfg[2][3] = {{1024, 512, 44100}, {4096, 500, 30000}};
  uint_t c, i, err = 0;
  for (c = 0; c < 2; c++) {
    smpl_t after, plain = bpm_with_threshold("default", 1, cfg[c][0], cfg[c][1],
                                             cfg[c][2], (smpl_t).3, &after);
    if (!(fabs(plain - 120) < 1)) {
      PRINT_ERR("the click track reads %f bpm\n", (double)plain);
      return 1;
    }
    for (i = 0; i < 2; i++) {
      smpl_t bpm = bpm_with_threshold("default", 1, cfg[c][0], cfg[c][1],
                                      cfg[c][2], thresholds[c][i], &after);
      PRINT_MSG("threshold %g at %d Hz: %f bpm, then %f\n",
                (double)thresholds[c][i], cfg[c][2], (double)bpm,
                (double)after);
      if (!(fabs(bpm - plain) < 1) || !(fabs(after - plain) < 1))
        err = 1;
    }
  }
  return err;
}

/* the energy of samples near 1e10, the loudest the phase vocoder takes, times
 * a huge threshold is more than a float holds: the frame then holds less of
 * the signal, so only the values are checked, not the tempo */
static uint_t test_loud_input(void) {
  smpl_t after, bpm = bpm_with_threshold("energy", 9e9, 1024, 512, 44100,
                                         (smpl_t)1e20, &after);
  PRINT_MSG("loud input, huge threshold: %f bpm, then %f\n", (double)bpm,
            (double)after);
  return !(bpm > 0);
}

static uint_t test_refused_threshold(void) {
  const smpl_t bad[] = {(smpl_t)NAN, (smpl_t)INFINITY, (smpl_t)-INFINITY};
  aubio_tempo_t *o = new_aubio_tempo("default", 1024, 512, 44100);
  uint_t i, ret = 0, err = 0;
  if (!o)
    return 1;
  for (i = 0; i < 3; i++) {
    EXPECT_LOGGED(ret = aubio_tempo_set_threshold(o, bad[i]));
    if (ret == 0 || aubio_tempo_get_threshold(o) != (smpl_t).3) {
      PRINT_ERR("threshold %g was taken\n", (double)bad[i]);
      err = 1;
    }
  }
  del_aubio_tempo(o);
  return err;
}

static uint_t test_delay_limits(void) {
  /* a power of two, so that 65536 s are exactly 2^31 samples */
  const uint_t samplerate = 32768, hop = 512;
  const smpl_t bad[] = {(smpl_t)NAN,  (smpl_t)INFINITY, (smpl_t)-INFINITY,
                        (smpl_t)1e30, (smpl_t)65536.,   (smpl_t)-65536.01};
  const sint_t delays[] = {INT_MIN, INT_MAX};
  aubio_tempo_t *o = new_aubio_tempo("default", 1024, hop, samplerate);
  fvec_t *in = new_fvec(hop), *out = new_fvec(1);
  uint_t i, k, n = 0, seed = 1, ret = 0, last, err = 0;
  if (!o || !in || !out)
    return 1;
  if (aubio_tempo_set_delay_s(o, (smpl_t)-65536.) ||
      aubio_tempo_get_delay(o) != INT_MIN)
    err = 1;
  if (aubio_tempo_set_delay_ms(o, (smpl_t)-65536000.) ||
      aubio_tempo_get_delay(o) != INT_MIN)
    err = 1;
  /* the largest float below 65536 */
  if (aubio_tempo_set_delay_s(o, (smpl_t)65535.99609375) ||
      aubio_tempo_get_delay(o) != INT_MAX - 127)
    err = 1;
  for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
    EXPECT_LOGGED(ret = aubio_tempo_set_delay_s(o, bad[i]));
    if (ret == 0)
      err = 1;
    EXPECT_LOGGED(ret = aubio_tempo_set_delay_ms(o, bad[i] * 1000));
    if (ret == 0)
      err = 1;
    if (aubio_tempo_get_delay(o) != INT_MAX - 127)
      err = 1;
  }
  if (err)
    PRINT_ERR("delay in seconds or milliseconds\n");

  /* the last beat: none yet, then one, with the delays at both ends */
  for (k = 0; k < 2; k++) {
    aubio_tempo_set_delay(o, 0);
    last = aubio_tempo_get_last(o);
    if ((k == 0) != (last == 0))
      err = 1;
    for (i = 0; i < 2; i++) {
      double at = (double)last + (double)delays[i];
      /* 0 where the time is before the start */
      uint_t want = at < 0 ? 0 : (uint_t)at;
      aubio_tempo_set_delay(o, delays[i]);
      if (aubio_tempo_get_last(o) != want ||
          aubio_tempo_get_last_s(o) != (smpl_t)((double)want / samplerate) ||
          aubio_tempo_get_last_ms(o) != aubio_tempo_get_last_s(o) * 1000) {
        PRINT_ERR("delay %d after beat at %u: last %u, %f s\n", delays[i], last,
                  aubio_tempo_get_last(o), (double)aubio_tempo_get_last_s(o));
        err = 1;
      }
    }
    aubio_tempo_set_delay(o, 0);
    for (i = 0; k == 0 && i < 10 * samplerate / hop; i++) {
      clicks(in, samplerate, 1, &n, &seed);
      aubio_tempo_do(o, in, out);
    }
  }
  del_aubio_tempo(o);
  del_fvec(in);
  del_fvec(out);
  return err;
}

/* clicks at 120 bpm for 10 s, then 4 s of digital silence: whether the two
   objects, given the same input, differ */
static uint_t differ(aubio_tempo_t *a, aubio_tempo_t *b) {
  fvec_t *in = new_fvec(HOP), *oa = new_fvec(1), *ob = new_fvec(1);
  uint_t k, n = 0, seed = 1, beats = 0, err = 0;
  if (!in || !oa || !ob)
    return 1;
  for (k = 0; k < 14 * SR / HOP && !err; k++) {
    clicks(in, SR, k < 10 * SR / HOP ? .5 : 0, &n, &seed);
    aubio_tempo_do(a, in, oa);
    aubio_tempo_do(b, in, ob);
    beats += oa->data[0] != 0;
    if (oa->data[0] != ob->data[0] ||
        aubio_tempo_was_tatum(a) != aubio_tempo_was_tatum(b) ||
        aubio_tempo_get_last_tatum(a) != aubio_tempo_get_last_tatum(b) ||
        aubio_tempo_get_last(a) != aubio_tempo_get_last(b) ||
        aubio_tempo_get_bpm(a) != aubio_tempo_get_bpm(b))
      err = 1;
  }
  if (beats < 10)
    err = 1;
  del_fvec(in);
  del_fvec(oa);
  del_fvec(ob);
  return err;
}

static uint_t test_refused_silence(void) {
  const smpl_t bad[] = {(smpl_t)NAN, (smpl_t)INFINITY, (smpl_t)-INFINITY};
  uint_t i, ret = 0, err = 0;
  for (i = 0; i < 3; i++) {
    aubio_tempo_t *a = new_aubio_tempo("default", 4096, HOP, SR),
                  *b = new_aubio_tempo("default", 4096, HOP, SR);
    if (!a || !b)
      return 1;
    EXPECT_LOGGED(ret = aubio_tempo_set_silence(b, bad[i]));
    if (ret == 0 || aubio_tempo_get_silence(b) != (smpl_t)-90.) {
      PRINT_ERR("silence %g was taken\n", (double)bad[i]);
      err = 1;
    }
    if (differ(a, b)) {
      PRINT_ERR("refused silence %g changed the output\n", (double)bad[i]);
      err = 1;
    }
    del_aubio_tempo(a);
    del_aubio_tempo(b);
  }
  return err;
}

/* a refused tatum signature, prior or late fast_response changes nothing */
static uint_t test_refused_settings(void) {
  const smpl_t priors[][2] = {{(smpl_t)NAN, 1}, {90, (smpl_t)NAN},
                              {0, 1},           {90, 0},
                              {20, 1},          {(smpl_t)INFINITY, 1}};
  const uint_t signatures[] = {0, 65};
  aubio_tempo_t *a = new_aubio_tempo("default", 4096, HOP, SR),
                *b = new_aubio_tempo("default", 4096, HOP, SR);
  fvec_t *in = new_fvec(HOP), *out = new_fvec(1);
  uint_t i, ret = 0, err = 0;
  if (!a || !b || !in || !out)
    return 1;
  /* an infinite width is a flat prior */
  if (aubio_tempo_set_prior(a, 100, (smpl_t)INFINITY) ||
      aubio_tempo_set_prior(b, 100, (smpl_t)INFINITY) ||
      aubio_tempo_set_tatum_signature(a, 8) ||
      aubio_tempo_set_tatum_signature(b, 8))
    err = 1;
  fvec_zeros(in);
  aubio_tempo_do(a, in, out);
  aubio_tempo_do(b, in, out);
  for (i = 0; i < 2; i++) {
    EXPECT_LOGGED(ret = aubio_tempo_set_tatum_signature(b, signatures[i]));
    if (ret == 0)
      err = 1;
  }
  for (i = 0; i < sizeof(priors) / sizeof(priors[0]); i++) {
    EXPECT_LOGGED(ret = aubio_tempo_set_prior(b, priors[i][0], priors[i][1]));
    if (ret == 0 || aubio_tempo_get_prior(b) != 100 ||
        aubio_tempo_get_prior_width(b) != (smpl_t)INFINITY)
      err = 1;
  }
  EXPECT_LOGGED(ret = aubio_tempo_set_fast_response(b, 0));
  if (ret == 0 || aubio_tempo_get_fast_response(b) != 1)
    err = 1;
  if (differ(a, b))
    err = 1;
  if (err)
    PRINT_ERR("refused tatum signature, prior or fast_response\n");
  del_aubio_tempo(a);
  del_aubio_tempo(b);
  del_fvec(in);
  del_fvec(out);
  return err;
}

/* with a hop of half a second, 120 bpm is out of the range of the prior, which
   the new tracker of aubio_tempo_set_fast_response takes over from the old */
static uint_t test_fast_response_long_hop(void) {
  aubio_tempo_t *o = new_aubio_tempo("default", 8192, 4096, 8000);
  uint_t ret, logged, err = 0;
  if (!o)
    return 1;
  logged = aubio_tests_logged;
  aubio_tests_capture_log();
  ret = aubio_tempo_set_fast_response(o, 0);
  aubio_log_reset();
  if (ret != 0 || aubio_tempo_get_fast_response(o) != 0 ||
      aubio_tests_logged != logged || aubio_tempo_get_prior(o) != 120) {
    PRINT_ERR("fast_response with a hop of 4096 at 8000 Hz\n");
    err = 1;
  }
  del_aubio_tempo(o);
  return err;
}

/* a prior at the edge of the range, which the window without fast_response,
   some hops shorter here, does not hold: the change is refused, not the prior
   lost */
static uint_t test_fast_response_keeps_prior(void) {
  const smpl_t prior = (smpl_t)40.75;
  aubio_tempo_t *o = new_aubio_tempo("default", 1024, 160, 8000);
  uint_t ret = 0, err = 0;
  if (!o)
    return 1;
  if (aubio_tempo_set_prior(o, prior, 1))
    err = 1;
  EXPECT_LOGGED(ret = aubio_tempo_set_fast_response(o, 0));
  if (ret == 0 || aubio_tempo_get_prior(o) != prior ||
      aubio_tempo_get_fast_response(o) != 1)
    err = 1;
  /* with a prior that fits both, it is taken */
  if (aubio_tempo_set_prior(o, 90, 1) || aubio_tempo_set_fast_response(o, 0) ||
      aubio_tempo_get_prior(o) != 90)
    err = 1;
  if (err)
    PRINT_ERR("fast_response with a prior of %f bpm\n", (double)prior);
  del_aubio_tempo(o);
  return err;
}

/* what was logged, in order */
typedef struct {
  uint_t count;
  char text[4][256];
} messages_t;

static void keep_message(sint_t level, const char_t *message, void *data) {
  messages_t *m = (messages_t *)data;
  (void)level;
  if (m->count < 4)
    snprintf(m->text[m->count], sizeof(m->text[0]), "%s", message);
  m->count++;
}

/* what can't be made says why, and nothing after that */
static uint_t test_reason_of_a_refusal(void) {
  const struct {
    const char_t *method;
    uint_t samplerate;
    const char *reason;
  } refused[] = {
      /* from the descriptor, and from the filterbank of the network */
      {"abcd", 44100, "specdesc: unknown spectral descriptor type 'abcd'"},
      {"beatnn", 1, "filterbank: "}};
  uint_t i, err = 0;
  for (i = 0; i < sizeof(refused) / sizeof(refused[0]); i++) {
    messages_t m = {0, {""}};
    aubio_tempo_t *o;
    aubio_log_set_level_function(AUBIO_LOG_ERR, keep_message, &m);
    aubio_log_set_level_function(AUBIO_LOG_WRN, keep_message, &m);
    o = new_aubio_tempo(refused[i].method, 1024, 512, refused[i].samplerate);
    aubio_log_reset();
    if (o || m.count != 1 || !strstr(m.text[0], refused[i].reason)) {
      PRINT_ERR("%s at %d Hz: %d messages, %s%s", refused[i].method,
                refused[i].samplerate, m.count, m.text[0], m.text[1]);
      del_aubio_tempo(o);
      err = 1;
    }
  }
  return err;
}

static void keep_error(sint_t level, const char_t *message, void *data) {
  (void)level;
  snprintf((char *)data, 256, "%s", message);
}

/* the error names the time as the caller gave it, with its unit */
static uint_t test_refused_time_messages(void) {
  const struct {
    uint_t (*set)(aubio_tempo_t *o, smpl_t time);
    smpl_t time;
    const char *message;
  } refused[] = {
      {aubio_tempo_set_delay_s, (smpl_t)1e30,
       "delay should be finite and fit in 32 bits as samples, got 1e+30 s"},
      {aubio_tempo_set_delay_ms, (smpl_t)1e30,
       "delay should be finite and fit in 32 bits as samples, got 1e+30 ms"},
      {aubio_tempo_set_phase_advance_s, -1.,
       "phase advance -1 s is not between 0 and 0.2 s"},
      {aubio_tempo_set_phase_advance_ms, -1.,
       "phase advance -1 ms is not between 0 and 200 ms"}};
  aubio_tempo_t *o = new_aubio_tempo("default", 1024, HOP, SR);
  uint_t i, ret, err = 0;
  if (!o)
    return 1;
  for (i = 0; i < sizeof(refused) / sizeof(refused[0]); i++) {
    char message[256] = "", expected[256];
    snprintf(expected, sizeof(expected), "AUBIO ERROR: tempo: %s\n",
             refused[i].message);
    aubio_log_set_level_function(AUBIO_LOG_ERR, keep_error, message);
    ret = refused[i].set(o, refused[i].time);
    aubio_log_reset();
    if (ret == 0 || strcmp(message, expected) != 0) {
      PRINT_ERR("expected %s, got %s", expected, message);
      err = 1;
    }
  }
  del_aubio_tempo(o);
  return err;
}

int main(void) {
  static const char_t *methods[2] = {"default", "beatnn"};
  static uint_t clean[NHOPS], got[NHOPS];
  uint_t m, kind, i, j, err = 0;
  for (m = 0; m < 2; m++) {
    uint_t n_clean = beats_of(methods[m], CLEAN, clean, NHOPS), late = 0;
    for (i = 0; i < n_clean; i++)
      if (clean[i] >= BAD_HOP + 3 * SR / HOP)
        late++;
    if (late < 20) {
      PRINT_ERR("%s: %d beats without invalid input\n", methods[m], late);
      err = 1;
    }
    for (kind = 1; kind < N_KINDS; kind++) {
      uint_t n = beats_of(methods[m], kind, got, NHOPS), found = 0;
      for (i = 0; i < n_clean; i++) {
        if (clean[i] < BAD_HOP + 3 * SR / HOP)
          continue;
        for (j = 0; j < n; j++)
          if (got[j] + 2 >= clean[i] && got[j] <= clean[i] + 2)
            break;
        if (j < n)
          found++;
      }
      PRINT_MSG("%s after %s: %d of %d beats\n", methods[m], names[kind], found,
                late);
      if (found != late)
        err = 1;
    }
  }
  err |= test_huge_threshold();
  err |= test_loud_input();
  err |= test_refused_threshold();
  err |= test_refused_silence();
  err |= test_refused_settings();
  err |= test_fast_response_long_hop();
  err |= test_fast_response_keeps_prior();
  err |= test_delay_limits();
  err |= test_refused_time_messages();
  err |= test_reason_of_a_refusal();
  aubio_cleanup();
  return err;
}
