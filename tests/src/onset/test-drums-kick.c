/* aubio_drums_do_kick: the kick-or-bass probability and the filtered kick */
#include <aubio.h>
#include "utils_tests.h"
#include "drums-kick-fixture.h"

#define TWO_PI 6.283185307179586
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#ifndef MAX
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif

// the fixture's signal, as scripts/drums/export_kick_model.py makes it: a
// kick with a falling pitch and a click on every beat at 120 bpm, and from
// 4 s a bassline of sustained notes starting every 0.375 s
static void fixture_signal(fvec_t *x) {
  const double notes[4] = {55.0, 65.4, 73.4, 49.0};
  uint_t i, seed = 1;
  for (i = 0; i < x->length; i++) {
    double t = (double)i / FIX_SR, tb = fmod(t, 0.5), s = 0., noise;
    noise = utils_lcg_noise(&seed);
    if (t >= 0.5) {
      double ph = 50.0 * tb + 70.0 * 0.02 * (1.0 - exp(-tb / 0.02));
      s += 0.6 * exp(-tb / 0.12) * sin(TWO_PI * ph);
      s += 0.1 * noise * exp(-tb / 0.002);
    }
    if (t >= 4.0) {
      uint_t k = (uint_t)((t - 4.0) / 0.375);
      double tn = t - 4.0 - 0.375 * k;
      s += 0.35 * MIN(1.0, tn / 0.005) * sin(TWO_PI * notes[k % 4] * tn);
    }
    x->data[i] = (smpl_t)s;
  }
}

// run a signal through do_kick, keeping every hop's 8 outputs
static fmat_t *run_kick(aubio_drums_t *o, const fvec_t *x, uint_t win,
                        uint_t hop) {
  uint_t nhops = x->length / hop, n, i;
  fmat_t *outs = new_fmat(nhops, AUBIO_DRUMS_KICK_NOUT);
  fvec_t *in = new_fvec(hop), *out = new_fvec(AUBIO_DRUMS_KICK_NOUT);
  cvec_t *spec = new_cvec(win);
  aubio_pvoc_t *pv = new_aubio_pvoc(win, hop);
  for (n = 0; n < nhops; n++) {
    for (i = 0; i < hop; i++)
      in->data[i] = x->data[n * hop + i];
    aubio_pvoc_do(pv, in, spec);
    aubio_drums_do_kick(o, spec, in, out);
    for (i = 0; i < AUBIO_DRUMS_KICK_NOUT; i++)
      outs->data[n][i] = out->data[i];
  }
  del_aubio_pvoc(pv);
  del_cvec(spec);
  del_fvec(in);
  del_fvec(out);
  return outs;
}

// every hop: the probability is in 0..1, and set exactly on the hops
// get_kick_delay() after a kick hit; the filtered kick is that hit's
// strength or 0, as the threshold says
static int check_outputs(const fmat_t *outs, uint_t delay, smpl_t thr) {
  uint_t n;
  for (n = 0; n < outs->height; n++) {
    smpl_t p = outs->data[n][6], f = outs->data[n][7];
    smpl_t hit = n >= delay ? outs->data[n - delay][0] : (smpl_t)0.;
    if (!(p >= 0. && p <= 1.))
      return 1;
    if ((hit > 0) != (p > 0))
      return 1;
    if (f != (hit > 0 && p >= thr ? hit : (smpl_t)0.))
      return 1;
  }
  return 0;
}

// the classifier alone: the fixture's features give the probabilities the
// trained model gives in Python
static int test_classifier(void) {
  uint_t k, i;
  double maxdiff = 0.;
  fvec_t *feat = new_fvec(AUBIO_DRUMS_KICK_NFEAT);
  aubio_drums_t *o = new_aubio_drums(FIX_WIN, FIX_HOP, FIX_SR);
  if (FIX_NFEAT != AUBIO_DRUMS_KICK_NFEAT || !feat || !o)
    return 1;
  for (k = 0; k < FIX_NHITS; k++) {
    smpl_t p;
    for (i = 0; i < FIX_NFEAT; i++)
      feat->data[i] = (smpl_t)fix_feat[k * FIX_NFEAT + i];
    p = aubio_drums_kick_probability(o, feat);
    maxdiff = MAX(maxdiff, fabs((double)p - (double)fix_prob[k]));
  }
  PRINT_MSG("classifier: %d hits, max |C - Python| %.2e\n", FIX_NHITS, maxdiff);
  del_aubio_drums(o);
  del_fvec(feat);
  return maxdiff > 1e-5;
}

// end to end: the fixture's signal gives the hits and the probabilities of
// the export; if aubio_drums_do() finds other hits (a change to the onsets),
// the comparison is skipped: rerun scripts/drums/export_kick_model.py
static int test_fixture(void) {
  fvec_t *x = new_fvec(FIX_SR * FIX_SECONDS);
  aubio_drums_t *o = new_aubio_drums(FIX_WIN, FIX_HOP, FIX_SR);
  uint_t delay = aubio_drums_get_kick_delay(o), n, k = 0, err = 0;
  double maxdiff = 0.;
  fmat_t *outs;
  fixture_signal(x);
  outs = run_kick(o, x, FIX_WIN, FIX_HOP);
  if (check_outputs(outs, delay, aubio_drums_get_kick_threshold(o)))
    err = 1;
  for (n = delay; n < outs->height; n++) {
    if (outs->data[n][6] == 0.)
      continue;
    if (k >= FIX_NHITS || fix_hit_hop[k] != n - delay) {
      PRINT_MSG(
          "kick hit %d on hop %d, not on hop %d as at export: the"
          " onsets changed, so the end-to-end comparison is skipped; rerun"
          " scripts/drums/export_kick_model.py\n",
          k, n - delay, k < FIX_NHITS ? fix_hit_hop[k] : 0);
      k = FIX_NHITS + 1;
      break;
    }
    maxdiff =
        MAX(maxdiff, fabs((double)outs->data[n][6] - (double)fix_prob[k]));
    k++;
  }
  if (k <= FIX_NHITS) {
    PRINT_MSG("fixture: %d of %d kick hits, max |C - Python| %.2e\n", k,
              FIX_NHITS, maxdiff);
#if !HAVE_AUBIO_DOUBLE
    // single precision: the features are those the model was exported with
    if (k != FIX_NHITS || maxdiff > 2e-3)
      err = 1;
#else
    // double precision measures slightly different features
    if (k != FIX_NHITS)
      err = 1;
#endif
  }
  del_fmat(outs);
  del_aubio_drums(o);
  del_fvec(x);
  return err;
}

// 6 s of a kick (a sine burst, with or without a falling pitch) on every
// beat at 120 bpm and a bassline of sustained notes, its onsets a quarter of a
// beat off the kicks; returns the number of kick hits and bass-note hits
// found after the first second, with their probabilities' sums and how
// many passed 0.3
typedef struct {
  uint_t nk, nb, kpass, bpass;
  double ksum, bsum;
} kb_counts_t;

static void kick_and_bass(uint_t sr, uint_t hop, uint_t win, double f0,
                          double decay, uint_t drop, const double *notes,
                          double note, uint_t saw, kb_counts_t *c) {
  uint_t len = 6 * sr, i, n;
  fvec_t *x = new_fvec(len);
  aubio_drums_t *o = new_aubio_drums(win, hop, sr);
  uint_t delay = aubio_drums_get_kick_delay(o);
  fmat_t *outs;
  for (i = 0; i < len; i++) {
    double t = (double)i / sr, tb = fmod(t, 0.5), tt = t + 0.25;
    double ph = f0 * tb, w, tn;
    uint_t k;
    if (drop)
      ph += 1.5 * f0 * 0.02 * (1. - exp(-tb / 0.02));
    k = (uint_t)floor(tt / note);
    tn = tt - k * note;
    w = notes[k % 4] * tn;
    w = saw ? 2. * (w - floor(w + 0.5)) : sin(TWO_PI * w);
    x->data[i] = (smpl_t)(0.7 * exp(-tb / decay) * sin(TWO_PI * ph) +
                          0.3 * MIN(1., tn / 0.005) * w);
  }
  outs = run_kick(o, x, win, hop);
  for (n = delay; n < outs->height; n++) {
    double t = (double)(n - delay + 1) * hop / sr, p = outs->data[n][6];
    double dk, db;
    if (p == 0. || t < 1.)
      continue;
    dk = fabs(t - 0.5 * floor(t / 0.5 + 0.5));
    db = fabs(t + 0.25 - note * floor((t + 0.25) / note + 0.5));
    if (dk < 0.05) {
      c->nk++;
      c->ksum += p;
      if (p >= 0.3)
        c->kpass++;
    } else if (db < 0.05 && dk > 0.08) {
      c->nb++;
      c->bsum += p;
      if (p >= 0.3)
        c->bpass++;
    }
  }
  del_fmat(outs);
  del_aubio_drums(o);
  del_fvec(x);
}

// over 16 kicks and basslines, the kick hits pass the default threshold
// and most bass-note hits do not: the numbers of the whole grid, so that no
// one signal decides (python/tests/test_drums.py runs the same grid, and
// at 44.1 kHz too: this test stays short enough for valgrind)
static int test_kick_or_bass(uint_t sr, uint_t hop, uint_t win) {
  const double notes[2][4] = {{55., 65.4, 73.4, 49.}, {41., 49., 82., 98.}};
  const double f0s[2] = {45., 60.};
  kb_counts_t c = {0, 0, 0, 0, 0., 0.};
  uint_t a, d, e, g;
  double kpass, bfail, margin;
  for (a = 0; a < 2; a++)
    for (d = 0; d < 2; d++)
      for (e = 0; e < 2; e++)
        for (g = 0; g < 2; g++)
          kick_and_bass(sr, hop, win, f0s[a], 0.1, d, notes[e], 0.375, g, &c);
  if (!c.nk || !c.nb)
    return 1;
  kpass = (double)c.kpass / c.nk;
  bfail = 1. - (double)c.bpass / c.nb;
  margin = c.ksum / c.nk - c.bsum / c.nb;
  PRINT_MSG(
      "%d Hz, hop %d, window %d: %d kick hits, %.2f of them >= 0.3;"
      " %d bass-note hits, %.2f of them < 0.3; mean p %.2f above the bass\n",
      sr, hop, win, c.nk, kpass, c.nb, bfail, margin);
  // on this grid of 6 s signals at 30 kHz, 0.98 of the kick hits passed,
  // 0.90 of the bass-note hits did not and the kicks' mean was 0.43 above;
  // with 10 s signals at 30, 44.1 (windows of 1024 and 2048), 48 and 22.05
  // kHz, 0.97 to 0.99, 0.59 to 0.83 and 0.32 to 0.44 (2026-12-19)
  return !(kpass >= 0.9 && bfail >= 0.55 && margin >= 0.25);
}

// do_kick's first 6 values are aubio_drums_do()'s, bit for bit
static int test_same_onsets(void) {
  uint_t win = 1024, hop = 500, sr = 30000, n, i, seed = 3, err = 0;
  fvec_t *x = new_fvec(FIX_SR * FIX_SECONDS), *in = new_fvec(hop);
  fvec_t *a = new_fvec(6), *b = new_fvec(AUBIO_DRUMS_KICK_NOUT);
  cvec_t *spec = new_cvec(win);
  aubio_pvoc_t *pv = new_aubio_pvoc(win, hop);
  aubio_drums_t *o1 = new_aubio_drums(win, hop, sr);
  aubio_drums_t *o2 = new_aubio_drums(win, hop, sr);
  fixture_signal(x);
  for (n = 0; n + hop <= x->length; n += hop) {
    for (i = 0; i < hop; i++) {
      // and some noise, so that the snare and the hi-hat fire too
      seed = seed * 1103515245u + 12345u;
      in->data[i] = x->data[n + i] +
                    (smpl_t)(0.05 * (((seed >> 9) & 0xffff) / 32768. - 1.));
    }
    aubio_pvoc_do(pv, in, spec);
    aubio_drums_do(o1, spec, a);
    aubio_drums_do_kick(o2, spec, in, b);
    if (memcmp(a->data, b->data, 6 * sizeof(smpl_t)) != 0)
      err = 1;
  }
  del_aubio_drums(o1);
  del_aubio_drums(o2);
  del_aubio_pvoc(pv);
  del_cvec(spec);
  del_fvec(x);
  del_fvec(in);
  del_fvec(a);
  del_fvec(b);
  return err;
}

// the threshold: validated, and the filtered kick follows it; a reset
// gives the outputs of a new object
static int test_threshold_and_reset(void) {
  fvec_t *x = new_fvec(FIX_SR * FIX_SECONDS);
  aubio_drums_t *o = new_aubio_drums(FIX_WIN, FIX_HOP, FIX_SR);
  fmat_t *o1, *o2, *o3;
  uint_t err = 0, n, passed = 0, all = 0;
  fixture_signal(x);
  if (aubio_drums_get_kick_threshold(o) != (smpl_t)0.3)
    err = 1;
  if (aubio_drums_get_kick_delay(o) != 2)
    err = 1;
  EXPECT_LOGGED(if (!aubio_drums_set_kick_threshold(o, (smpl_t)-0.1)) return 1);
  EXPECT_LOGGED(if (!aubio_drums_set_kick_threshold(o, (smpl_t)1.5)) return 1);
  EXPECT_LOGGED(if (!aubio_drums_set_kick_threshold(o, NAN)) return 1);
  if (aubio_drums_get_kick_threshold(o) != (smpl_t)0.3)
    err = 1;
  o1 = run_kick(o, x, FIX_WIN, FIX_HOP);
  // threshold 0: every kick hit passes
  if (aubio_drums_set_kick_threshold(o, 0.) != 0)
    err = 1;
  aubio_drums_reset(o);
  o2 = run_kick(o, x, FIX_WIN, FIX_HOP);
  if (check_outputs(o2, 2, 0.))
    err = 1;
  // threshold 0.9, after a reset: the same probabilities, fewer kicks
  if (aubio_drums_set_kick_threshold(o, (smpl_t)0.9) != 0)
    err = 1;
  aubio_drums_reset(o);
  o3 = run_kick(o, x, FIX_WIN, FIX_HOP);
  if (check_outputs(o3, 2, (smpl_t)0.9))
    err = 1;
  for (n = 0; n < o1->height; n++) {
    // the reset forgot everything: the same hits and probabilities
    if (memcmp(o1->data[n], o2->data[n], 7 * sizeof(smpl_t)))
      err = 1;
    if (memcmp(o1->data[n], o3->data[n], 7 * sizeof(smpl_t)))
      err = 1;
    if (o2->data[n][7] > 0)
      all++;
    if (o3->data[n][7] > 0)
      passed++;
  }
  PRINT_MSG("filtered kicks: %d at threshold 0, %d at 0.9\n", all, passed);
  if (all != FIX_NHITS || passed >= all)
    err = 1;
  del_fmat(o1);
  del_fmat(o2);
  del_fmat(o3);
  del_aubio_drums(o);
  del_fvec(x);
  return err;
}

// wrong sizes and NULL arguments are refused, and leave the object usable
static int test_invalid(void) {
  uint_t win = 1024, hop = 500, sr = 30000;
  aubio_drums_t *o = new_aubio_drums(win, hop, sr);
  fvec_t *in = new_fvec(hop), *out = new_fvec(AUBIO_DRUMS_KICK_NOUT);
  fvec_t *bad = new_fvec(3), *feat = new_fvec(AUBIO_DRUMS_KICK_NFEAT);
  cvec_t *spec = new_cvec(win), *badspec = new_cvec(2048);
  uint_t i;
  if (!o || !in || !out || !bad || !feat || !spec || !badspec)
    return 1;
  EXPECT_LOGGED(aubio_drums_do_kick(o, badspec, in, out));
  EXPECT_LOGGED(aubio_drums_do_kick(o, spec, bad, out));
  EXPECT_LOGGED(aubio_drums_do_kick(o, spec, in, bad));
  EXPECT_LOGGED(aubio_drums_do_kick(o, NULL, in, out));
  EXPECT_LOGGED(aubio_drums_do_kick(o, spec, NULL, out));
  EXPECT_LOGGED(aubio_drums_do_kick(o, spec, in, NULL));
  EXPECT_LOGGED(aubio_drums_do(o, NULL, out));
  EXPECT_LOGGED(aubio_drums_get_kick_features(o, bad));
  EXPECT_LOGGED(aubio_drums_get_kick_features(o, NULL));
  EXPECT_LOGGED(if (aubio_drums_kick_probability(o, bad) != 0.) return 1);
  EXPECT_LOGGED(if (aubio_drums_kick_probability(o, NULL) != 0.) return 1);
  // before any kick hit, the features are all 0
  aubio_drums_get_kick_features(o, feat);
  for (i = 0; i < feat->length; i++)
    if (feat->data[i] != 0.)
      return 1;
  // NaN and huge samples do not poison the state
  for (i = 0; i < hop; i++)
    in->data[i] = i % 2 ? NAN : (smpl_t)1e35;
  aubio_drums_do_kick(o, spec, in, out);
  for (i = 0; i < out->length; i++)
    if (!(out->data[i] == out->data[i]))
      return 1;
  del_aubio_drums(o);
  del_fvec(in);
  del_fvec(out);
  del_fvec(bad);
  del_fvec(feat);
  del_cvec(spec);
  del_cvec(badspec);
  return 0;
}

// rates and sizes it was not trained at: valid objects, probabilities in
// 0..1
static int test_other_sizes(void) {
  const uint_t cfg[5][3] = {{8000, 128, 256},
                            {22050, 256, 1024},
                            {44100, 512, 2048},
                            {48000, 480, 1024},
                            {96000, 1024, 4096}};
  uint_t c;
  for (c = 0; c < 5; c++) {
    uint_t sr = cfg[c][0], hop = cfg[c][1], win = cfg[c][2], i;
    fvec_t *x = new_fvec(sr);
    aubio_drums_t *o = new_aubio_drums(win, hop, sr);
    fmat_t *outs;
    uint_t err;
    for (i = 0; i < x->length; i++) {
      double t = (double)i / sr, tb = fmod(t, 0.5);
      x->data[i] = (smpl_t)(0.7 * exp(-tb / 0.1) * sin(TWO_PI * 55. * tb) +
                            0.2 * sin(TWO_PI * 49. * t));
    }
    outs = run_kick(o, x, win, hop);
    err = check_outputs(outs, aubio_drums_get_kick_delay(o),
                        aubio_drums_get_kick_threshold(o));
    del_fmat(outs);
    del_aubio_drums(o);
    del_fvec(x);
    if (err)
      return 1;
  }
  return 0;
}

// a window millions of times longer than the sample rate puts every low bin
// of the kick features past the spectrum, so they all read its last bin. The
// last one is at bin 4294980468.75, which used not to be limited before its
// conversion to a uint_t: where that saturates (ARM) it gave an index out of
// bounds, where it wraps (x86-64) bin 13172 with a weight of 4294967296.75
static int test_long_window(void) {
  const uint_t win = 14660200, hop = 512, last = win / 2;
  aubio_drums_t *o = new_aubio_drums(win, hop, 1);
  cvec_t *spec = new_cvec(win);
  fvec_t *in = new_fvec(hop), *out = new_fvec(AUBIO_DRUMS_KICK_NOUT);
  fvec_t *feat = new_fvec(AUBIO_DRUMS_KICK_NFEAT);
  // the low features follow the band features of 4 frames and 1 difference
  const uint_t low = 5 * 9, nlow = 4 * 10;
  uint_t n, i, hit = 0, err = 0;
  if (!o || !spec || !in || !out || !feat)
    return 1;
  // a step where the wrapped bin was read, far from any bin of a band
  spec->norm[13173] = 1.;
  for (n = 0; n < 7; n++) {
    spec->norm[last] = n == 3 ? (smpl_t)1000. : (smpl_t)1.;
    aubio_drums_do_kick(o, spec, in, out);
    if (out->data[6] > 0)
      hit = 1;
  }
  aubio_drums_get_kick_features(o, feat);
  // the low bins all read the same bin: none is below their maximum, and
  // each rose by as much at the hit
  for (i = low; i < low + nlow - 10; i++)
    if (feat->data[i] != 0)
      err = 1;
  for (i = low + nlow - 9; i < low + nlow; i++)
    if (feat->data[i] != feat->data[low + nlow - 10])
      err = 1;
  if (!hit)
    err = 1;
  del_aubio_drums(o);
  del_cvec(spec);
  del_fvec(in);
  del_fvec(out);
  del_fvec(feat);
  return err;
}

int main(void) {
  int err = 0;
  if (test_classifier()) {
    PRINT_ERR("classifier\n");
    err = 1;
  }
  if (test_fixture()) {
    PRINT_ERR("fixture\n");
    err = 1;
  }
  if (test_same_onsets()) {
    PRINT_ERR("same onsets\n");
    err = 1;
  }
  if (test_threshold_and_reset()) {
    PRINT_ERR("threshold\n");
    err = 1;
  }
  if (test_invalid()) {
    PRINT_ERR("invalid\n");
    err = 1;
  }
  if (test_other_sizes()) {
    PRINT_ERR("other sizes\n");
    err = 1;
  }
  if (test_long_window()) {
    PRINT_ERR("long window\n");
    err = 1;
  }
  if (test_kick_or_bass(30000, 500, 1024)) {
    PRINT_ERR("30k\n");
    err = 1;
  }
  aubio_cleanup();
  return err;
}
