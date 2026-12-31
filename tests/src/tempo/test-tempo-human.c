/* The tempo and the beats of a groove that is not quite regular: beats moved
   off the grid as a drummer moves them, and a tempo that changes gradually.
   The groove is a kick on every beat and a quieter hi-hat halfway between
   two beats, over a faint noise. */

#include <aubio.h>
#include "utils_tests.h"

#define SAMPLERATE 30000
#define HOP_SIZE 500
#define WIN_SIZE 4096
/* by then the tracker's window of 6 s is full of the groove, and the first
 * guesses, made on less, have been replaced */
#define WARMUP 8.
/* the usual window for a beat counted as on the hit */
#define BEAT_WINDOW .07
#define MAX_BEATS 100

/* Add len samples of hit to x, starting at seconds, if they fit */
static void add_hit(fvec_t *x, const fvec_t *hit, double seconds) {
  uint_t at = (uint_t)floor(seconds * SAMPLERATE + .5), i;
  for (i = 0; i < hit->length && at + i < x->length; i++)
    x->data[at + i] += hit->data[i];
}

/* A kick at each of the n times of beats, a sine falling from 120 to 50 Hz,
 * decaying at 18/s with a 2 ms fade-in, and a short noise click; a noise
 * hi-hat, decaying at 60/s, halfway to the next. */
static fvec_t *groove(const double *beats, uint_t n, double seconds) {
  uint_t len = (uint_t)(.15 * SAMPLERATE), i;
  uint_t click = 5, hiss = 7, floor_noise = 11;
  double ph = 0.;
  fvec_t *x = new_fvec((uint_t)(seconds * SAMPLERATE));
  fvec_t *kick = new_fvec(len), *hat = new_fvec(len);
  if (!x || !kick || !hat)
    return NULL;
  for (i = 0; i < len; i++) {
    double t = (double)i / SAMPLERATE;
    ph += 2. * M_PI * (50. + 70. * exp(-t * 30.)) / SAMPLERATE;
    kick->data[i] =
        (smpl_t)(.6 * sin(ph) * exp(-t * 18.) * (t < .002 ? t / .002 : 1.) +
                 .15 * utils_lcg_noise(&click) * exp(-t * 300.));
    hat->data[i] = (smpl_t)(.12 * utils_lcg_noise(&hiss) * exp(-t * 60.));
  }
  for (i = 0; i < n; i++) {
    add_hit(x, kick, beats[i]);
    if (i + 1 < n)
      add_hit(x, hat, (beats[i] + beats[i + 1]) / 2.);
  }
  for (i = 0; i < x->length; i++)
    x->data[i] += (smpl_t)(1e-3 * utils_lcg_noise(&floor_noise));
  del_fvec(kick);
  del_fvec(hat);
  return x;
}

/* what the tests run on */
static const char_t *method;

/* Track the groove of the n beats. The tempo played goes evenly from bpm0 at
 * the start to bpm1 at the end. After WARMUP, the tempo read has to stay
 * within tolerance of the one played at that moment, at every hop; at least
 * 9 beats in 10 have to be near a kick; and there have to be about as many
 * beats as kicks, not half or twice as many. */
static int check(const double *beats, uint_t n, double seconds, double bpm0,
                 double bpm1, double tolerance) {
  fvec_t *x = groove(beats, n, seconds), *out = new_fvec(1), in;
  aubio_tempo_t *t = new_aubio_tempo(method, WIN_SIZE, HOP_SIZE, SAMPLERATE);
  double worst = 0., bpm = 0.;
  uint_t i, k, found = 0, on = 0, kicks = 0;
  int err = 0;
  if (!x || !out || !t)
    return 1;
  in.length = HOP_SIZE;
  for (i = 0; (i + 1) * HOP_SIZE <= x->length; i++) {
    double now = (i + 1.) * HOP_SIZE / SAMPLERATE, off, at;
    in.data = x->data + i * HOP_SIZE;
    aubio_tempo_do(t, &in, out);
    bpm = aubio_tempo_get_bpm(t);
    if (now < WARMUP)
      continue;
    off = fabs(bpm / (bpm0 + (bpm1 - bpm0) * now / seconds) - 1.);
    /* NaN fails the test for good: kept in worst, the next value would take
     * its place */
    if (!isfinite(off))
      err = 1;
    else if (off > worst)
      worst = off;
    if (out->data[0] == 0)
      continue;
    at = aubio_tempo_get_last_s(t);
    found++;
    for (k = 0; k < n; k++)
      if (fabs(at - beats[k]) < BEAT_WINDOW) {
        on++;
        break;
      }
  }
  for (k = 0; k < n; k++)
    kicks += beats[k] >= WARMUP;
  PRINT_MSG("%.0f to %.0f bpm: tempo at most %.1f %% off, %.2f bpm at the "
            "end, %d of %d beats on a kick, %d kicks\n",
            bpm0, bpm1, 100. * worst, bpm, on, found, kicks);
  if (!(worst <= tolerance))
    err = 1;
  if (on * 10 < found * 9)
    err = 1;
  /* a tenth more or less, for the beats at both ends of the stretch */
  if (found * 10 < kicks * 9 || found * 10 > kicks * 11)
    err = 1;
  del_aubio_tempo(t);
  del_fvec(out);
  del_fvec(x);
  return err;
}

/* A normally distributed number, of mean 0 and deviation 1 (Box-Muller) */
static double gaussian(uint_t *seed) {
  /* utils_lcg_noise is in [-1, 1): u in (0, 1], for the logarithm */
  double u = (1. - utils_lcg_noise(seed)) / 2.;
  double v = (1. - utils_lcg_noise(seed)) / 2.;
  return sqrt(-2. * log(u)) * cos(2. * M_PI * v);
}

/* Each beat is moved from an even grid by an offset of its own, normally
 * distributed with a deviation of 15 ms and cut at 30 ms: about as much as a
 * steady drummer's beats vary. The grid does not drift, so the tempo to read is
 * the grid's, within 4 %, the usual limit for a tempo counted as right.
 * Not tried here: 90 bpm, which this groove reads at 180, the preference for
 * tempos near 120 bpm (aubio_tempo_set_prior). */
static int test_human_timing(void) {
  const double bpms[] = {107., 124., 141.};
  const double seconds = 20.;
  uint_t l, k, n;
  int err = 0;
  for (l = 0; l < sizeof(bpms) / sizeof(bpms[0]); l++) {
    double beats[MAX_BEATS], period = 60. / bpms[l];
    uint_t seed = 21 + l;
    /* from half a beat in, so that no offset goes before the start */
    for (n = 0, k = 0; (k + .5) * period < seconds - .2; k++, n++) {
      double off = .015 * gaussian(&seed);
      if (off > .03)
        off = .03;
      if (off < -.03)
        off = -.03;
      beats[n] = (k + .5) * period + off;
    }
    err |= check(beats, n, seconds, bpms[l], bpms[l], .04);
  }
  return err;
}

/* A tempo going evenly from 100 to 120 bpm, or back, over 24 s. The tempo
 * comes from the last seconds of input, so it trails the one played: 5 % off
 * at most. */
static int test_gradual_change(void) {
  const double ends[][2] = {{100., 120.}, {120., 100.}};
  const double seconds = 24.;
  uint_t l, n;
  int err = 0;
  for (l = 0; l < sizeof(ends) / sizeof(ends[0]); l++) {
    double beats[MAX_BEATS], at;
    for (n = 0, at = 0.; at < seconds - .2; n++) {
      beats[n] = at;
      at += 60. / (ends[l][0] + (ends[l][1] - ends[l][0]) * at / seconds);
    }
    err |= check(beats, n, seconds, ends[l][0], ends[l][1], .05);
  }
  return err;
}

int main(void) {
  uint_t i;
  int err = 0;
  for (i = 0; i < 2; i++) {
    method = i ? "specflux" : "default";
    PRINT_MSG("%s\n", method);
    err |= test_human_timing();
    err |= test_gradual_change();
  }
  return err;
}
