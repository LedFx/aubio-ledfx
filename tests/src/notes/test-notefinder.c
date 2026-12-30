/* aubio_notefinder_t: the pitch classes of chords, with both front ends,
   the notes held from hop to hop, silence, and the parameters */
#include <aubio.h>
#include "utils_tests.h"

#define WIN 4096
#define HOP 500
#define SR 30000

// a chord of harmonic notes (MIDI numbers), and a little noise
static void chord(fvec_t *in, uint_t start, const int *midis, uint_t n,
                  smpl_t noise) {
  uint_t i, j, k;
  for (i = 0; i < in->length; i++) {
    double t = (double)(start + i) / SR, s = 0.;
    for (j = 0; j < n; j++) {
      double f = 440. * pow(2., (midis[j] - 69.) / 12.);
      for (k = 1; k <= 4; k++)
        s += .15 / k * sin(2. * M_PI * k * f * t);
    }
    in->data[i] = (smpl_t)(s + noise * ((double)rand() / RAND_MAX - .5));
  }
}

// run a chord for 2 s, then 2 s of silence; check the classes found in the
// last half second of the chord, that the notes kept their ids, and that
// the silence ends them
static int check_chord(const char_t *frontend, const int *midis, uint_t n) {
  aubio_notefinder_t *o = new_aubio_notefinder(WIN, SR);
  aubio_pvoc_t *pv = new_aubio_pvoc(WIN, HOP);
  fvec_t *in = new_fvec(HOP), *out = new_fvec(12),
         *ids = new_fvec(AUBIO_NOTEFINDER_MAXNOTES);
  cvec_t *spec = new_cvec(WIN);
  smpl_t sum[12] = {0}, first_ids[AUBIO_NOTEFINDER_MAXNOTES];
  uint_t h, c, j, hops = 2 * SR / HOP, err = 0, want[12] = {0};
  if (!o || !pv || !in || !out || !ids || !spec)
    return 1;
  if (aubio_notefinder_set_frontend(o, frontend))
    return 1;
  for (j = 0; j < n; j++)
    want[midis[j] % 12] = 1;
  for (h = 0; h < hops; h++) {
    chord(in, h * HOP, midis, n, (smpl_t)1e-3);
    aubio_pvoc_do(pv, in, spec);
    aubio_notefinder_do(o, spec, out);
    if (h == hops / 2) {
      aubio_notefinder_get_ids(o, ids);
      for (j = 0; j < AUBIO_NOTEFINDER_MAXNOTES; j++)
        first_ids[j] = ids->data[j];
    }
    if (h >= hops * 3 / 4)
      for (c = 0; c < 12; c++)
        sum[c] += out->data[c];
  }
  aubio_notefinder_get_ids(o, ids);
  for (j = 0; j < AUBIO_NOTEFINDER_MAXNOTES; j++) {
    if (ids->data[j] != first_ids[j]) {
      PRINT_ERR("%s: note %u changed id from %.0f to %.0f\n", frontend, j,
                first_ids[j], ids->data[j]);
      err = 1;
    }
  }
  for (c = 0; c < 12; c++) {
    uint_t on = sum[c] > (hops / 4) * .2;
    if (on != want[c]) {
      PRINT_ERR("%s: class %u has %.2f, expected %s\n", frontend, c,
                sum[c] / (hops / 4), want[c] ? "a note" : "none");
      err = 1;
    }
  }
  if (aubio_notefinder_get_count(o) < n) {
    PRINT_ERR("%s: %u notes for a chord of %u\n", frontend,
              aubio_notefinder_get_count(o), n);
    err = 1;
  }
  fvec_zeros(in);
  for (h = 0; h < hops; h++) {
    aubio_pvoc_do(pv, in, spec);
    aubio_notefinder_do(o, spec, out);
  }
  for (c = 0; c < 12; c++)
    if (out->data[c] != 0)
      err = 1;
  if (aubio_notefinder_get_count(o) != 0 || err) {
    PRINT_ERR("%s: notes left after 2 s of silence\n", frontend);
    err = 1;
  }
  if (aubio_notefinder_get_level(o) != -200.) {
    PRINT_ERR("%s: level %f in silence\n", frontend,
              aubio_notefinder_get_level(o));
    err = 1;
  }
  del_aubio_notefinder(o);
  del_aubio_pvoc(pv);
  del_fvec(in);
  del_fvec(out);
  del_fvec(ids);
  del_cvec(spec);
  return err;
}

// a chord, half a second of blocks that are silent, not finite or huge, and
// the chord again: the note finder must end the notes, then find them again
static int check_recovery(const char_t *frontend, smpl_t bad) {
  const int midis[3] = {57, 61, 64};
  aubio_notefinder_t *o = new_aubio_notefinder(WIN, SR);
  aubio_pvoc_t *pv = new_aubio_pvoc(WIN, HOP);
  fvec_t *in = new_fvec(HOP), *out = new_fvec(12);
  cvec_t *spec = new_cvec(WIN);
  uint_t h, c, err = 0;
  if (!o || !pv || !in || !out || !spec)
    return 1;
  if (aubio_notefinder_set_frontend(o, frontend))
    return 1;
  for (h = 0; h < 210; h++) {
    if (h >= 60 && h < 90)
      fvec_set_all(in, bad);
    else
      chord(in, h * HOP, midis, 3, (smpl_t)1e-3);
    aubio_pvoc_do(pv, in, spec);
    aubio_notefinder_do(o, spec, out);
    for (c = 0; c < 12; c++)
      if (!isfinite(out->data[c]))
        err = 1;
    if (h == 89 && aubio_notefinder_get_count(o) != 0)
      err = 1;
  }
  for (c = 0; c < 12; c++)
    if ((out->data[c] > .2) != (c == 9 || c == 1 || c == 4))
      err = 1;
  if (err)
    PRINT_ERR("%s: no recovery from blocks of %f\n", frontend, bad);
  del_aubio_notefinder(o);
  del_aubio_pvoc(pv);
  del_fvec(in);
  del_fvec(out);
  del_cvec(spec);
  return err;
}

// given activations decide the classes, whatever the spectrum
static int check_activations(void) {
  aubio_notefinder_t *o = new_aubio_notefinder(WIN, SR);
  cvec_t *spec = new_cvec(WIN);
  fvec_t *act = new_fvec(12), *out = new_fvec(12);
  uint_t h, c, err = 0;
  if (!o || !spec || !act || !out)
    return 1;
  for (c = 0; c < spec->length; c++)
    spec->norm[c] = 1.;
  act->data[2] = act->data[7] = (smpl_t).9;
  for (h = 0; h < 20; h++)
    aubio_notefinder_do_activations(o, spec, act, out);
  for (c = 0; c < 12; c++) {
    if ((out->data[c] > 0) != (c == 2 || c == 7)) {
      PRINT_ERR("activations: class %u gave %f\n", c, out->data[c]);
      err = 1;
    }
  }
  del_aubio_notefinder(o);
  del_cvec(spec);
  del_fvec(act);
  del_fvec(out);
  return err;
}

// a range above the last band folds that band, so a loud low C isn't in it,
// whether the range or the tuning is set first
static int check_range_above_bands(void) {
  const struct {
    smpl_t fmin, fmax, tuning;
  } cases[] = {{4100, 4200, 440}, {3700, 3800, 400}, {4190, 4200, 400}};
  cvec_t *spec = new_cvec(WIN);
  fvec_t *out = new_fvec(12), *folded = new_fvec(AUBIO_NOTEFINDER_BPO);
  uint_t i, j, order, err = 0;
  if (!spec || !out || !folded)
    return 1;
  // the FFT bins on both sides of C1, 32.7 Hz
  spec->norm[4] = spec->norm[5] = 1000.;
  for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
    for (order = 0; order < 2; order++) {
      aubio_notefinder_t *o = new_aubio_notefinder(WIN, SR);
      if (!o || aubio_notefinder_set_frontend(o, "dsp") ||
          (order && aubio_notefinder_set_tuning(o, cases[i].tuning)) ||
          aubio_notefinder_set_range(o, cases[i].fmin, cases[i].fmax) ||
          (!order && aubio_notefinder_set_tuning(o, cases[i].tuning)))
        return 1;
      aubio_notefinder_do(o, spec, out);
      aubio_notefinder_get_folded(o, folded);
      for (j = 0; j < AUBIO_NOTEFINDER_BPO; j++) {
        if (folded->data[j] != 0) {
          PRINT_ERR("range %.0f to %.0f Hz, tuning %.0f Hz: folded band %u has"
                    " %f from a sound at 33 Hz\n",
                    cases[i].fmin, cases[i].fmax, cases[i].tuning, j,
                    folded->data[j]);
          err = 1;
        }
      }
      if (aubio_notefinder_get_count(o) != 0)
        err = 1;
      del_aubio_notefinder(o);
    }
  }
  del_cvec(spec);
  del_fvec(out);
  del_fvec(folded);
  return err;
}

static int check_parameters(void) {
  aubio_notefinder_t *o = new_aubio_notefinder(WIN, SR);
  smpl_t nn_threshold;
  int err = 0;
  if (!o)
    return 1;
  if (strcmp(aubio_notefinder_get_frontend(o), "nn") != 0)
    err = 1;
  nn_threshold = aubio_notefinder_get_threshold(o);
  if (aubio_notefinder_set_frontend(o, "dsp") != 0 ||
      aubio_notefinder_get_threshold(o) == nn_threshold)
    err = 1;
  if (aubio_notefinder_set_frontend(o, "cnn") == 0 ||
      strcmp(aubio_notefinder_get_frontend(o), "dsp") != 0)
    err = 1;
  EXPECT_LOGGED(if (aubio_notefinder_set_frontend(o, NULL) == 0) err = 1);
  if (strcmp(aubio_notefinder_get_frontend(o), "dsp") != 0)
    err = 1;
  if (aubio_notefinder_set_threshold(o, 1.5) == 0 ||
      aubio_notefinder_set_attack(o, 0.) == 0 ||
      aubio_notefinder_set_contrast(o, .5) == 0 ||
      aubio_notefinder_set_range(o, 500., 400.) == 0 ||
      aubio_notefinder_set_range(o, 80., 20000.) == 0 ||
      aubio_notefinder_set_tuning(o, 100.) == 0)
    err = 1;
  // the limits themselves are allowed, also those that smpl_t rounds up
  if (aubio_notefinder_set_smoothing(o, (smpl_t)0.99) != 0 ||
      aubio_notefinder_set_jump(o, (smpl_t)0.1) != 0 ||
      aubio_notefinder_set_jump(o, 3.) != 0 ||
      aubio_notefinder_set_exponent(o, .25) != 0 ||
      aubio_notefinder_set_silence(o, -150.) != 0) {
    PRINT_ERR("notefinder: a documented limit was refused\n");
    err = 1;
  }
  EXPECT_LOGGED(if (aubio_notefinder_set_smoothing(o, (smpl_t).9901) == 0) err =
                    1);
  if (aubio_notefinder_set_range(o, 80., 1000.) != 0 ||
      aubio_notefinder_get_fmin(o) != 80. ||
      aubio_notefinder_get_fmax(o) != 1000.)
    err = 1;
  if (new_aubio_notefinder(1, SR) != NULL ||
      new_aubio_notefinder(WIN, 0) != NULL)
    err = 1;
  // a window of half a year: the bins of a band do not fit a uint_t before
  // they are limited, which a sanitizer (float-cast-overflow) reports
  {
    aubio_notefinder_t *slow = new_aubio_notefinder(1u << 24, 1);
    if (!slow)
      err = 1;
    del_aubio_notefinder(slow);
  }
  if (err)
    PRINT_ERR("parameters\n");
  del_aubio_notefinder(o);
  return err;
}

int main(void) {
  const int a_major[3] = {57, 61, 64}, d_minor7[4] = {50, 53, 57, 60};
  const smpl_t bad[5] = {0, NAN, INFINITY, -INFINITY, (smpl_t)1e30};
  uint_t i;
  int err = 0;
  srand(1);
  err |= check_chord("dsp", a_major, 3);
  err |= check_chord("nn", a_major, 3);
  err |= check_chord("dsp", d_minor7, 4);
  err |= check_chord("nn", d_minor7, 4);
  for (i = 0; i < 5; i++) {
    err |= check_recovery("dsp", bad[i]);
    err |= check_recovery("nn", bad[i]);
  }
  err |= check_activations();
  err |= check_range_above_bands();
  err |= check_parameters();
  if (!err)
    PRINT_MSG("notefinder: all checks passed\n");
  return err;
}
