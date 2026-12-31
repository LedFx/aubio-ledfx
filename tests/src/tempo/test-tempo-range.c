/* Tempos at the ends of what a tracker reports, on steady kicks: around the
   limit of 206 bpm above which a period is doubled, or of 212 bpm with
   "default", above 300 bpm, and below 30 bpm. Such a tempo is not lost: it is
   read at a fraction or a multiple of itself, which this test writes down. */

#include <aubio.h>
#include "utils_tests.h"

/* bpm is read from the period in whole and part hops; 2 % is well above
 * what that rounds off, and well below the step to another fraction */
#define TOLERANCE .02
/* the usual window for a beat counted as on the hit */
#define BEAT_WINDOW .07
/* by then the tracker's window of 6 s is full of kicks, and the first
 * guesses, made on less, have been replaced */
#define WARMUP 10.
/* seconds of kicks; slow tempos get longer, to judge a few kicks */
#define SECONDS 16.
#define SECONDS_SLOW 20.

typedef struct {
  uint_t samplerate, hop_size, win_size;
} setting_t;

/* what LedFx uses, and the setting the limit was first counted in */
static const setting_t ledfx = {30000, 500, 4096};
static const setting_t cd = {44100, 512, 1024};

/* "default" has a tracker of its own, all other methods share one */
static const char_t *method;

/* A kick on every beat from 0: a sine falling from 120 to 50 Hz, decaying at
 * 18/s with a 2 ms fade-in, and a short noise click, over a faint noise. */
static fvec_t *kicks(double bpm, double seconds, uint_t samplerate) {
  uint_t n = (uint_t)(seconds * samplerate), len = (uint_t)(.15 * samplerate);
  uint_t i, k, click = 5, floor_noise = 11;
  double period = 60. / bpm, ph = 0.;
  fvec_t *x = new_fvec(n), *kick = new_fvec(len);
  if (!x || !kick)
    return NULL;
  for (i = 0; i < len; i++) {
    double t = (double)i / samplerate;
    ph += 2. * M_PI * (50. + 70. * exp(-t * 30.)) / samplerate;
    kick->data[i] =
        (smpl_t)(.6 * sin(ph) * exp(-t * 18.) * (t < .002 ? t / .002 : 1.) +
                 .15 * utils_lcg_noise(&click) * exp(-t * 300.));
  }
  for (k = 0; k * period < seconds; k++) {
    uint_t at = (uint_t)floor(k * period * samplerate + .5);
    for (i = 0; i < len && at + i < n; i++)
      x->data[at + i] += kick->data[i];
  }
  for (i = 0; i < n; i++)
    x->data[i] += (smpl_t)(1e-3 * utils_lcg_noise(&floor_noise));
  del_fvec(kick);
  return x;
}

/* Track kicks at bpm, with the prior centered on prior bpm, or the default
 * one if 0. After WARMUP, the tempo read at every hop has to be bpm times
 * one of the ratios (a 0 ends the list). With on_kicks, every kick also has
 * to have a reported beat near it. */
static int check(setting_t s, double bpm, double prior, uint_t fast,
                 const double *ratios, int on_kicks) {
  double seconds = on_kicks ? SECONDS_SLOW : SECONDS;
  fvec_t *x = kicks(bpm, seconds, s.samplerate), *out = new_fvec(1), in;
  aubio_tempo_t *t =
      new_aubio_tempo(method, s.win_size, s.hop_size, s.samplerate);
  double period = 60. / bpm, lo = 1e9, hi = 0.;
  uint_t i, k, first, last, wrong = 0, hops = 0;
  /* whether kick k has a beat near it, for the few kicks of a slow tempo */
  char hit[16] = {0};
  int err = 0;
  if (!x || !out || !t)
    return 1;
  if (aubio_tempo_set_fast_response(t, fast))
    return 1;
  if (prior > 0 && aubio_tempo_set_prior(t, (smpl_t)prior, (smpl_t).5))
    return 1;
  in.length = s.hop_size;
  for (i = 0; (i + 1) * s.hop_size <= x->length; i++) {
    double found, at;
    in.data = x->data + i * s.hop_size;
    aubio_tempo_do(t, &in, out);
    found = aubio_tempo_get_bpm(t);
    /* at every hop, the first ones too */
    if (!isfinite(found) || found < 0)
      err = 1;
    if (on_kicks && out->data[0] != 0) {
      at = aubio_tempo_get_last_s(t);
      k = (uint_t)floor(at / period + .5);
      if (k < sizeof(hit) && fabs(at - k * period) < BEAT_WINDOW)
        hit[k] = 1;
    }
    if ((i + 1.) * s.hop_size / s.samplerate < WARMUP)
      continue;
    hops++;
    if (found < lo)
      lo = found;
    if (found > hi)
      hi = found;
    for (k = 0; ratios[k] != 0; k++)
      if (fabs(found / (bpm * ratios[k]) - 1.) <= TOLERANCE)
        break;
    if (ratios[k] == 0)
      wrong++;
  }
  PRINT_MSG("%s, %.0f bpm at %d/%d, prior %.0f, fast %d: read %.2f to %.2f bpm",
            method, bpm, s.samplerate, s.hop_size, prior, fast, lo, hi);
  if (hops == 0 || wrong)
    err = 1;
  if (on_kicks) {
    /* the last kick may be too close to the end to be reported */
    first = (uint_t)ceil(WARMUP / period);
    last = (uint_t)floor((seconds - .5) / period);
    for (k = first, i = 0; k <= last; k++)
      i += hit[k];
    PRINT_MSG(", a beat on %d of %d kicks", i, last - first + 1);
    if (last < first || i != last - first + 1)
      err = 1;
  }
  PRINT_MSG("%s\n", err ? ": FAILED" : "");
  del_aubio_tempo(t);
  del_fvec(out);
  del_fvec(x);
  return err;
}

/* A period shorter than 25 frames of 512 samples at 44100Hz, 0.29 s, that
 * is a tempo above 206.7 bpm, is doubled until it is not. The default prior,
 * centered on 120 bpm, already reads 200 bpm at half, so the prior is moved
 * onto the tempo to reach the limit. */
static int test_limit(void) {
  const double same[] = {1., 0}, half[] = {.5, 0}, quarter[] = {.25, 0};
  int err = 0;
  err |= check(ledfx, 200., 200., 1, same, 0);
  err |= check(ledfx, 204., 200., 1, same, 0);
  err |= check(ledfx, 210., 200., 1, half, 0);
  err |= check(ledfx, 212., 200., 1, half, 0);
  /* halved once, 210 bpm is still above the limit */
  err |= check(ledfx, 420., 400., 1, quarter, 0);
  /* the limit is a time, not a number of frames (aubio#284) */
  err |= check(cd, 200., 200., 1, same, 0);
  err |= check(cd, 212., 200., 1, half, 0);
  return err;
}

/* "default" looks for tempos of up to 212 bpm, and reads them as they are */
static int test_limit_default(void) {
  const double same[] = {1., 0}, half[] = {.5, 0};
  int err = 0;
  err |= check(ledfx, 200., 200., 1, same, 0);
  err |= check(ledfx, 210., 200., 1, same, 0);
  err |= check(ledfx, 420., 400., 1, half, 0);
  err |= check(cd, 200., 200., 1, same, 0);
  err |= check(cd, 210., 200., 1, same, 0);
  return err;
}

/* With the default prior, a tempo of 300 to 450 bpm is read at half or a third.
 * "default" may take a quarter as well. Which it is changes with small steps in
 * tempo, so each is taken: all are below the limit. */
static int test_fast_tempos(void) {
  const double fraction[] = {1. / 2, 1. / 3, 1. / 4, 0};
  const double bpms[] = {305., 320., 350., 400.};
  uint_t i;
  int err = 0;
  for (i = 0; i < sizeof(bpms) / sizeof(bpms[0]); i++)
    err |= check(ledfx, bpms[i], 0, 1, fraction, 0);
  return err;
}

/* The longest period the tracker looks for is a quarter of its window of
 * about 6 s: 1.45 s here, 41 bpm. A slower tempo is read at a multiple,
 * with the beats still on the kicks: one, two or three more between them. */
static int test_slow_tempos(void) {
  const double multiple[] = {2., 3., 4., 0};
  const double bpms[] = {25., 29.};
  uint_t i, fast;
  int err = 0;
  for (i = 0; i < sizeof(bpms) / sizeof(bpms[0]); i++)
    for (fast = 0; fast < 2; fast++)
      err |= check(ledfx, bpms[i], 0, fast, multiple, 1);
  return err;
}

/* A caller cannot ask for these tempos either: the prior has to peak at a
 * period the tracker looks for, so 30 bpm is refused and the default stays */
static int test_slow_prior(void) {
  aubio_tempo_t *t =
      new_aubio_tempo(method, ledfx.win_size, ledfx.hop_size, ledfx.samplerate);
  int err = 0;
  if (!t)
    return 1;
  if (!aubio_tempo_set_prior(t, 30., 1.))
    err = 1;
  if (aubio_tempo_get_prior(t) != 120.)
    err = 1;
  if (aubio_tempo_set_prior(t, 45., 1.))
    err = 1;
  if (err)
    PRINT_ERR("a prior of 30 bpm has to be refused, 45 taken\n");
  del_aubio_tempo(t);
  return err;
}

int main(void) {
  static const char_t *methods[] = {"default", "specflux"};
  uint_t i;
  int err = 0;
  for (i = 0; i < 2; i++) {
    method = methods[i];
    err |= i == 0 ? test_limit_default() : test_limit();
    err |= test_fast_tempos();
    err |= test_slow_tempos();
    err |= test_slow_prior();
  }
  return err;
}
