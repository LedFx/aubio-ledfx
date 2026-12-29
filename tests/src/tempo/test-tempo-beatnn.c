/* The "beatnn" tempo method: a beat activation network, mixed with the
   spectral flux, in place of the onset detection function. The network gives
   the probabilities the trained one gives in Python. On a house groove, its
   activation stays between 0 and 1, peaks on the kicks and not on an open
   hi-hat as loud on every off-beat (0.71 against 0.004 with the weights of
   2026-12-21), and does not depend on the tempo object's window; with the
   hi-hats 6 dB down, the beats fall on the kicks. */

#include <aubio.h>
#include "utils_tests.h"
#include "src/tempo/beatnn-fixture.h"
#include <stdint.h>

static uint32_t seed;

static double noise(void) {
  seed = seed * 1664525u + 1013904223u;
  return (seed >> 8) / 16777216. - .5;
}

/* a kick on every beat, an open hi-hat on every off-beat hat_gain times as
   loud, a little noise; peak 0.9 */
static fvec_t *groove(double bpm, double seconds, uint_t samplerate,
                      double hat_gain) {
  uint_t n = (uint_t)(seconds * samplerate), i, j, k;
  uint_t kick_len = (uint_t)(.3 * samplerate),
         hat_len = (uint_t)(.06 * samplerate);
  double period = 60. / bpm, ph = 0., peak = 0., prev;
  fvec_t *x = new_fvec(n);
  double *kick = (double *)calloc(kick_len, sizeof(double));
  double *hh = (double *)calloc(hat_len, sizeof(double));
  if (!x || !kick || !hh)
    return NULL;
  for (i = 0; i < kick_len; i++) {
    double t = (double)i / samplerate;
    ph += 2. * M_PI * (50. + 110. * exp(-t * 35.)) / samplerate;
    kick[i] = sin(ph) * exp(-t * 9.);
  }
  seed = 7;
  prev = noise();
  for (i = 0; i < hat_len; i++) {
    double v = noise();
    hh[i] = (v - prev) * exp(-(double)i / samplerate * 70.) * 1.5 * hat_gain;
    prev = v;
  }
  for (k = 0; (k + 1) * period < seconds; k++) {
    uint_t b = (uint_t)floor(k * period * samplerate + .5);
    uint_t o = (uint_t)floor((k + .5) * period * samplerate + .5);
    for (j = 0; j < kick_len && b + j < n; j++)
      x->data[b + j] += (smpl_t)kick[j];
    for (j = 0; j < hat_len && o + j < n; j++)
      x->data[o + j] += (smpl_t)hh[j];
  }
  seed = 11;
  for (i = 0; i < n; i++) {
    x->data[i] += (smpl_t)(noise() * 2e-3);
    if (fabs(x->data[i]) > peak)
      peak = fabs(x->data[i]);
  }
  for (i = 0; i < n; i++)
    x->data[i] = (smpl_t)(x->data[i] / peak * .9);
  free(kick);
  free(hh);
  return x;
}

/* runs x through tempo; returns the number of beats after skip seconds, and
   how many of them are within 50 ms of a kick */
static uint_t run(fvec_t *x, uint_t win, uint_t hop, uint_t samplerate,
                  double bpm, double skip, uint_t *on_kick, smpl_t *act_min,
                  smpl_t *act_max, smpl_t *tempo_bpm) {
  aubio_tempo_t *o = new_aubio_tempo("beatnn", win, hop, samplerate);
  fvec_t *in = new_fvec(hop), *out = new_fvec(1);
  uint_t i, j, beats = 0;
  double period = 60. / bpm;
  *on_kick = 0;
  *act_min = 1.;
  *act_max = 0.;
  if (!o || !in || !out)
    return 0;
  for (i = 0; (i + 1) * hop <= x->length; i++) {
    smpl_t a;
    for (j = 0; j < hop; j++)
      in->data[j] = x->data[i * hop + j];
    aubio_tempo_do(o, in, out);
    a = aubio_tempo_get_activation(o);
    if (a < *act_min)
      *act_min = a;
    if (a > *act_max)
      *act_max = a;
    if (out->data[0] != 0) {
      double t = aubio_tempo_get_last_s(o), e;
      if (t < skip)
        continue;
      beats++;
      e = t / period - floor(t / period + .5);
      if (fabs(e * period) < .05)
        (*on_kick)++;
    }
  }
  *tempo_bpm = aubio_tempo_get_bpm(o);
  del_aubio_tempo(o);
  del_fvec(in);
  del_fvec(out);
  return beats;
}

/* the mean, over the beats after 4 s, of the activation's highest value
   within 30 ms of each kick and of each hi-hat; the activation of a hop is
   for 2 hops before its end */
static void peaks(fvec_t *x, uint_t win, uint_t hop, uint_t samplerate,
                  double bpm, double *on_kicks, double *on_hats) {
  aubio_tempo_t *o = new_aubio_tempo("beatnn", win, hop, samplerate);
  fvec_t *in = new_fvec(hop), *out = new_fvec(1);
  uint_t i, j, n = x->length / hop, nb = 0;
  double period = 60. / bpm, *act = (double *)calloc(n, sizeof(double));
  *on_kicks = *on_hats = 0.;
  if (!o || !in || !out || !act)
    return;
  for (i = 0; i < n; i++) {
    for (j = 0; j < hop; j++)
      in->data[j] = x->data[i * hop + j];
    aubio_tempo_do(o, in, out);
    act[i] = aubio_tempo_get_activation(o);
  }
  for (j = 0; (j + 1) * period < (double)x->length / samplerate; j++) {
    double k = j * period, h = k + period / 2., mk = 0., mh = 0.;
    if (k < 4.)
      continue;
    for (i = 0; i < n; i++) {
      double t = (i + 1.) * hop / samplerate - 2. * hop / samplerate;
      if (fabs(t - k) < .03 && act[i] > mk)
        mk = act[i];
      if (fabs(t - h) < .03 && act[i] > mh)
        mh = act[i];
    }
    *on_kicks += mk;
    *on_hats += mh;
    nb++;
  }
  if (nb) {
    *on_kicks /= nb;
    *on_hats /= nb;
  }
  free(act);
  del_aubio_tempo(o);
  del_fvec(in);
  del_fvec(out);
}

/* the network alone: the fixture's signal (scripts/beatnn/export_model.py,
   fixture_signal) gives the probabilities the trained network gives in
   Python. The fixture's mel bands are from a single precision build: a
   double precision one, or another FFT, moves the outputs by up to about
   1e-4. python/tests/test_tempo_beatnn.py checks the network to 1e-5 on the
   same build's bands. */
static uint_t parity(void) {
  const double two_pi = 6.283185307179586, beat = 60. / FIX_BPM;
  static const double notes[4] = {220., 261.6, 196., 246.9};
  aubio_tempo_t *o = new_aubio_tempo("beatnn", 4096, FIX_HOP, FIX_SR);
  fvec_t *in = new_fvec(FIX_HOP), *out = new_fvec(1);
  uint_t n, j, lcg = 1, bad = 0;
  double maxdiff = 0.;
  if (!o || !in || !out)
    return 1;
  for (n = 0; n < FIX_NHOPS; n++) {
    double got[2];
    for (j = 0; j < FIX_HOP; j++) {
      double t = (double)(n * FIX_HOP + j) / FIX_SR, tb = fmod(t, beat);
      double th = fmod(t + beat / 2, beat);
      double s = 0.5 * exp(-tb / 0.08) * sin(two_pi * 55. * tb);
      s += 0.05 * utils_lcg_noise(&lcg) * exp(-th / 0.015);
      if (t >= 5) {
        double f = notes[(uint_t)(t / (2 * beat)) % 4];
        s += 0.06 * (sin(two_pi * f * t) + sin(two_pi * 1.5 * f * t));
      }
      in->data[j] = (smpl_t)(float)s;
    }
    aubio_tempo_do(o, in, out);
    got[0] = aubio_tempo_get_activation(o);
    got[1] = aubio_tempo_get_downbeat_activation(o);
    for (j = 0; j < 2; j++) {
      double d = fabs(got[j] - fix_act[2 * n + j]);
      if (!(d <= 5e-4))
        bad++; /* a NaN counts too */
      if (d > maxdiff)
        maxdiff = d;
    }
  }
  PRINT_MSG("network against the trained one in Python: at most %.1e apart, "
            "%d values off\n",
            maxdiff, bad);
  del_aubio_tempo(o);
  del_fvec(in);
  del_fvec(out);
  return bad != 0;
}

int main(void) {
  uint_t err = parity(), beats, on_kick;
  smpl_t lo, hi, bpm;
  fvec_t *x = groove(126., 20., 30000, .5);
  if (!x)
    return 1;

  /* LedFx's settings */
  beats = run(x, 4096, 500, 30000, 126., 8., &on_kick, &lo, &hi, &bpm);
  PRINT_MSG("30000 Hz, 4096/500: %d beats after 8 s, %d on a kick, "
            "%.1f bpm, activation %.3f to %.3f\n",
            beats, on_kick, bpm, lo, hi);
  if (lo < 0 || hi > 1)
    err++;
  if (beats < 20 || on_kick < beats * 9 / 10)
    err++;
  if (fabs(bpm - 126.) > 2.)
    err++;

  del_fvec(x);

  /* hi-hats as loud as the kicks: the activation peaks on the kicks, the
     same whatever the tempo object's window */
  x = groove(126., 20., 30000, 1.);
  if (!x)
    return 1;
  {
    double on_kicks, on_hats, k2, h2;
    peaks(x, 4096, 500, 30000, 126., &on_kicks, &on_hats);
    peaks(x, 1024, 500, 30000, 126., &k2, &h2);
    PRINT_MSG("activation peaks: %.3f on the kicks, %.3f on the hi-hats\n",
              on_kicks, on_hats);
    if (!(on_kicks > .3 && on_kicks >= 2. * on_hats))
      err++;
    if (k2 != on_kicks || h2 != on_hats)
      err++;
  }
  del_fvec(x);

  /* another rate runs too */
  x = groove(126., 12., 44100, .5);
  if (!x)
    return 1;
  beats = run(x, 2048, 512, 44100, 126., 6., &on_kick, &lo, &hi, &bpm);
  PRINT_MSG("44100 Hz, 2048/512: %d beats after 6 s, %d on a kick\n", beats,
            on_kick);
  if (lo < 0 || hi > 1 || beats == 0)
    err++;
  del_fvec(x);

  /* bad parameters fail as for the other methods */
  EXPECT_LOGGED(if (new_aubio_tempo("beatnn", 1024, 0, 30000)) err++);
  EXPECT_LOGGED(if (new_aubio_tempo("beatnn", 1024, 500, 0)) err++);

  aubio_cleanup();
  return err;
}
