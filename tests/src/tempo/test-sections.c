/* aubio_sections_t: song sections from aubio's live beats */
#include <aubio.h>
#include "utils_tests.h"
#include "src/tempo/sections-fixture.h"

// the synthetic signal of the parity fixture (scripts/sections/
// export_model.py, fixture_signal): kick and off-beat hats for 8 s, a pad
// alone for 8 s, then kick, bass and hats louder
static void fixture_signal(fvec_t *x) {
  const double two_pi = 6.283185307179586, beat = 60. / FIX_BPM;
  uint_t i, seed = 1;
  for (i = 0; i < x->length; i++) {
    double t = (double)i / FIX_SR, tb = fmod(t, beat);
    double th = fmod(t + beat / 2, beat), noise, s = 0.;
    noise = utils_lcg_noise(&seed);
    if (t < 8 || t >= 16) {
      double g = t < 8 ? 1. : 1.6;
      s += g * 0.5 * exp(-tb / 0.05) * sin(two_pi * 55. * tb);
      s += g * 0.08 * noise * exp(-th / 0.015);
    }
    if (t >= 8) {
      double g = t < 16 ? 0.15 : 0.1;
      s += g * (sin(two_pi * 220. * t) + sin(two_pi * 277.2 * t) +
                sin(two_pi * 329.6 * t));
    }
    if (t >= 16)
      s += 0.2 * sin(two_pi * 55. * t) * (1. - exp(-tb / 0.1));
    x->data[i] = (smpl_t)s;
  }
}

// the outputs are valid: probabilities in [0, 1] summing to 1, an
// intensity in [0, 1], flags of 0 or 1, a riser in [0, 1]
static int check_out(const fvec_t *out) {
  smpl_t sum = 0.;
  uint_t i;
  for (i = 0; i < 4; i++) {
    if (!(out->data[i] >= 0. && out->data[i] <= 1.))
      return 1;
    sum += out->data[i];
  }
  if (!(fabs((double)sum - 1.) < 1e-5))
    return 1;
  if (!(out->data[4] >= 0. && out->data[4] <= 1.))
    return 1;
  if (out->data[5] != 0. && out->data[5] != 1.)
    return 1;
  if (out->data[6] != 0. && out->data[6] != 1.)
    return 1;
  if (!(out->data[7] >= 0. && out->data[7] <= 1.))
    return 1;
  return 0;
}

// run x through a new tempo and sections; outputs of each hop in outs
// (hops x AUBIO_SECTIONS_NOUT) and the hops of the beats analysed in beats;
// returns non-zero on an invalid output
static int run(const fvec_t *x, aubio_sections_t *s, fmat_t *outs,
               fvec_t *beats) {
  uint_t hop = FIX_HOP, n, i, err = 0, nbeats = aubio_sections_get_beats(s);
  aubio_tempo_t *t = new_aubio_tempo("specflux", 4096, hop, FIX_SR);
  fvec_t *in = new_fvec(hop), *tout = new_fvec(1);
  fvec_t *out = new_fvec(AUBIO_SECTIONS_NOUT);
  for (n = 0; (n + 1) * hop <= x->length; n++) {
    for (i = 0; i < hop; i++)
      in->data[i] = x->data[n * hop + i];
    aubio_tempo_do(t, in, tout);
    aubio_sections_do(s, in, t, out);
    if (check_out(out))
      err = 1;
    if (outs)
      for (i = 0; i < AUBIO_SECTIONS_NOUT; i++)
        outs->data[n][i] = out->data[i];
    if (beats)
      beats->data[n] = aubio_sections_get_beats(s) != nbeats;
    nbeats = aubio_sections_get_beats(s);
  }
  del_aubio_tempo(t);
  del_fvec(in);
  del_fvec(tout);
  del_fvec(out);
  return err;
}

// the classifier alone: the fixture's features give the outputs the trained
// model gives in Python, whatever the beat tracker does
static int test_classifier(void) {
  uint_t k, i, err = 0;
  double maxdiff = 0.;
  fvec_t *feat = new_fvec(AUBIO_SECTIONS_NFEAT);
  fvec_t *out = new_fvec(AUBIO_SECTIONS_NOUT);
  aubio_sections_t *s = new_aubio_sections(1024, FIX_HOP, FIX_SR);
  if (FIX_NFEAT != AUBIO_SECTIONS_NFEAT || FIX_NOUT != AUBIO_SECTIONS_NOUT)
    return 1;
  for (k = 0; k < FIX_NFEAT_BEATS; k++) {
    for (i = 0; i < FIX_NFEAT; i++)
      feat->data[i] = (smpl_t)fix_feat[k * FIX_NFEAT + i];
    aubio_sections_do_features(s, feat, out);
    if (check_out(out))
      err = 1;
    for (i = 0; i < FIX_NOUT; i++) {
      double d = fabs((double)out->data[i] - (double)fix_out[k * FIX_NOUT + i]);
      if (d > maxdiff)
        maxdiff = d;
    }
  }
  PRINT_MSG("classifier: %d beats, max |C - Python| %.2e\n", FIX_NFEAT_BEATS,
            maxdiff);
  if (maxdiff > 1e-4)
    err = 1;
  del_aubio_sections(s);
  del_fvec(feat);
  del_fvec(out);
  return err;
}

// end to end: the C build gives what the trained model gives in Python, as
// long as the beat tracker still finds the beats it found at export; when
// it does not (a change to aubio_tempo_t), the comparison is skipped:
// rerun scripts/sections/export_model.py
static int test_fixture(void) {
  uint_t nhops = FIX_SR * FIX_SECONDS / FIX_HOP, n, i, k = 0, err = 0;
  uint_t skipped = 0;
  fvec_t *x = new_fvec(FIX_SR * FIX_SECONDS), *beats = new_fvec(nhops);
  fmat_t *outs = new_fmat(nhops, AUBIO_SECTIONS_NOUT);
  aubio_sections_t *s = new_aubio_sections(1024, FIX_HOP, FIX_SR);
  double maxdiff = 0.;
  fixture_signal(x);
  if (run(x, s, outs, beats))
    err = 1;
  for (n = 0; n < nhops; n++) {
    if (beats->data[n] == 0.)
      continue;
    if (k >= FIX_NBEATS || fix_beat_hop[k] != n) {
      PRINT_MSG("beat %d on hop %d, not on hop %d as at export: the beat"
                " tracker changed, so the end-to-end comparison is skipped;"
                " rerun scripts/sections/export_model.py\n",
                k, n, k < FIX_NBEATS ? fix_beat_hop[k] : 0);
      skipped = 1;
      break;
    }
    for (i = 0; i < FIX_NOUT; i++) {
      double d =
          fabs((double)outs->data[n][i] - (double)fix_out[k * FIX_NOUT + i]);
      if (d > maxdiff)
        maxdiff = d;
    }
    k++;
  }
  if (!skipped) {
    PRINT_MSG("fixture: %d of %d beats, max |C - Python| %.2e\n", k, FIX_NBEATS,
              maxdiff);
#if !HAVE_AUBIO_DOUBLE
    // single precision: the features are those the model was exported with
    if (k != FIX_NBEATS || maxdiff > 2e-3)
      err = 1;
#else
    // double precision measures slightly different features
    if (k < FIX_NBEATS - 2)
      err = 1;
#endif
  }
  del_aubio_sections(s);
  del_fvec(x);
  del_fvec(beats);
  del_fmat(outs);
  return err;
}

// the tempo object gives the same beats, tempo and phase with sections
// reading it as without
static int test_tempo_untouched(void) {
  uint_t hop = FIX_HOP, n, i, err = 0;
  fvec_t *x = new_fvec(FIX_SR * FIX_SECONDS), *in = new_fvec(hop);
  fvec_t *oa = new_fvec(1), *ob = new_fvec(1);
  fvec_t *out = new_fvec(AUBIO_SECTIONS_NOUT);
  aubio_tempo_t *a = new_aubio_tempo("specflux", 4096, hop, FIX_SR);
  aubio_tempo_t *b = new_aubio_tempo("specflux", 4096, hop, FIX_SR);
  aubio_sections_t *s = new_aubio_sections(1024, hop, FIX_SR);
  fixture_signal(x);
  for (n = 0; (n + 1) * hop <= x->length; n++) {
    for (i = 0; i < hop; i++)
      in->data[i] = x->data[n * hop + i];
    aubio_tempo_do(a, in, oa);
    aubio_tempo_do(b, in, ob);
    aubio_sections_do(s, in, b, out);
    if (oa->data[0] != ob->data[0] ||
        aubio_tempo_get_bpm(a) != aubio_tempo_get_bpm(b) ||
        aubio_tempo_get_phase(a) != aubio_tempo_get_phase(b) ||
        aubio_tempo_get_last(a) != aubio_tempo_get_last(b) ||
        aubio_tempo_get_confidence(a) != aubio_tempo_get_confidence(b) ||
        aubio_tempo_get_bar_beat(a) != aubio_tempo_get_bar_beat(b)) {
      PRINT_MSG("tempo differs on hop %d\n", n);
      err = 1;
      break;
    }
  }
  if (aubio_sections_get_beats(s) < 20)
    err = 1;
  del_aubio_tempo(a);
  del_aubio_tempo(b);
  del_aubio_sections(s);
  del_fvec(x);
  del_fvec(in);
  del_fvec(oa);
  del_fvec(ob);
  del_fvec(out);
  return err;
}

// only a beat of the tempo object is a beat: not a change of its delay or of its
// phase advance, nor a new tempo object. a and b hear the same, and on hops
// without a beat, b's tempo object
enum {
  CHANGE_DELAY,   // reports the times another delay later or earlier
  CHANGE_ADVANCE, // has an advance while it is read
  // is replaced every 10 s, in both: by a new one, then by one that has run from
  // the start and has reported more beats
  CHANGE_OBJECT,
  CHANGE_REFUSED, // refuses a short block, in both, after every other beat
  N_CHANGES
};

static int test_changes_are_no_beats(uint_t change) {
  const sint_t delays[3] = {-1000000, 500, 0};
  uint_t hop = FIX_HOP, n, i, changes = 0, false_beats = 0, differ = 0;
  uint_t beats, err;
  fvec_t *x = new_fvec(FIX_SR * FIX_SECONDS), *in = new_fvec(hop);
  fvec_t *beat = new_fvec(1), *same = new_fvec(1);
  fvec_t *too_short = new_fvec(hop - 1);
  fvec_t *oa = new_fvec(AUBIO_SECTIONS_NOUT);
  fvec_t *ob = new_fvec(AUBIO_SECTIONS_NOUT);
  aubio_tempo_t *ta = new_aubio_tempo("specflux", 4096, hop, FIX_SR);
  aubio_tempo_t *tb = new_aubio_tempo("specflux", 4096, hop, FIX_SR);
  aubio_tempo_t *sa = new_aubio_tempo("specflux", 4096, hop, FIX_SR);
  aubio_tempo_t *sb = new_aubio_tempo("specflux", 4096, hop, FIX_SR);
  aubio_sections_t *a = new_aubio_sections(1024, hop, FIX_SR);
  aubio_sections_t *b = new_aubio_sections(1024, hop, FIX_SR);
  if (!x || !in || !beat || !same || !too_short || !oa || !ob || !ta || !tb ||
      !sa || !sb || !a || !b)
    return 1;
  fixture_signal(x);
  for (n = 0; (n + 1) * hop <= x->length; n++) {
    uint_t changed = 0;
    for (i = 0; i < hop; i++)
      in->data[i] = x->data[n * hop + i];
    aubio_tempo_do(ta, in, same);
    aubio_tempo_do(tb, in, beat);
    if (sa) {
      aubio_tempo_do(sa, in, same);
      aubio_tempo_do(sb, in, same);
    }
    if (change == CHANGE_OBJECT && beat->data[0] == 0 && same->data[0] == 0 &&
        changes < 2 && n >= (changes + 1) * 10 * FIX_SR / hop) {
      del_aubio_tempo(ta);
      del_aubio_tempo(tb);
      ta = changes ? sa : new_aubio_tempo("specflux", 4096, hop, FIX_SR);
      tb = changes ? sb : new_aubio_tempo("specflux", 4096, hop, FIX_SR);
      if (!ta || !tb)
        return 1;
      if (changes)
        sa = sb = NULL;
      changes++;
    } else if (change == CHANGE_REFUSED) {
      if (beat->data[0] != 0 && ++changes % 2) {
        EXPECT_LOGGED(aubio_tempo_do(ta, too_short, same));
        EXPECT_LOGGED(aubio_tempo_do(tb, too_short, beat));
      }
    } else if (change != CHANGE_OBJECT && beat->data[0] == 0 && n % 7 == 0) {
      changed = 1;
      if (change == CHANGE_DELAY)
        aubio_tempo_set_delay(tb, delays[changes % 3]);
      else
        aubio_tempo_set_phase_advance_s(tb, (smpl_t)0.1);
      changes++;
    }
    beats = aubio_sections_get_beats(b);
    aubio_sections_do(a, in, ta, oa);
    aubio_sections_do(b, in, tb, ob);
    if (beat->data[0] == 0 && aubio_sections_get_beats(b) != beats)
      false_beats++;
    for (i = 0; i < AUBIO_SECTIONS_NOUT; i++)
      differ += oa->data[i] != ob->data[i];
    if (changed && change == CHANGE_ADVANCE)
      aubio_tempo_set_phase_advance_s(tb, 0);
  }
  err = false_beats || differ || !changes || aubio_sections_get_beats(b) < 10;
  if (err)
    PRINT_ERR("change %d: %d times, %d beats of %d without a beat of the tempo"
              " object, %d values differ\n",
              change, changes, false_beats, aubio_sections_get_beats(b),
              differ);
  del_aubio_tempo(ta);
  del_aubio_tempo(tb);
  if (sa) {
    del_aubio_tempo(sa);
    del_aubio_tempo(sb);
  }
  del_aubio_sections(a);
  del_aubio_sections(b);
  del_fvec(x);
  del_fvec(in);
  del_fvec(beat);
  del_fvec(same);
  del_fvec(too_short);
  del_fvec(oa);
  del_fvec(ob);
  return err;
}

// after reset, the object gives what a new one gives
static int test_reset(void) {
  uint_t nhops = FIX_SR * FIX_SECONDS / FIX_HOP, n, i, err = 0;
  fvec_t *x = new_fvec(FIX_SR * FIX_SECONDS);
  fmat_t *oa = new_fmat(nhops, AUBIO_SECTIONS_NOUT);
  fmat_t *ob = new_fmat(nhops, AUBIO_SECTIONS_NOUT);
  aubio_sections_t *a = new_aubio_sections(1024, FIX_HOP, FIX_SR);
  aubio_sections_t *b = new_aubio_sections(1024, FIX_HOP, FIX_SR);
  fixture_signal(x);
  run(x, a, NULL, NULL);
  aubio_sections_reset(a);
  if (aubio_sections_get_beats(a) != 0 || aubio_sections_get_section(a) ||
      aubio_sections_get_breakdown(a))
    err = 1;
  run(x, a, oa, NULL);
  run(x, b, ob, NULL);
  for (n = 0; n < nhops; n++)
    for (i = 0; i < AUBIO_SECTIONS_NOUT; i++)
      if (oa->data[n][i] != ob->data[n][i])
        err = 1;
  if (err)
    PRINT_MSG("reset: outputs differ from a new object's\n");
  del_aubio_sections(a);
  del_aubio_sections(b);
  del_fvec(x);
  del_fmat(oa);
  del_fmat(ob);
  return err;
}

// silence, a full-scale square wave and white noise give valid outputs;
// in silence nothing changes from the start
static int test_signals(uint_t win, uint_t hop, uint_t sr) {
  uint_t n, i, kind, seed = 3, err = 0;
  fvec_t *in = new_fvec(hop), *tout = new_fvec(1);
  fvec_t *out = new_fvec(AUBIO_SECTIONS_NOUT);
  for (kind = 0; kind < 3; kind++) {
    aubio_tempo_t *t = new_aubio_tempo("specflux", 4096, hop, sr);
    aubio_sections_t *s = new_aubio_sections(win, hop, sr);
    for (n = 0; n < 10 * sr / hop; n++) {
      for (i = 0; i < hop; i++) {
        // the seed moves on for every kind, also when its noise is not used
        double noise = utils_lcg_noise(&seed);
        in->data[i] =
            (smpl_t)(kind == 0   ? 0.
                     : kind == 1 ? (((n * hop + i) / (sr / 200)) % 2 ? 1. : -1.)
                                 : noise);
      }
      aubio_tempo_do(t, in, tout);
      aubio_sections_do(s, in, t, out);
      if (check_out(out))
        err = 1;
    }
    if (kind == 0 && (aubio_sections_get_beats(s) != 0 || out->data[0] != 1. ||
                      out->data[4] != (smpl_t)0.4 || out->data[7] != 0. ||
                      aubio_sections_get_riser(s) != 0.))
      err = 1;
    del_aubio_tempo(t);
    del_aubio_sections(s);
  }
  if (err)
    PRINT_MSG("invalid outputs at %d Hz\n", sr);
  del_fvec(in);
  del_fvec(tout);
  del_fvec(out);
  return err;
}

// two hops of samples that are not finite, or too large for the spectrum,
// leave the outputs valid and are forgotten: 5 s later they are those of the
// same signal without them (the tempo object hears the signal itself)
static int test_broken_hops(void) {
  const double bad[4] = {INFINITY, -INFINITY, NAN, 1e30};
  uint_t hop = FIX_HOP, at = 12 * FIX_SR / FIX_HOP, n, i, j, err = 0;
  fvec_t *x = new_fvec(FIX_SR * FIX_SECONDS), *in = new_fvec(hop);
  fvec_t *broken = new_fvec(hop), *tout = new_fvec(1);
  fvec_t *oa = new_fvec(AUBIO_SECTIONS_NOUT);
  fvec_t *ob = new_fvec(AUBIO_SECTIONS_NOUT);
  fixture_signal(x);
  for (j = 0; j < 4; j++) {
    aubio_tempo_t *t = new_aubio_tempo("specflux", 4096, hop, FIX_SR);
    aubio_sections_t *a = new_aubio_sections(1024, hop, FIX_SR);
    aubio_sections_t *b = new_aubio_sections(1024, hop, FIX_SR);
    double maxdiff = 0.;
    uint_t invalid = 0;
    for (i = 0; i < hop; i++)
      broken->data[i] = (smpl_t)bad[j];
    for (n = 0; (n + 1) * hop <= x->length; n++) {
      for (i = 0; i < hop; i++)
        in->data[i] = x->data[n * hop + i];
      aubio_tempo_do(t, in, tout);
      aubio_sections_do(a, in, t, oa);
      aubio_sections_do(b, n == at || n == at + 1 ? broken : in, t, ob);
      if (check_out(ob))
        invalid = 1;
      if (n < at + 5 * FIX_SR / FIX_HOP)
        continue;
      for (i = 0; i < 4; i++) {
        double d = fabs((double)oa->data[i] - (double)ob->data[i]);
        if (d > maxdiff)
          maxdiff = d;
      }
    }
    if (invalid || maxdiff > 0.05) {
      PRINT_MSG("hops of %f: outputs %s, %.3f off 5 s later\n", bad[j],
                invalid ? "not valid" : "valid", maxdiff);
      err = 1;
    }
    del_aubio_tempo(t);
    del_aubio_sections(a);
    del_aubio_sections(b);
  }
  del_fvec(x);
  del_fvec(in);
  del_fvec(broken);
  del_fvec(tout);
  del_fvec(oa);
  del_fvec(ob);
  return err;
}

// the classifier was trained on the snares drums heard in steady noise too:
// aubio_drums_do() leaves them out, and the snare series must not
static int test_snares_as_trained(void) {
  uint_t hop = FIX_HOP, n, i, seed = 5, err = 0;
  fvec_t *x = new_fvec(FIX_SR * FIX_SECONDS), *in = new_fvec(hop);
  fvec_t *hiss = new_fvec(hop), *tout = new_fvec(1);
  fvec_t *out = new_fvec(AUBIO_SECTIONS_NOUT);
  fvec_t *feat = new_fvec(AUBIO_SECTIONS_NFEAT);
  aubio_tempo_t *t = new_aubio_tempo("specflux", 4096, hop, FIX_SR);
  aubio_sections_t *s = new_aubio_sections(1024, hop, FIX_SR);
  fixture_signal(x);
  for (n = 0; (n + 1) * hop <= x->length; n++) {
    for (i = 0; i < hop; i++) {
      in->data[i] = x->data[n * hop + i];
      hiss->data[i] = (smpl_t)(0.1 * utils_lcg_noise(&seed));
    }
    aubio_tempo_do(t, in, tout); // the beats of the fixture, over hiss
    aubio_sections_do(s, hiss, t, out);
  }
  aubio_sections_get_features(s, feat);
  // the snares a beat, averaged over 16 beats: the second of the last series'
  // 8 features, before the 5 that end them. 3.4, and 0 with the reported ones
  PRINT_MSG("hiss: %.1f snares a beat\n",
            feat->data[AUBIO_SECTIONS_NFEAT - 12]);
  if (!(feat->data[AUBIO_SECTIONS_NFEAT - 12] > 2.))
    err = 1;
  del_aubio_tempo(t);
  del_aubio_sections(s);
  del_fvec(x);
  del_fvec(in);
  del_fvec(hiss);
  del_fvec(tout);
  del_fvec(out);
  del_fvec(feat);
  return err;
}

int main(void) {
  int err = 0;
  uint_t hop = FIX_HOP, sr = FIX_SR, change;
  aubio_sections_t *s;
  aubio_tempo_t *t;
  fvec_t *in, *out, *bad, *feat;

  err |= test_classifier();
  err |= test_fixture();
  err |= test_tempo_untouched();
  for (change = 0; change < N_CHANGES; change++)
    err |= test_changes_are_no_beats(change);
  err |= test_reset();
  err |= test_snares_as_trained();
  err |= test_signals(1024, 500, 30000);
  err |= test_signals(2048, 512, 44100);
  err |= test_signals(512, 256, 16000);
  err |= test_broken_hops();

  // invalid parameters are refused
  EXPECT_LOGGED(if (new_aubio_sections(1000, hop, sr)) return 1);
  EXPECT_LOGGED(if (new_aubio_sections(16, 8, sr)) return 1);
  EXPECT_LOGGED(if (new_aubio_sections(1024, 0, sr)) return 1);
  EXPECT_LOGGED(if (new_aubio_sections(1024, 2048, sr)) return 1);
  EXPECT_LOGGED(if (new_aubio_sections(1024, hop, 4000)) return 1);
  // so many hops in 2 s that the size of their ring doesn't fit a uint_t: it
  // was made too small, and written past its end
  EXPECT_LOGGED(if (new_aubio_sections(32, 1, 113025456)) return 1);
  EXPECT_LOGGED(if (new_aubio_sections(32, 19, 2147483647)) return 1);

  // wrong sizes and a missing tempo object are refused
  s = new_aubio_sections(1024, hop, sr);
  t = new_aubio_tempo("specflux", 4096, hop, sr);
  in = new_fvec(hop);
  out = new_fvec(AUBIO_SECTIONS_NOUT);
  bad = new_fvec(3);
  feat = new_fvec(AUBIO_SECTIONS_NFEAT);
  if (!s || !t || !in || !out || !bad || !feat)
    return 1;
  EXPECT_LOGGED(aubio_sections_do(s, bad, t, out));
  EXPECT_LOGGED(aubio_sections_do(s, in, t, bad));
  EXPECT_LOGGED(aubio_sections_do(s, in, NULL, out));
  EXPECT_LOGGED(aubio_sections_do_features(s, bad, out));
  EXPECT_LOGGED(aubio_sections_get_features(s, bad));
  // before any beat: other, intensity 0.4, no flags
  aubio_sections_get_features(s, feat);
  if (feat->data[0] != 0. || aubio_sections_get_section(s) != 0 ||
      aubio_sections_get_intensity(s) != (smpl_t)0.4 ||
      aubio_sections_get_riser(s) != 0.)
    err = 1;
  // classified features give valid outputs
  aubio_sections_do_features(s, feat, out);
  if (check_out(out) || aubio_sections_get_beats(s) != 1)
    err = 1;

  del_aubio_sections(s);
  del_aubio_tempo(t);
  del_fvec(in);
  del_fvec(out);
  del_fvec(bad);
  del_fvec(feat);
  aubio_cleanup();
  return err;
}
