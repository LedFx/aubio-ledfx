/* The beat phase, aubio_tempo_get_phase(), and the beats, on
   four-to-the-floor with a trance kick: a short click, then a body whose
   pitch falls from 350Hz to 50Hz and rings for most of the beat, so that its
   energy reaches the band below 160Hz tens of milliseconds after the click
   and stays there.

   A separate test from the others, so that each stays well inside meson's
   30 s timeout under valgrind. */

#include <aubio.h>
#include "utils_tests.h"
#include <stdint.h>

static uint32_t trance_seed;

static double trance_noise(void) {
  trance_seed = trance_seed * 1664525u + 1013904223u;
  return (trance_seed >> 8) / 16777216. - .5;
}

// trance at bpm: on every beat a click (6 ms of noise, decay 600/s, at
// 0.15) and a body whose pitch falls from 350Hz to 50Hz at 20/s, with a
// decay of 2.5/s and a 4 ms fade-in; an open hi-hat at hat on every
// off-beat. Normalised to a peak of 0.9.
static fvec_t *trance_groove(double bpm, double seconds, double hat,
                             uint_t samplerate) {
  uint_t n = (uint_t)(seconds * samplerate), i, j, k;
  uint_t body_len = (uint_t)(.4 * samplerate);
  uint_t click_len = (uint_t)(.006 * samplerate);
  uint_t hat_len = (uint_t)(.06 * samplerate);
  double period = 60. / bpm, ph, peak = 0., prev;
  fvec_t *x = new_fvec(n);
  double *body = (double *)calloc(body_len, sizeof(double));
  double *click = (double *)calloc(click_len, sizeof(double));
  double *hh = (double *)calloc(hat_len, sizeof(double));
  if (!x || !body || !click || !hh)
    return NULL;
  for (i = 0, ph = 0.; i < body_len; i++) {
    double t = (double)i / samplerate;
    ph += 2. * M_PI * (50. + 300. * exp(-t * 20.)) / samplerate;
    body[i] = sin(ph) * exp(-t * 2.5) * (t < .004 ? t / .004 : 1.);
  }
  trance_seed = 5;
  for (i = 0; i < click_len; i++)
    click[i] = trance_noise() * exp(-(double)i / samplerate * 600.) * .15;
  trance_seed = 7;
  prev = trance_noise();
  for (i = 0; i < hat_len; i++) {
    double v = trance_noise();
    hh[i] = (v - prev) * exp(-(double)i / samplerate * 70.) * hat;
    prev = v;
  }
  for (k = 0; k * period < seconds - .45; k++) {
    uint_t b = (uint_t)floor(k * period * samplerate + .5);
    uint_t o = (uint_t)floor((k + .5) * period * samplerate + .5);
    for (j = 0; j < body_len && b + j < n; j++)
      x->data[b + j] += (smpl_t)body[j];
    for (j = 0; j < click_len && b + j < n; j++)
      x->data[b + j] += (smpl_t)click[j];
    for (j = 0; j < hat_len && o + j < n; j++)
      x->data[o + j] += (smpl_t)hh[j];
  }
  trance_seed = 11;
  for (i = 0; i < n; i++) {
    x->data[i] += (smpl_t)(trance_noise() * 2e-3);
    if (fabs(x->data[i]) > peak)
      peak = fabs(x->data[i]);
  }
  for (i = 0; i < n; i++)
    x->data[i] = (smpl_t)(x->data[i] / peak * .9);
  free(body);
  free(click);
  free(hh);
  return x;
}

// The band below 160Hz pulses steadily, as a kick on every beat makes it,
// but its phase, the centre of its flux, sat 0.17 beat after the click: no
// beat was within 70 ms of a kick, with or without fast_response. How far
// the low band lags the strongest pulse is now taken back.
static int test_kick_lag(void) {
  const uint_t samplerate = 30000, hop_size = 500, win_size = 4096;
  const double bpm = 138.;
  const uint_t fasts[] = {0, 1};
  uint_t l, i, hops, near, beats, on;
  int err = 0;
  for (l = 0; l < sizeof(fasts) / sizeof(fasts[0]); l++) {
    fvec_t *x = trance_groove(bpm, 16., .5, samplerate);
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
        "trance kick at %.0f bpm, fast %d: phase within 0.1 beat of "
        "the kick at %d of %d hops after 8 s, %d of %d beats within 70 ms "
        "of it\n",
        bpm, fasts[l], near, hops, on, beats);
    if (hops < 400 || near * 10 < hops * 8)
      err = 1;
    if (beats < 16 || on * 10 < beats * 9)
      err = 1;
    del_aubio_tempo(t);
    del_fvec(out);
    del_fvec(x);
  }
  return err;
}

int main(void) { return test_kick_lag(); }
