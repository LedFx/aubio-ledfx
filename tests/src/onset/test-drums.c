/* aubio_drums_t: kick, snare and hi-hat onsets from three bands */
#include <aubio.h>
#include "utils_tests.h"

// 8 s at 30 kHz: a 60 Hz kick (fast decay) on every beat at 120 bpm, and a
// burst of noise above 8 kHz half way between, from 2 s on; silence before
static double last_noise = 0.;

static smpl_t sample(uint_t n, uint_t sr, uint_t *seed) {
  const double two_pi = 6.283185307179586;
  double t = (double)n / sr, beat = 0.5, tb, s = 0.;
  if (t < 2.)
    return 0.;
  tb = fmod(t - 2., beat);
  s += 0.8 * exp(-tb / 0.06) * sin(two_pi * 60. * tb);
  if (tb >= beat / 2 && tb < beat / 2 + 0.03) {
    double noise;
    *seed = *seed * 1103515245u + 12345u;
    noise = ((*seed >> 9) & 0xffff) / 32768. - 1.;
    // a crude high-pass: the difference of two samples
    s += 0.3 * (noise - last_noise) * exp(-(tb - beat / 2) / 0.01);
    last_noise = noise;
  }
  return (smpl_t)s;
}

// hits on 5 s of white noise for three threshold factors
static int test_thresholds(uint_t win, uint_t hop, uint_t sr) {
  smpl_t factors[3] = {0.5, 1., 2.};
  uint_t counts[3], f, n, i, seed = 7;
  fvec_t *in = new_fvec(hop), *out = new_fvec(6);
  cvec_t *spec = new_cvec(win);
  for (f = 0; f < 3; f++) {
    aubio_pvoc_t *pv = new_aubio_pvoc(win, hop);
    aubio_drums_t *o = new_aubio_drums(win, hop, sr);
    aubio_drums_set_threshold(o, factors[f]);
    counts[f] = 0;
    seed = 7;
    for (n = 0; n + hop <= 5 * sr; n += hop) {
      for (i = 0; i < hop; i++) {
        seed = seed * 1103515245u + 12345u;
        in->data[i] = (smpl_t)(((seed >> 9) & 0xffff) / 65536. - .5);
      }
      aubio_pvoc_do(pv, in, spec);
      aubio_drums_do(o, spec, out);
      for (i = 0; i < 3; i++)
        if (out->data[i] > 0)
          counts[f]++;
    }
    del_aubio_pvoc(pv);
    del_aubio_drums(o);
  }
  PRINT_MSG("hits on noise at threshold 0.5, 1, 2: %d %d %d\n", counts[0],
            counts[1], counts[2]);
  del_fvec(in);
  del_fvec(out);
  del_cvec(spec);
  return !(counts[0] >= counts[1] && counts[1] >= counts[2] &&
           counts[0] > counts[2]);
}

// 10 s of steady white noise, then 8 soft snares over it, one a second: a
// 200 Hz body and a noise rattle, both decaying, with peaks 24 and 16 dB over
// the noise's level (RMS). Counts the snare hits in the noise, from 1 s on, and
// the snares found: a hit in the 50 ms after the stroke
static void snares_in_noise(uint_t win, uint_t hop, uint_t sr, double level,
                            smpl_t factor, uint_t *noise_hits, uint_t *found) {
  const double two_pi = 6.283185307179586;
  double g = pow(10., level / 20.);
  uint_t n, i, seed = 3, last = 8; // the last stroke found, none yet
  fvec_t *in = new_fvec(hop), *out = new_fvec(6);
  cvec_t *spec = new_cvec(win);
  aubio_pvoc_t *pv = new_aubio_pvoc(win, hop);
  aubio_drums_t *o = new_aubio_drums(win, hop, sr);
  aubio_drums_set_threshold(o, factor);
  *noise_hits = *found = 0;
  for (n = 0; n + hop <= 18 * sr; n += hop) {
    double end = (double)(n + hop) / sr;
    for (i = 0; i < hop; i++) {
      double t = (double)(n + i) / sr, tb = fmod(t, 1.);
      // uniform noise in -1..1 has an RMS of 1 / sqrt (3)
      double s = sqrt(3.) * utils_lcg_noise(&seed);
      if (t >= 10.)
        s += 15. * exp(-tb / 0.05) * sin(two_pi * 200. * tb) +
             6. * exp(-tb / 0.04) * utils_lcg_noise(&seed);
      in->data[i] = (smpl_t)(g * s);
    }
    aubio_pvoc_do(pv, in, spec);
    aubio_drums_do(o, spec, out);
    if (!(out->data[1] > 0))
      continue;
    // the noise's start is an onset itself: a few hits in the first second
    if (end <= 1.)
      continue;
    if (end <= 10.) {
      (*noise_hits)++;
    } else {
      uint_t k = (uint_t)(end - 10.);
      if (k != last && end - 10. - k <= 0.05) {
        (*found)++;
        last = k;
      }
    }
  }
  del_aubio_drums(o);
  del_aubio_pvoc(pv);
  del_cvec(spec);
  del_fvec(in);
  del_fvec(out);
}

// 32 s of a dense mix: loud noise, and every 0.4 s a snare with a 200 Hz body
// whose rattle raises the noise by 90 %. Returns the snare hits after 2 s
static uint_t snares_in_dense_mix(uint_t win, uint_t hop, uint_t sr) {
  const double two_pi = 6.283185307179586;
  uint_t n, i, seed = 5, hits = 0;
  fvec_t *in = new_fvec(hop), *out = new_fvec(6);
  cvec_t *spec = new_cvec(win);
  aubio_pvoc_t *pv = new_aubio_pvoc(win, hop);
  aubio_drums_t *o = new_aubio_drums(win, hop, sr);
  for (n = 0; n + hop <= 32 * sr; n += hop) {
    for (i = 0; i < hop; i++) {
      double tb = fmod((double)(n + i) / sr, 0.4), e = exp(-tb / 0.05);
      in->data[i] = (smpl_t)(0.1 * (1. + 0.9 * e) * utils_lcg_noise(&seed) +
                             0.1 * e * sin(two_pi * 200. * tb));
    }
    aubio_pvoc_do(pv, in, spec);
    aubio_drums_do(o, spec, out);
    if (n >= 2 * sr && out->data[1] > 0)
      hits++;
  }
  del_aubio_drums(o);
  del_aubio_pvoc(pv);
  del_cvec(spec);
  del_fvec(in);
  del_fvec(out);
  return hits;
}

// steady noise has no snares, however loud it is, at any rate and with any
// threshold factor, and a snare played over it is found
static int test_steady_noise(void) {
  // window, hop, rate
  const uint_t setups[4][3] = {{1024, 500, 30000},
                               {1024, 250, 30000},
                               {1024, 512, 44100},
                               {2048, 800, 48000}};
  const double levels[3] = {-35., -65., -95.};
  uint_t s, l, hits, found;
  int err = 0;
  for (s = 0; s < 4; s++) {
    for (l = 0; l < 3; l++) {
      snares_in_noise(setups[s][0], setups[s][1], setups[s][2], levels[l], 1.,
                      &hits, &found);
      PRINT_MSG("%d Hz, hop %d, noise at %.0f dBFS: %d snares in 9 s, %d of"
                " 8 snares over it found\n",
                setups[s][2], setups[s][1], levels[l], hits, found);
      // 0 or 1 over 300 seeds; 46 or more before the snare needed a rattle
      // that is not steady
      if (hits > 1)
        err = 1;
      if (found < 7)
        err = 1;
    }
  }
  snares_in_noise(1024, 500, 30000, -65., 0.5, &hits, &found);
  PRINT_MSG("threshold factor 0.5: %d snares in the noise, %d of 8 found\n",
            hits, found);
  if (hits > 1 || found < 7)
    err = 1;
  // a dense mix isn't steady noise, and its snares go on: 92 or more over 300
  // seeds, where asking for one loud frame gave 79 or fewer
  hits = snares_in_dense_mix(1024, 500, 30000);
  found = snares_in_dense_mix(2048, 800, 48000);
  PRINT_MSG("dense mix, 30 s: %d snare hits at 30000 Hz, %d at 48000 Hz\n",
            hits, found);
  if (hits < 85 || found < 85)
    err = 1;
  return err;
}

// a used object gives after a reset what a new one gives, on 2 s of noise
// after 2 s of the same: a new one has snares as the noise starts, one that
// still held the steady noise has not
static int test_reset(uint_t win, uint_t hop, uint_t sr) {
  uint_t n, i, k, seed = 11, hits = 0;
  int err = 0;
  fvec_t *in = new_fvec(hop), *out = new_fvec(6), *fresh = new_fvec(6);
  cvec_t *spec = new_cvec(win);
  aubio_pvoc_t *pv = new_aubio_pvoc(win, hop);
  aubio_drums_t *used = new_aubio_drums(win, hop, sr);
  aubio_drums_t *o = new_aubio_drums(win, hop, sr);
  for (k = 0; k < 2; k++) {
    for (n = 0; n + hop <= 2 * sr; n += hop) {
      for (i = 0; i < hop; i++)
        in->data[i] = (smpl_t)(0.1 * utils_lcg_noise(&seed));
      aubio_pvoc_do(pv, in, spec);
      aubio_drums_do(used, spec, out);
      if (k == 0)
        continue;
      aubio_drums_do(o, spec, fresh);
      for (i = 0; i < 6; i++)
        if (out->data[i] != fresh->data[i])
          err = 1;
      if (fresh->data[1] > 0)
        hits++;
    }
    aubio_drums_reset(used);
  }
  PRINT_MSG("after a reset: %s a new object, %d snare hits\n",
            err ? "unlike" : "as", hits);
  del_aubio_drums(used);
  del_aubio_drums(o);
  del_aubio_pvoc(pv);
  del_cvec(spec);
  del_fvec(in);
  del_fvec(out);
  del_fvec(fresh);
  return err || !hits;
}

// hop n of a kick with a falling pitch and a click every half second, over
// hiss, at 30000 Hz
static void kick_pattern(fvec_t *in, uint_t n, uint_t *seed) {
  const double two_pi = 6.283185307179586;
  uint_t i;
  for (i = 0; i < in->length; i++) {
    uint_t k = (n * in->length + i) % 15000;
    double u = k / 30000.;
    double s = .8 * sin(two_pi * (50. * u + 3. * (1. - exp(-40. * u)))) *
               exp(-12. * u);
    double noise = utils_lcg_noise(seed);
    s += (k < 60 ? 0.3 : 1e-3) * noise;
    in->data[i] = (smpl_t)s;
  }
}

// one frame of huge or infinite magnitudes does not stay: from half a second
// after it, the hits are found as without it, by aubio_drums_do() and by
// aubio_drums_do_kick()
static int test_huge_magnitude(void) {
  const uint_t win = 1024, hop = 500, bad = 247, after = 247 + 30;
  const smpl_t values[] = {(smpl_t)INFINITY, (smpl_t)1e38};
  uint_t v, kick, n, i, seed, err = 0;
  fvec_t *in = new_fvec(hop);
  cvec_t *spec = new_cvec(win), *spoilt = new_cvec(win);
  if (!in || !spec || !spoilt)
    return 1;
  for (v = 0; v < 2; v++)
    for (kick = 0; kick < 2; kick++) {
      fvec_t *out = new_fvec(kick ? AUBIO_DRUMS_KICK_NOUT : 6);
      fvec_t *ref_out = new_fvec(kick ? AUBIO_DRUMS_KICK_NOUT : 6);
      aubio_pvoc_t *pv = new_aubio_pvoc(win, hop);
      aubio_drums_t *o = new_aubio_drums(win, hop, 30000);
      aubio_drums_t *ref = new_aubio_drums(win, hop, 30000);
      uint_t hits = 0, ref_hits = 0, filtered = 0, ref_filtered = 0, unlike = 0;
      seed = 1;
      for (n = 0; n < 960; n++) {
        kick_pattern(in, n, &seed);
        aubio_pvoc_do(pv, in, spec);
        for (i = 0; i < spec->length; i++) {
          spoilt->norm[i] = n == bad ? values[v] : spec->norm[i];
          spoilt->phas[i] = spec->phas[i];
        }
        if (kick) {
          aubio_drums_do_kick(o, spoilt, in, out);
          aubio_drums_do_kick(ref, spec, in, ref_out);
        } else {
          aubio_drums_do(o, spoilt, out);
          aubio_drums_do(ref, spec, ref_out);
        }
        for (i = 0; i < out->length; i++)
          if (!isfinite(out->data[i]))
            err = 1;
        if (n < after)
          continue;
        hits += out->data[0] > 0;
        ref_hits += ref_out->data[0] > 0;
        unlike += (out->data[0] > 0) != (ref_out->data[0] > 0);
        unlike += (out->data[2] > 0) != (ref_out->data[2] > 0);
        // the snare's test for steady noise looks 0.75 s back
        if (n >= bad + 45)
          unlike += (out->data[1] > 0) != (ref_out->data[1] > 0);
        if (kick) {
          filtered += out->data[7] > 0;
          ref_filtered += ref_out->data[7] > 0;
          unlike += (out->data[7] > 0) != (ref_out->data[7] > 0);
        }
      }
      PRINT_MSG("after a frame of %g, %s: %d of %d kick hits, %d of %d "
                "filtered kicks, %d frames unlike\n",
                (double)values[v], kick ? "do_kick" : "do", hits, ref_hits,
                filtered, ref_filtered, unlike);
      if (unlike || ref_hits < 20 || (kick && ref_filtered < 20))
        err = 1;
      del_aubio_drums(o);
      del_aubio_drums(ref);
      del_aubio_pvoc(pv);
      del_fvec(out);
      del_fvec(ref_out);
    }
  del_fvec(in);
  del_cvec(spec);
  del_cvec(spoilt);
  return err;
}

int main(void) {
  uint_t win = 1024, hop = 500, sr = 30000, n, i, seed = 1;
  uint_t hits[3] = {0, 0, 0}, early[3] = {0, 0, 0};
  int err = 0;
  fvec_t *in = new_fvec(hop), *out = new_fvec(6);
  cvec_t *spec = new_cvec(win);
  aubio_pvoc_t *pv = new_aubio_pvoc(win, hop);
  aubio_drums_t *o = new_aubio_drums(win, hop, sr);
  if (!in || !out || !spec || !pv || !o)
    return 1;
  for (n = 0; n + hop <= 8 * sr; n += hop) {
    for (i = 0; i < hop; i++) {
      smpl_t x = sample(n + i, sr, &seed);
      in->data[i] = x;
    }
    aubio_pvoc_do(pv, in, spec);
    aubio_drums_do(o, spec, out);
    for (i = 0; i < 3; i++) {
      if (out->data[i] > 0) {
        if (out->data[i] < 1)
          err = 1; // a hit is at least 1
        if (n < 2 * sr)
          early[i]++;
        else
          hits[i]++;
      }
      if (out->data[3 + i] < 0)
        err = 1;
    }
  }
  // 12 kicks and 12 noise bursts after 2 s
  PRINT_MSG("kick %d, snare %d, hat %d hits; %d %d %d in silence\n", hits[0],
            hits[1], hits[2], early[0], early[1], early[2]);
  if (early[0] || early[1] || early[2])
    err = 1;
  if (hits[0] < 10 || hits[0] > 14)
    err = 1;
  if (hits[2] < 10 || hits[2] > 14)
    err = 1;

  if (aubio_drums_get_threshold(o) != 1.)
    err = 1;
  EXPECT_LOGGED(if (!aubio_drums_set_threshold(o, (smpl_t)0.1)) return 1);
  EXPECT_LOGGED(if (!aubio_drums_set_threshold(o, 5.)) return 1);
  if (aubio_drums_get_threshold(o) != 1.)
    err = 1;
  if (aubio_drums_set_threshold(o, 2.) != 0)
    err = 1;
  if (aubio_drums_get_threshold(o) != 2.)
    err = 1;
  aubio_drums_reset(o);

  // wrong sizes are refused
  {
    fvec_t *bad = new_fvec(3);
    cvec_t *badspec = new_cvec(2048);
    EXPECT_LOGGED(aubio_drums_do(o, spec, bad));
    EXPECT_LOGGED(aubio_drums_do(o, badspec, out));
    del_fvec(bad);
    del_cvec(badspec);
  }
  del_aubio_drums(o);
  EXPECT_LOGGED(if (new_aubio_drums(1, hop, sr)) return 1);
  EXPECT_LOGGED(if (new_aubio_drums(win, 0, sr)) return 1);
  EXPECT_LOGGED(if (new_aubio_drums(win, hop, 0)) return 1);

  // on white noise, a higher threshold gives no more hits
  err |= test_thresholds(win, hop, sr);
  err |= test_steady_noise();
  err |= test_reset(win, hop, sr);
  err |= test_huge_magnitude();
  // a low rate: the hi-hat band is above Nyquist, still a valid object
  o = new_aubio_drums(win, hop, 8000);
  if (!o)
    err = 1;
  else {
    aubio_drums_do(o, spec, out);
    del_aubio_drums(o);
  }
  del_aubio_pvoc(pv);
  del_cvec(spec);
  del_fvec(in);
  del_fvec(out);
  aubio_cleanup();
  return err;
}
