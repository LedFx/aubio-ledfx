/* The beat phase, aubio_tempo_get_phase(), through drum fills (#122).

   A separate test from test-tempo, so that each stays well inside meson's
   30 s timeout under valgrind. */

#include <aubio.h>
#include "utils_tests.h"
#include <stdint.h>

static uint32_t drums_seed;

static double drums_noise(void) {
  drums_seed = drums_seed * 1664525u + 1013904223u;
  return (drums_seed >> 8) / 16777216. - .5;
}

// a rock groove at bpm in 16th-note steps (kick on 1 and 3, snare on 2 and
// 4, 8th hi-hats), after lead seconds of noise floor. With fills, every
// fourth bar is a fill of kicks and snares on every 16th. With shift_at > 0,
// the groove jumps half a beat later at that time. Normalised to a peak of
// 0.9; the beat times go in beats, up to max_beats, their count in n_beats.
static fvec_t *drum_groove(double bpm, double lead, double seconds,
                           uint_t fills, double shift_at, uint_t samplerate,
                           double *beats, uint_t max_beats, uint_t *n_beats) {
  static const char *groove[16] = {"kh", "", "h", "", "sh", "", "h", "",
                                   "kh", "", "h", "", "sh", "", "h", ""};
  static const char *fill[16] = {"k", "K", "s", "w", "k", "K", "s", "s",
                                 "K", "k", "s", "w", "s", "s", "s", "s"};
  uint_t n = (uint_t)((seconds + lead) * samplerate), i, j;
  uint_t kick_len = (uint_t)(.3 * samplerate),
         hat_len = (uint_t)(.06 * samplerate);
  uint_t snare_len = (uint_t)(.2 * samplerate);
  double step = 60. / bpm / 4., ph, peak = 0., prev;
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
  drums_seed = 7;
  prev = drums_noise();
  for (i = 0; i < hat_len; i++) {
    double v = drums_noise();
    hh[i] = (v - prev) * exp(-(double)i / samplerate * 70.) * .5;
    prev = v;
  }
  drums_seed = 3;
  for (i = 0; i < snare_len; i++) {
    double t = (double)i / samplerate;
    sn[i] = drums_noise() * exp(-t * 18.) * 1.2 +
            sin(2. * M_PI * 185. * t) * exp(-t * 25.) * .7;
  }
  *n_beats = 0;
  for (i = 0;; i++) {
    double t = lead + i * step;
    const char *p;
    uint_t b;
    if (shift_at > 0 && t >= shift_at)
      t += 2 * step;
    if (t >= seconds + lead - .3)
      break;
    p = (fills && (i / 16) % 4 == 3) ? fill[i % 16] : groove[i % 16];
    if (i % 4 == 0 && *n_beats < max_beats)
      beats[(*n_beats)++] = t;
    b = (uint_t)floor(t * samplerate + .5);
    for (; *p; p++) {
      for (j = 0; b + j < n; j++) {
        if (*p == 'k' || *p == 'K') {
          if (j >= kick_len)
            break;
          x->data[b + j] += (smpl_t)(kick[j] * (*p == 'K' ? .6 : 1.));
        } else if (*p == 's' || *p == 'w') {
          if (j >= snare_len)
            break;
          x->data[b + j] += (smpl_t)(sn[j] * (*p == 'w' ? .3 : 1.));
        } else {
          if (j >= hat_len)
            break;
          x->data[b + j] += (smpl_t)hh[j];
        }
      }
    }
  }
  drums_seed = 11;
  for (i = 0; i < n; i++) {
    x->data[i] += (smpl_t)(drums_noise() * 2e-3);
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

// the beat phase at each beat, from the end of the last hop at or before it,
// as a distance to the beat in [0, 0.5]; the phase after every hop goes in
// errors, one per beat
static int drum_phase_errors(fvec_t *x, const double *beats, uint_t n_beats,
                             uint_t fast, double *errors) {
  const uint_t samplerate = 30000, hop_size = 500, win_size = 4096;
  aubio_tempo_t *t = new_aubio_tempo("default", win_size, hop_size, samplerate);
  fvec_t in, *out = new_fvec(1);
  uint_t i, k = 0;
  if (!t || !out)
    return 1;
  if (aubio_tempo_set_fast_response(t, fast))
    return 1;
  in.length = hop_size;
  for (i = 0; (i + 1) * hop_size <= x->length; i++) {
    double end = (i + 1.) * hop_size / samplerate, ph;
    in.data = x->data + i * hop_size;
    aubio_tempo_do(t, &in, out);
    ph = aubio_tempo_get_phase(t);
    // the hops whose end is at or before the beat, the last of them counts
    while (k < n_beats && beats[k] < end)
      k++;
    if (k < n_beats && end <= beats[k])
      errors[k] = ph > .5 ? 1. - ph : ph;
  }
  del_aubio_tempo(t);
  del_fvec(out);
  return 0;
}

// On drum fills the beat phase followed the snare rolls between the beats:
// at 110 bpm with a 16th-note fill every fourth bar, it read 0.2 to 0.43
// beat late for each fill and about two beats after it. It is now held at
// the period through the fill. A real change of phase is still followed,
// after the 6 beats the hold lasts.
static int test_phase_fills(void) {
  const uint_t samplerate = 30000;
  // fast_response off and on, at three lead-ins between them
  const double leads[] = {0., .1, .2};
  const uint_t fasts[] = {0, 1, 0};
  double beats[128], errors[128], settled = 0.;
  uint_t l, k, n_beats, counted, near;
  int err = 0;
  fvec_t *x;
  for (l = 0; l < sizeof(leads) / sizeof(leads[0]); l++) {
    x = drum_groove(110., leads[l], 30., 1, 0., samplerate, beats, 128,
                    &n_beats);
    if (!x)
      return 1;
    for (k = 0; k < n_beats; k++)
      errors[k] = 1.;
    if (drum_phase_errors(x, beats, n_beats, fasts[l], errors))
      return 1;
    counted = near = 0;
    for (k = 0; k < n_beats; k++) {
      if (beats[k] < 8.)
        continue;
      counted++;
      if (errors[k] < .1)
        near++;
    }
    PRINT_MSG("fills at 110 bpm, fast %d, lead %.2fs: phase within 0.1 "
              "beat at %d of %d beats after 8 s\n",
              fasts[l], leads[l], near, counted);
    if (counted < 30 || near * 100 < counted * 95)
      err = 1;
    del_fvec(x);
  }
  // half a beat later from 15 s, no fills: a real change of phase is followed
  x = drum_groove(110., 0., 40., 0, 15., samplerate, beats, 128, &n_beats);
  if (!x)
    return 1;
  for (k = 0; k < n_beats; k++)
    errors[k] = 1.;
  if (drum_phase_errors(x, beats, n_beats, 1, errors))
    return 1;
  for (k = 0; k < n_beats; k++) {
    if (beats[k] >= 15. && errors[k] >= .1 && k + 1 < n_beats)
      settled = beats[k + 1] - 15.;
  }
  PRINT_MSG("half a beat later at 15 s: phase within 0.1 beat for good "
            "%.2f s after\n",
            settled);
  if (settled > 7.)
    err = 1;
  del_fvec(x);
  return err;
}

int main(void) { return test_phase_fills(); }
