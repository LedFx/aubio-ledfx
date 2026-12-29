/* The beat phase, aubio_tempo_get_phase(), and the beats, on a groove
   with no kick: a hit on every beat and a weaker one on the swung eighth
   before it, two thirds of the way to the next beat.

   A separate test from the others, so that each stays well inside meson's
   30 s timeout under valgrind. */

#include <aubio.h>
#include "utils_tests.h"
#include <stdint.h>

static uint32_t swing_seed;

static double swing_noise(void) {
  swing_seed = swing_seed * 1664525u + 1013904223u;
  return (swing_seed >> 8) / 16777216. - .5;
}

// at bpm: a noise burst on every beat, and one at swung times its level on
// the swung eighth (two thirds of a beat on), each 0.15 s long with a
// decay of 18/s. Normalised to a peak of 0.9.
static fvec_t *swing_groove(double bpm, double seconds, double swung,
                            uint_t samplerate) {
  uint_t n = (uint_t)(seconds * samplerate), i, j, k;
  uint_t len = (uint_t)(.15 * samplerate);
  double period = 60. / bpm, peak = 0.;
  fvec_t *x = new_fvec(n);
  double *on = (double *)calloc(len, sizeof(double));
  double *off = (double *)calloc(len, sizeof(double));
  if (!x || !on || !off)
    return NULL;
  swing_seed = 3;
  for (i = 0; i < len; i++)
    on[i] = swing_noise() * exp(-(double)i / samplerate * 18.);
  swing_seed = 4;
  for (i = 0; i < len; i++)
    off[i] = swing_noise() * exp(-(double)i / samplerate * 18.) * swung;
  for (k = 0; (k + 1.) * period < seconds - .3; k++) {
    uint_t b = (uint_t)floor(k * period * samplerate + .5);
    uint_t s = (uint_t)floor((k + 2. / 3.) * period * samplerate + .5);
    for (j = 0; j < len && b + j < n; j++)
      x->data[b + j] += (smpl_t)on[j];
    for (j = 0; j < len && s + j < n; j++)
      x->data[s + j] += (smpl_t)off[j];
  }
  swing_seed = 11;
  for (i = 0; i < n; i++) {
    x->data[i] += (smpl_t)(swing_noise() * 2e-3);
    if (fabs(x->data[i]) > peak)
      peak = fabs(x->data[i]);
  }
  for (i = 0; i < n; i++)
    x->data[i] = (smpl_t)(x->data[i] / peak * .9);
  free(on);
  free(off);
  return x;
}

// A swung eighth at 0.7 of the beat's level, at 80 bpm. The beat phase was
// the centre of the two, 0.09 beat early, and every beat came about 90 ms
// before the hit on the beat, with or without fast_response. The phase is
// now the strongest pulse near it.
static int test_swing(void) {
  const uint_t samplerate = 30000, hop_size = 500, win_size = 4096;
  const double bpm = 80.;
  const uint_t fasts[] = {0, 1};
  uint_t l, i, hops, near, beats, on;
  int err = 0;
  for (l = 0; l < sizeof(fasts) / sizeof(fasts[0]); l++) {
    fvec_t *x = swing_groove(bpm, 16., .7, samplerate);
    aubio_tempo_t *t =
        new_aubio_tempo("default", win_size, hop_size, samplerate);
    fvec_t in, *out = new_fvec(1);
    if (!x || !t || !out)
      return 1;
    if (aubio_tempo_set_fast_response(t, fasts[l]))
      return 1;
    in.length = hop_size;
    hops = near = beats = on = 0;
    for (i = 0; (i + 1) * hop_size <= x->length; i++) {
      double at = (i + 1.) * hop_size / samplerate, e;
      in.data = x->data + i * hop_size;
      aubio_tempo_do(t, &in, out);
      if (at < 8.)
        continue;
      // the phase of the beats at the end of the hop, and the distance of
      // the phase reported from it, in beats
      e = at * bpm / 60.;
      e = aubio_tempo_get_phase(t) - (e - floor(e));
      e -= floor(e + .5);
      hops++;
      if (fabs(e) < .05)
        near++;
      if (out->data[0] == 0)
        continue;
      // the beat's time against the nearest hit on the beat, in seconds
      e = aubio_tempo_get_last_s(t) * bpm / 60.;
      e = (e - floor(e + .5)) * 60. / bpm;
      beats++;
      if (fabs(e) < .05)
        on++;
    }
    PRINT_MSG(
        "swung eighths at %.0f bpm, fast %d: phase within 0.05 beat "
        "of the beat at %d of %d hops after 8 s, %d of %d beats within 50 ms "
        "of it\n",
        bpm, fasts[l], near, hops, on, beats);
    if (hops < 400 || near * 10 < hops * 9)
      err = 1;
    if (beats < 9 || on * 10 < beats * 9)
      err = 1;
    del_aubio_tempo(t);
    del_fvec(out);
    del_fvec(x);
  }
  return err;
}

int main(void) { return test_swing(); }
