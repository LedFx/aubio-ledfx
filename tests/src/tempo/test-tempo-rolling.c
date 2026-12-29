/* The beat phase, aubio_tempo_get_phase(), and the beats, on
   four-to-the-floor with a loud off-beat hi-hat and a rolling bass on the
   sixteenths after and before each kick.

   A separate test from test-tempo-loudhats, so that each stays well inside
   meson's 30 s timeout under valgrind. */

#include <aubio.h>
#include "utils_tests.h"
#include <stdint.h>

static uint32_t house_seed;

static double house_noise(void) {
  house_seed = house_seed * 1664525u + 1013904223u;
  return (house_seed >> 8) / 16777216. - .5;
}

// a kick on every beat, an open hi-hat on every off-beat at hat times the
// level of the hats of test-tempo-loudhats, and a 55Hz bass note on the
// sixteenths after and before each beat at bass times the kick's level.
// Normalised to a peak of 0.9.
static fvec_t *rolling_groove(double bpm, double seconds, double hat,
                              double bass, uint_t samplerate) {
  uint_t n = (uint_t)(seconds * samplerate), i, j, k, q;
  uint_t kick_len = (uint_t)(.3 * samplerate),
         hat_len = (uint_t)(.06 * samplerate);
  uint_t bass_len = (uint_t)(.2 * samplerate);
  double period = 60. / bpm, ph, peak = 0., prev;
  fvec_t *x = new_fvec(n);
  double *kick = (double *)calloc(kick_len, sizeof(double));
  double *hh = (double *)calloc(hat_len, sizeof(double));
  double *bs = (double *)calloc(bass_len, sizeof(double));
  if (!x || !kick || !hh || !bs)
    return NULL;
  for (i = 0, ph = 0.; i < kick_len; i++) {
    double t = (double)i / samplerate;
    ph += 2. * M_PI * (50. + 110. * exp(-t * 35.)) / samplerate;
    kick[i] = sin(ph) * exp(-t * 9.);
  }
  house_seed = 7;
  prev = house_noise();
  for (i = 0; i < hat_len; i++) {
    double v = house_noise();
    hh[i] = (v - prev) * exp(-(double)i / samplerate * 70.) * hat;
    prev = v;
  }
  for (i = 0; i < bass_len; i++) {
    double t = (double)i / samplerate;
    bs[i] = sin(2. * M_PI * 55. * t) * (t < .01 ? t / .01 : 1.) *
            exp(-t * 12.) * bass;
  }
  for (k = 0; k * period < seconds - .3; k++) {
    uint_t b = (uint_t)floor(k * period * samplerate + .5);
    uint_t o = (uint_t)floor((k + .5) * period * samplerate + .5);
    for (j = 0; j < kick_len && b + j < n; j++)
      x->data[b + j] += (smpl_t)kick[j];
    if (o + hat_len < n)
      for (j = 0; j < hat_len; j++)
        x->data[o + j] += (smpl_t)hh[j];
    for (q = 1; q < 4; q += 2) {
      uint_t s = (uint_t)floor((k + q / 4.) * period * samplerate + .5);
      if (s + bass_len < n)
        for (j = 0; j < bass_len; j++)
          x->data[s + j] += (smpl_t)bs[j];
    }
  }
  house_seed = 11;
  for (i = 0; i < n; i++) {
    x->data[i] += (smpl_t)(house_noise() * 2e-3);
    if (fabs(x->data[i]) > peak)
      peak = fabs(x->data[i]);
  }
  for (i = 0; i < n; i++)
    x->data[i] = (smpl_t)(x->data[i] / peak * .9);
  free(kick);
  free(hh);
  free(bs);
  return x;
}

// Four-to-the-floor with a loud off-beat hi-hat and a rolling bass on the
// sixteenths after and before each kick. The bass adds nothing at the beat
// period below 160Hz but makes that band pulse less regularly, and each
// band counted by how regularly it pulses: the hi-hat outvoted the kick and
// the phase sat on the off-beat, with or without fast_response. The top band
// now counts half.
static int test_rolling(void) {
  const uint_t samplerate = 30000, hop_size = 500, win_size = 4096;
  const double bpm = 128.;
  const uint_t fasts[] = {0, 1};
  uint_t l, i, hops, near, beats, on;
  int err = 0;
  for (l = 0; l < sizeof(fasts) / sizeof(fasts[0]); l++) {
    fvec_t *x = rolling_groove(bpm, 16., 2.5, 3., samplerate);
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
      // the phase of the kicks at the end of the hop, and the distance of
      // the phase reported from it, in beats
      e = at * bpm / 60.;
      e = aubio_tempo_get_phase(t) - (e - floor(e));
      e -= floor(e + .5);
      hops++;
      if (fabs(e) < .1)
        near++;
      if (out->data[0] == 0)
        continue;
      // the beat's time against the nearest kick, in seconds
      e = aubio_tempo_get_last_s(t) * bpm / 60.;
      e = (e - floor(e + .5)) * 60. / bpm;
      beats++;
      if (fabs(e) < .07)
        on++;
    }
    PRINT_MSG(
        "rolling bass at %.0f bpm, fast %d: phase within 0.1 beat "
        "of the kick at %d of %d hops after 8 s, %d of %d beats within 70 ms "
        "of it\n",
        bpm, fasts[l], near, hops, on, beats);
    if (hops < 400 || near * 10 < hops * 9)
      err = 1;
    if (beats < 14 || on * 10 < beats * 9)
      err = 1;
    del_aubio_tempo(t);
    del_fvec(out);
    del_fvec(x);
  }
  return err;
}

int main(void) { return test_rolling(); }
