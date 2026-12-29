/* The beat phase, aubio_tempo_get_phase(), on four-to-the-floor whose
   off-beat hi-hat is louder than the kick in the spectral flux.

   A separate test from test-tempo-offbeat, so that each stays well inside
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
// of the hats of test material that tracked on the off-beat. Normalised to a
// peak of 0.9. Returns the signal, and the time of the first beat in first.
static fvec_t *house_groove(double bpm, double lead, double seconds, double hat,
                            uint_t samplerate) {
  uint_t n = (uint_t)((seconds + lead) * samplerate), i, j, k;
  uint_t kick_len = (uint_t)(.3 * samplerate),
         hat_len = (uint_t)(.06 * samplerate);
  uint_t snare_len = (uint_t)(.2 * samplerate);
  double period = 60. / bpm, ph, peak = 0., prev;
  fvec_t *x = new_fvec(n);
  double *kick = (double *)calloc(kick_len, sizeof(double));
  double *hh = (double *)calloc(hat_len, sizeof(double));
  double *sn = (double *)calloc(snare_len, sizeof(double));
  if (!x || !kick || !hh || !sn)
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
  for (k = 0; lead + k * period < seconds + lead - .3; k++) {
    uint_t b = (uint_t)floor((lead + k * period) * samplerate + .5);
    uint_t o = (uint_t)floor((lead + (k + .5) * period) * samplerate + .5);
    for (j = 0; j < kick_len && b + j < n; j++)
      x->data[b + j] += (smpl_t)kick[j];
    if (k % 2 == 1)
      for (j = 0; j < snare_len && b + j < n; j++)
        x->data[b + j] += (smpl_t)sn[j];
    if (o + hat_len < n)
      for (j = 0; j < hat_len; j++)
        x->data[o + j] += (smpl_t)hh[j];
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
  return x;
}

// Four-to-the-floor with the open hi-hat on the off-beat louder than the
// kick in the spectral flux, as in the drops of most Techno and House: the
// beat phase used to read the flux of every bin, where the hi-hat won, and
// sat on the off-beat for every hop after 8 s, with or without
// fast_response. Three bands of the flux now choose between the beat and
// the off-beat, and the kick and the snare outvote the hi-hat.
static int test_loud_hats(void) {
  const uint_t samplerate = 30000, hop_size = 500, win_size = 4096;
  const double bpm = 128., leads[] = {0., .1};
  const uint_t fasts[] = {0, 1};
  uint_t l, i, hops, near, beats, on;
  int err = 0;
  for (l = 0; l < sizeof(leads) / sizeof(leads[0]); l++) {
    fvec_t *x = house_groove(bpm, leads[l], 16., 1.5, samplerate);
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
      e = (at - leads[l]) * bpm / 60.;
      e = aubio_tempo_get_phase(t) - (e - floor(e));
      e -= floor(e + .5);
      hops++;
      if (fabs(e) < .1)
        near++;
      if (out->data[0] == 0)
        continue;
      // with fast_response, the beats are where the phase wraps
      e = (at - leads[l]) * bpm / 60.;
      e -= floor(e + .5);
      beats++;
      if (fabs(e) < .15)
        on++;
    }
    PRINT_MSG("loud hi-hats at %.0f bpm, fast %d, lead %.2fs: phase within "
              "0.1 beat of the kick at %d of %d hops after 8 s",
              bpm, fasts[l], leads[l], near, hops);
    if (fasts[l])
      PRINT_MSG(", %d of %d beats on the kick", on, beats);
    PRINT_MSG("\n");
    if (hops < 400 || near * 10 < hops * 9)
      err = 1;
    if (fasts[l] && (beats < 14 || on * 10 < beats * 9))
      err = 1;
    del_aubio_tempo(t);
    del_fvec(out);
    del_fvec(x);
  }
  return err;
}

int main(void) { return test_loud_hats(); }
