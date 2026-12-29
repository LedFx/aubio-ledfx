/* The beat phase, aubio_tempo_get_phase(), and the beats, on
   four-to-the-floor with a closed hi-hat on the sixteenth before each beat,
   louder than the kick in the spectral flux.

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

// house at bpm, lead seconds of noise floor first: a kick on every beat, a
// snare on 2 and 4, an open hi-hat on every off-beat at hat times the level
// of the hats of test-tempo-loudhats, and a closed hi-hat on the sixteenth
// before each beat at closed times that level. Normalised to a peak of 0.9.
static fvec_t *house_groove(double bpm, double lead, double seconds, double hat,
                            double closed, uint_t samplerate) {
  uint_t n = (uint_t)((seconds + lead) * samplerate), i, j, k;
  uint_t kick_len = (uint_t)(.3 * samplerate),
         hat_len = (uint_t)(.06 * samplerate);
  uint_t snare_len = (uint_t)(.2 * samplerate);
  uint_t closed_len = (uint_t)(.03 * samplerate);
  double period = 60. / bpm, ph, peak = 0., prev;
  fvec_t *x = new_fvec(n);
  double *kick = (double *)calloc(kick_len, sizeof(double));
  double *hh = (double *)calloc(hat_len, sizeof(double));
  double *sn = (double *)calloc(snare_len, sizeof(double));
  double *ch = (double *)calloc(closed_len, sizeof(double));
  if (!x || !kick || !hh || !sn || !ch)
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
  house_seed = 3;
  for (i = 0; i < snare_len; i++)
    sn[i] = house_noise() * exp(-(double)i / samplerate * 18.) * .4;
  house_seed = 13;
  prev = house_noise();
  for (i = 0; i < closed_len; i++) {
    double v = house_noise();
    ch[i] = (v - prev) * exp(-(double)i / samplerate * 150.) * closed;
    prev = v;
  }
  for (k = 0; lead + k * period < seconds + lead - .3; k++) {
    uint_t b = (uint_t)floor((lead + k * period) * samplerate + .5);
    uint_t o = (uint_t)floor((lead + (k + .5) * period) * samplerate + .5);
    uint_t s = (uint_t)floor((lead + (k + .75) * period) * samplerate + .5);
    for (j = 0; j < kick_len && b + j < n; j++)
      x->data[b + j] += (smpl_t)kick[j];
    if (k % 2 == 1)
      for (j = 0; j < snare_len && b + j < n; j++)
        x->data[b + j] += (smpl_t)sn[j];
    if (o + hat_len < n)
      for (j = 0; j < hat_len; j++)
        x->data[o + j] += (smpl_t)hh[j];
    if (s + closed_len < n)
      for (j = 0; j < closed_len; j++)
        x->data[s + j] += (smpl_t)ch[j];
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
  free(sn);
  free(ch);
  return x;
}

// Four-to-the-floor with a closed hi-hat on the sixteenth before each beat,
// louder than the kick in the spectral flux. The beat phase is the centre of
// everything that pulses at the beat period, and the hi-hat pulled it about
// 0.2 beat early: no beat was within 70 ms of a kick, with or without
// fast_response. While the band below 160Hz pulses steadily, the phase is
// now the kick's.
static int test_kick(void) {
  const uint_t samplerate = 30000, hop_size = 500, win_size = 4096;
  const double bpm = 128.;
  const uint_t fasts[] = {0, 1};
  uint_t l, i, hops, near, beats, on;
  int err = 0;
  for (l = 0; l < sizeof(fasts) / sizeof(fasts[0]); l++) {
    fvec_t *x = house_groove(bpm, 0., 16., .5, 2., samplerate);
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
        "sixteenth hi-hats at %.0f bpm, fast %d: phase within 0.1 beat "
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

int main(void) { return test_kick(); }
