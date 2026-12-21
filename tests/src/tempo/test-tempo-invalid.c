/* Tempo after invalid input: two blocks of NaN, of infinities, of huge values
   or of random bits read as floats, 10 s into a groove. The beats must come
   back within 3 s and match those of the same groove without them. The huge
   values used to stay in the running mean of the detection function, and no
   beat came for the rest of the stream. */

#include <aubio.h>
#include "utils_tests.h"

#define SR 30000
#define HOP 500
#define SECONDS 24
#define BPM 125.
#define NHOPS (SECONDS * SR / HOP)
#define BAD_HOP (10 * SR / HOP)

enum { CLEAN, BAD_NAN, BAD_INF, BAD_MINUS_INF, BAD_1E30, BAD_3E38, BAD_BITS,
  N_KINDS };
static const char_t *names[N_KINDS] = { "clean", "NaN", "inf", "-inf",
  "1e30", "3e38", "random bits" };

/* a sample of the invalid blocks: random bits have any exponent, so most
   blocks of them also hold values that are merely large */
static smpl_t bad_sample (uint_t kind, uint_t *seed)
{
  union { uint_t i; float f; } u;
  switch (kind) {
    case BAD_NAN: return (smpl_t)NAN;
    case BAD_INF: return (smpl_t)INFINITY;
    case BAD_MINUS_INF: return (smpl_t)-INFINITY;
    case BAD_1E30: return (smpl_t)1e30;
    case BAD_3E38: return (smpl_t)3e38;
    default:
      utils_lcg_noise (seed);
      u.i = *seed;
      return (smpl_t)u.f;
  }
}

/* the hops of the beats, at most n of them; returns how many */
static uint_t beats_of (const char_t *method, uint_t kind, uint_t *hops,
    uint_t n)
{
  const double two_pi = 6.283185307179586, beat = 60. / BPM;
  aubio_tempo_t *o = new_aubio_tempo (method, 4096, HOP, SR);
  fvec_t *in = new_fvec (HOP), *out = new_fvec (1);
  uint_t k, j, count = 0, seed = 1, bits = 1;
  if (!o || !in || !out) return 0;
  for (k = 0; k < NHOPS; k++) {
    for (j = 0; j < HOP; j++) {
      double t = (double)(k * HOP + j) / SR, tb = fmod (t, beat);
      double s = .6 * exp (-tb / .06) * sin (two_pi * 55. * tb);
      s += .003 * utils_lcg_noise (&seed);
      in->data[j] = kind != CLEAN && k >= BAD_HOP && k < BAD_HOP + 2
        ? bad_sample (kind, &bits) : (smpl_t)s;
    }
    aubio_tempo_do (o, in, out);
    if (out->data[0] != 0 && count < n) hops[count++] = k;
  }
  del_aubio_tempo (o);
  del_fvec (in);
  del_fvec (out);
  return count;
}

int main (void)
{
  static const char_t *methods[2] = { "default", "beatnn" };
  static uint_t clean[NHOPS], got[NHOPS];
  uint_t m, kind, i, j, err = 0;
  for (m = 0; m < 2; m++) {
    uint_t n_clean = beats_of (methods[m], CLEAN, clean, NHOPS), late = 0;
    for (i = 0; i < n_clean; i++)
      if (clean[i] >= BAD_HOP + 3 * SR / HOP) late++;
    if (late < 20) {
      PRINT_ERR ("%s: %d beats without invalid input\n", methods[m], late);
      err = 1;
    }
    for (kind = 1; kind < N_KINDS; kind++) {
      uint_t n = beats_of (methods[m], kind, got, NHOPS), found = 0;
      for (i = 0; i < n_clean; i++) {
        if (clean[i] < BAD_HOP + 3 * SR / HOP) continue;
        for (j = 0; j < n; j++)
          if (got[j] + 2 >= clean[i] && got[j] <= clean[i] + 2) break;
        if (j < n) found++;
      }
      PRINT_MSG ("%s after %s: %d of %d beats\n", methods[m], names[kind],
          found, late);
      if (found != late) err = 1;
    }
  }
  aubio_cleanup ();
  return err;
}
