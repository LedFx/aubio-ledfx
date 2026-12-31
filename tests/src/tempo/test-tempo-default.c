/* What the band tracker of "default" does that the comb of the other methods
   does not: a new song is followed within 3 s of a cut. And what it must not
   lose: the beats in hops of 46 ms and in a passage 25 dB quieter, on grooves of
   kick, snare and hi-hat over a faint noise, and the tempo of a metronome. */

#include <aubio.h>
#include "utils_tests.h"

/* the usual window for a beat counted as on the hit */
#define BEAT_WINDOW .07
#define MAX_BEATS 200

typedef struct {
  uint_t samplerate, hop_size, win_size;
} setting_t;

static const setting_t ledfx = {30000, 500, 4096};
static const setting_t long_hops = {44100, 2048, 8192};
static const setting_t cd = {44100, 512, 1024};

/* a groove from a time to another: kick on 1 and 3, snare on 2 and 4, hi-hats
   on the eighths; the times of its beats go in beats */
static void add_groove(fvec_t *x, uint_t samplerate, double bpm, double from,
                       double to, double gain, double *beats, uint_t *n) {
  const uint_t len = samplerate / 5;
  const double two_pi = 6.283185307179586;
  uint_t i, k, seed = 3;
  for (k = 0; from + k * 30. / bpm < to - .2; k++) {
    const double start = from + k * 30. / bpm;
    const uint_t at = (uint_t)(start * samplerate + .5);
    double ph = 0.;
    for (i = 0; i < len && at + i < x->length; i++) {
      const double t = (double)i / samplerate, noise = utils_lcg_noise(&seed);
      double s = .1 * noise * exp(-t * 80.);
      ph += two_pi * (50. + 70. * exp(-t * 30.)) / samplerate;
      if (k % 4 == 0)
        s += .6 * sin(ph) * exp(-t * 18.);
      if (k % 4 == 2)
        s += (.25 * noise + .2 * sin(two_pi * 185. * t)) * exp(-t * 22.);
      x->data[at + i] += (smpl_t)(gain * s);
    }
    if (k % 2 == 0 && *n < MAX_BEATS)
      beats[(*n)++] = start;
  }
}

/* The share of the beats from a time to another that is near one of the
   groove's, counted against the more of the two */
static double right(const char_t *method, setting_t s, const fvec_t *x,
                    const double *beats, uint_t n, double from, double to) {
  aubio_tempo_t *t =
      new_aubio_tempo(method, s.win_size, s.hop_size, s.samplerate);
  fvec_t in, *out = new_fvec(1);
  uint_t i, k, hits = 0, found = 0, wanted = 0;
  if (!t || !out)
    return -1.;
  in.length = s.hop_size;
  for (i = 0; (i + 1) * s.hop_size <= x->length; i++) {
    double at;
    in.data = x->data + i * s.hop_size;
    aubio_tempo_do(t, &in, out);
    at = (double)aubio_tempo_get_last_s(t);
    if (out->data[0] == 0 || at < from || at >= to)
      continue;
    found++;
    for (k = 0; k < n; k++)
      if (fabs(at - beats[k]) < BEAT_WINDOW)
        break;
    hits += k < n;
  }
  for (k = 0; k < n; k++)
    wanted += beats[k] >= from && beats[k] < to;
  del_aubio_tempo(t);
  del_fvec(out);
  return (double)hits / (found > wanted ? found : wanted);
}

static int check(const char *what, setting_t s, const fvec_t *x,
                 const double *beats, uint_t n, double from, double to) {
  const double now = right("default", s, x, beats, n, from, to);
  const double comb = right("specflux", s, x, beats, n, from, to);
  PRINT_MSG("%s: %.0f %% of the beats right, %.0f %% with \"specflux\"\n", what,
            100. * now, 100. * comb);
  return now >= .9 ? 0 : 1;
}

static fvec_t *floor_noise(uint_t samplerate, double seconds) {
  fvec_t *x = new_fvec((uint_t)(seconds * samplerate));
  uint_t i, seed = 11;
  for (i = 0; x && i < x->length; i++)
    x->data[i] = (smpl_t)(1e-4 * utils_lcg_noise(&seed));
  return x;
}

/* 12 s of one tempo, then another that starts somewhere else in the beat */
static int test_cut(void) {
  const double bpms[][2] = {
      {128., 92.}, {92., 128.}, {174., 110.}, {100., 140.}};
  uint_t i;
  int err = 0;
  for (i = 0; i < 4; i++) {
    double beats[MAX_BEATS];
    char what[64];
    uint_t n = 0;
    fvec_t *x = floor_noise(ledfx.samplerate, 24.);
    if (!x)
      return 1;
    add_groove(x, ledfx.samplerate, bpms[i][0], 0., 12., 1., beats, &n);
    add_groove(x, ledfx.samplerate, bpms[i][1], 12.2, 24., 1., beats, &n);
    snprintf(what, sizeof(what), "from %.0f to %.0f bpm, 3 s after the cut",
             bpms[i][0], bpms[i][1]);
    err |= check(what, ledfx, x, beats, n, 15., 23.5);
    del_fvec(x);
  }
  return err;
}

static int test_long_hops(void) {
  const double bpms[] = {92., 110., 128., 140.};
  uint_t i;
  int err = 0;
  for (i = 0; i < 4; i++) {
    double beats[MAX_BEATS];
    char what[64];
    uint_t n = 0;
    fvec_t *x = floor_noise(long_hops.samplerate, 20.);
    if (!x)
      return 1;
    add_groove(x, long_hops.samplerate, bpms[i], .3, 20., 1., beats, &n);
    snprintf(what, sizeof(what), "%.0f bpm in hops of 2048", bpms[i]);
    err |= check(what, long_hops, x, beats, n, 6., 19.5);
    del_fvec(x);
  }
  return err;
}

/* 10 s, 10 s of the same 25 dB quieter, and 10 s as before */
static int test_quiet_passage(void) {
  const double bpm = 124., beat = 60. / bpm;
  double beats[MAX_BEATS];
  uint_t n = 0;
  int err;
  fvec_t *x = floor_noise(ledfx.samplerate, 30.);
  if (!x)
    return 1;
  add_groove(x, ledfx.samplerate, bpm, 0., 20. * beat, 1., beats, &n);
  add_groove(x, ledfx.samplerate, bpm, 20. * beat, 40. * beat, .056, beats, &n);
  add_groove(x, ledfx.samplerate, bpm, 40. * beat, 60. * beat, 1., beats, &n);
  err = check("25 dB quieter for 10 s", ledfx, x, beats, n, 5., 28.5);
  del_fvec(x);
  return err;
}

/* Bursts of noise, all alike. In a window of 23 ms they were read at half their
   tempo from 132 bpm on, as all the correlations at that tempo are as high */
static int test_metronome(void) {
  const double bpms[] = {75., 98., 120., 132., 150., 174., 186.};
  const setting_t settings[] = {cd, ledfx};
  uint_t i, j, s, seed = 7;
  int err = 0;
  for (s = 0; s < 2; s++) {
    const setting_t at = settings[s];
    fvec_t *in = new_fvec(at.hop_size), *out = new_fvec(1);
    if (!in || !out)
      return 1;
    for (i = 0; i < sizeof(bpms) / sizeof(bpms[0]); i++) {
      const double period = 60. / bpms[i] * at.samplerate;
      aubio_tempo_t *t =
          new_aubio_tempo("default", at.win_size, at.hop_size, at.samplerate);
      uint_t n = 0;
      if (!t)
        return 1;
      while (n < 14 * at.samplerate) {
        for (j = 0; j < at.hop_size; j++, n++)
          in->data[j] = fmod(n, period) < .009 * at.samplerate
                            ? (smpl_t)(.5 * utils_lcg_noise(&seed))
                            : 0;
        aubio_tempo_do(t, in, out);
      }
      PRINT_MSG("metronome of %.0f bpm at %d/%d: %.2f bpm\n", bpms[i],
                at.samplerate, at.hop_size, (double)aubio_tempo_get_bpm(t));
      if (!(fabs((double)aubio_tempo_get_bpm(t) / bpms[i] - 1.) <= .02))
        err = 1;
      del_aubio_tempo(t);
    }
    del_fvec(in);
    del_fvec(out);
  }
  return err;
}

/* the metronomes above, with a preference so wide that it hardly counts: that is
   none for the slowest tempos, which would read 100 bpm as 50. Not at 92 and 93
   bpm, which are read as 46 for some noises at any width in this window. */
static int test_wide_prior(void) {
  const double bpms[] = {96., 100., 108., 140., 184.};
  const smpl_t widths[] = {(smpl_t)1.5, 2, 4};
  uint_t i, j, w, seed = 7;
  int err = 0;
  fvec_t *in = new_fvec(cd.hop_size), *out = new_fvec(1);
  if (!in || !out)
    return 1;
  for (i = 0; i < 5; i++) {
    for (w = 0; w < 3; w++) {
      const double period = 60. / bpms[i] * cd.samplerate;
      aubio_tempo_t *t =
          new_aubio_tempo("default", cd.win_size, cd.hop_size, cd.samplerate);
      uint_t n = 0;
      if (!t || aubio_tempo_set_prior(t, 120, widths[w]))
        return 1;
      while (n < 14 * cd.samplerate) {
        for (j = 0; j < cd.hop_size; j++, n++)
          in->data[j] = fmod(n, period) < .009 * cd.samplerate
                            ? (smpl_t)(.5 * utils_lcg_noise(&seed))
                            : 0;
        aubio_tempo_do(t, in, out);
      }
      if (!(fabs((double)aubio_tempo_get_bpm(t) / bpms[i] - 1.) <= .02)) {
        PRINT_ERR("%.0f bpm with a width of %.1f: %.2f bpm\n", bpms[i],
                  (double)widths[w], (double)aubio_tempo_get_bpm(t));
        err = 1;
      }
      del_aubio_tempo(t);
    }
  }
  del_fvec(in);
  del_fvec(out);
  return err;
}

/* How far the beats are from the kicks on average: at most 20 ms with any hop.
   They were 36 ms early in hops of 2048, and 11 ms late in hops of 128. */
static int test_latency(void) {
  const setting_t settings[] = {{30000, 500, 4096},
                                {44100, 512, 1024},
                                {44100, 128, 2048},
                                {44100, 2048, 8192}};
  uint_t s, i, k, n, found;
  int err = 0;
  for (s = 0; s < 4; s++) {
    const setting_t at = settings[s];
    double beats[MAX_BEATS], sum = 0.;
    fvec_t in, *out = new_fvec(1), *x = floor_noise(at.samplerate, 24.);
    aubio_tempo_t *t =
        new_aubio_tempo("default", at.win_size, at.hop_size, at.samplerate);
    if (!out || !x || !t)
      return 1;
    n = found = 0;
    add_groove(x, at.samplerate, 112., 0., 24., 1., beats, &n);
    in.length = at.hop_size;
    for (i = 0; (i + 1) * at.hop_size <= x->length; i++) {
      in.data = x->data + i * at.hop_size;
      aubio_tempo_do(t, &in, out);
      if (out->data[0] == 0 || i * at.hop_size < 8 * at.samplerate)
        continue;
      for (k = 0; k < n; k++) {
        const double off = (double)aubio_tempo_get_last_s(t) - beats[k];
        if (fabs(off) < .1) {
          sum += off;
          found++;
        }
      }
    }
    PRINT_MSG("%d/%d: %d beats, %.1f ms from the kicks\n", at.samplerate,
              at.hop_size, found, found ? 1e3 * sum / found : 0.);
    if (found < 20 || fabs(sum / found) > .02)
      err = 1;
    del_aubio_tempo(t);
    del_fvec(out);
    del_fvec(x);
  }
  return err;
}

int main(void) {
  int err = 0;
  err |= test_metronome();
  err |= test_wide_prior();
  err |= test_latency();
  err |= test_cut();
  err |= test_long_hops();
  err |= test_quiet_passage();
  aubio_cleanup();
  return err;
}
