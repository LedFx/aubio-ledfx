/* Beats on a groove whose off-beat is about as strong as the beat: with
   fast_response (#121), and after digital silence without it (#128).

   A separate test from test-tempo, so that each stays well inside meson's
   30 s timeout under valgrind. */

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

// With fast_response, the beat tracker's comb chose between the beat and
// the off-beat of house, scored within a percent of each other, and kept
// the off-beat once it locked: at 128 bpm, with these leads, every beat
// after 8 s was on the open hi-hat. The beats are now where the beat phase
// wraps.
static int test_fast_offbeat(void) {
  const uint_t samplerate = 30000, hop_size = 500, win_size = 4096;
  const double bpm = 128., leads[] = {0., .05, .1, .25};
  uint_t l, i, beats, on;
  int err = 0;
  for (l = 0; l < sizeof(leads) / sizeof(leads[0]); l++) {
    fvec_t *x = house_groove(bpm, leads[l], 20., .6, samplerate);
    aubio_tempo_t *t =
        new_aubio_tempo("default", win_size, hop_size, samplerate);
    fvec_t in, *out = new_fvec(1);
    if (!x || !t || !out)
      return 1;
    if (aubio_tempo_set_fast_response(t, 1))
      return 1;
    in.length = hop_size;
    beats = on = 0;
    for (i = 0; (i + 1) * hop_size <= x->length; i++) {
      double at, e;
      in.data = x->data + i * hop_size;
      aubio_tempo_do(t, &in, out);
      if (out->data[0] == 0)
        continue;
      at = (i + 1.) * hop_size / samplerate;
      if (at < 8.)
        continue;
      beats++;
      // in beats from the nearest kick
      e = (at - leads[l]) * bpm / 60.;
      e -= floor(e + .5);
      if (fabs(e) < .15)
        on++;
    }
    PRINT_MSG("house at %.0f bpm, lead %.2fs: %d of %d beats after 8 s on "
              "the kick, %.2f bpm\n",
              bpm, leads[l], on, beats, aubio_tempo_get_bpm(t));
    if (beats < 20 || on * 10 < beats * 9)
      err = 1;
    del_aubio_tempo(t);
    del_fvec(out);
    del_fvec(x);
  }
  return err;
}

// Without fast_response, the comb's phase was kept from the one step the
// context-dependent model started on, and which step that was depended on
// where the music fell on the 1.5 s step grid: with these seconds of digital
// silence first, every beat after 8 s was on the open hi-hat (#128).
static int test_silence_lock(void) {
  const uint_t samplerate = 30000, hop_size = 500, win_size = 4096;
  const double bpm = 128., silences[] = {.5, 1.4};
  uint_t l, i, beats, on, z;
  int err = 0;
  for (l = 0; l < sizeof(silences) / sizeof(silences[0]); l++) {
    fvec_t *g = house_groove(bpm, 0., 20., .6, samplerate);
    fvec_t *x;
    aubio_tempo_t *t =
        new_aubio_tempo("default", win_size, hop_size, samplerate);
    fvec_t in, *out = new_fvec(1);
    if (!g || !t || !out)
      return 1;
    if (aubio_tempo_set_fast_response(t, 0))
      return 1;
    z = (uint_t)(silences[l] * samplerate);
    x = new_fvec(z + g->length);
    if (!x)
      return 1;
    for (i = 0; i < g->length; i++)
      x->data[z + i] = g->data[i];
    in.length = hop_size;
    beats = on = 0;
    for (i = 0; (i + 1) * hop_size <= x->length; i++) {
      double at, e;
      in.data = x->data + i * hop_size;
      aubio_tempo_do(t, &in, out);
      if (out->data[0] == 0)
        continue;
      at = (i + 1.) * hop_size / samplerate;
      if (at < 8.)
        continue;
      beats++;
      e = (at - silences[l]) * bpm / 60.;
      e -= floor(e + .5);
      if (fabs(e) < .15)
        on++;
    }
    PRINT_MSG("house at %.0f bpm after %.1fs of digital silence: %d of %d "
              "beats after 8 s on the kick, %.2f bpm\n",
              bpm, silences[l], on, beats, aubio_tempo_get_bpm(t));
    if (beats < 20 || on * 10 < beats * 9)
      err = 1;
    del_aubio_tempo(t);
    del_fvec(out);
    del_fvec(x);
    del_fvec(g);
  }
  return err;
}

int main(void) {
  int err = test_fast_offbeat();
  if (test_silence_lock())
    err = 1;
  return err;
}
