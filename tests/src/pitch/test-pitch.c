#include <aubio.h>
#include "utils_tests.h"

// run a sine through a pitch object, return the confidence after the last
// frame (by then the buffer holds only the tone) and the pitch found
static smpl_t confidence_on_sine(const char_t *method, uint_t win_s,
                                 uint_t hop_s, uint_t samplerate, smpl_t freq,
                                 smpl_t *found) {
  uint_t n, i, t = 0;
  smpl_t conf = -1.;
  fvec_t *input = new_fvec(hop_s);
  fvec_t *out = new_fvec(1);
  aubio_pitch_t *o = new_aubio_pitch(method, win_s, hop_s, samplerate);
  if (!input || !out || !o)
    return -1.;
  for (n = 0; n < 4 * win_s / hop_s + 4; n++) {
    for (i = 0; i < hop_s; i++, t++) {
      input->data[i] = (smpl_t)(.5 * sin(2. * M_PI * freq * t / samplerate));
    }
    aubio_pitch_do(o, input, out);
    conf = aubio_pitch_get_confidence(o);
  }
  *found = out->data[0];
  del_aubio_pitch(o);
  del_fvec(out);
  del_fvec(input);
  return conf;
}

static int test_confidence(void) {
  smpl_t found = 0., conf;
  // aubio#167: yinfft's confidence read yin[0] whenever the period was
  // longer than samplerate / 1300 Hz, and was 0 for every note below that
  conf = confidence_on_sine("yinfft", 4096, 735, 44100, 440., &found);
  if (conf < .9 || conf > 1. || fabs(found - 440.) > 2.) {
    PRINT_ERR("yinfft on 440 Hz: found %f Hz, confidence %f\n", found, conf);
    return 1;
  }
  // specacf's confidence was its tolerance, 0.85 whatever the input
  conf = confidence_on_sine("specacf", 2048, 512, 44100, 440., &found);
  if (conf < .9 || conf > 1. || fabs(found - 440.) > 2.) {
    PRINT_ERR("specacf on 440 Hz: found %f Hz, confidence %f\n", found, conf);
    return 1;
  }
  // aubio#255, aubio#414: the period of a high note is not a whole number of
  // samples, and yinfft returned a sub-multiple of it (3000 Hz gave 1000 Hz,
  // 5000 Hz gave 833 Hz)
  {
    const smpl_t high[] = {2500., 3000., 5000.};
    uint_t i;
    for (i = 0; i < sizeof(high) / sizeof(high[0]); i++) {
      confidence_on_sine("yinfft", 4096, 735, 44100, high[i], &found);
      if (fabs(12. * log2(found / high[i])) > .5) {
        PRINT_ERR("yinfft on %.0f Hz: found %f Hz\n", high[i], found);
        return 1;
      }
    }
  }
  conf = confidence_on_sine("specacf", 2048, 512, 44100, 0., &found);
  if (conf != 0.) {
    PRINT_ERR("specacf on silence: confidence %f\n", conf);
    return 1;
  }
  return 0;
}

// the last output of a pitch object in the given unit, after a sine has
// filled its buffer several times
static smpl_t pitch_of_sine(const char_t *method, const char_t *unit,
                            uint_t win_s, uint_t hop_s, uint_t samplerate,
                            smpl_t freq) {
  uint_t n, i, t = 0;
  smpl_t found = -1.;
  fvec_t *input = new_fvec(hop_s);
  fvec_t *out = new_fvec(1);
  aubio_pitch_t *o = new_aubio_pitch(method, win_s, hop_s, samplerate);
  if (!input || !out || !o || aubio_pitch_set_unit(o, unit))
    return -1.;
  for (n = 0; n < 4 * win_s / hop_s + 4; n++) {
    for (i = 0; i < hop_s; i++, t++) {
      input->data[i] = (smpl_t)(.5 * sin(2. * M_PI * freq * t / samplerate));
    }
    aubio_pitch_do(o, input, out);
  }
  found = out->data[0];
  del_aubio_pitch(o);
  del_fvec(out);
  del_fvec(input);
  return found;
}

static int test_units(void) {
  // "cent" returned MIDI note numbers; it is cents above MIDI note 0
  // (8.1758 Hz), 100 times the MIDI note number
  smpl_t cent = pitch_of_sine("yinfft", "cent", 4096, 735, 44100, 440.);
  smpl_t midi = pitch_of_sine("yinfft", "midi", 4096, 735, 44100, 440.);
  if (fabs(cent - 6900.) > 5. || fabs(cent - 100. * midi) > .01) {
    PRINT_ERR("440 Hz: %f cent, %f midi\n", cent, midi);
    return 1;
  }
  // 0 when no pitch is found, as with the other units
  cent = pitch_of_sine("yinfft", "cent", 4096, 735, 44100, 0.);
  if (cent != 0.) {
    PRINT_ERR("silence: %f cent\n", cent);
    return 1;
  }
  return 0;
}

// NULL is refused as a unit, and the unit set before it kept
static int test_no_unit(void) {
  uint_t i, err = 0;
  smpl_t before;
  fvec_t *in = new_fvec(1024);
  fvec_t *out = new_fvec(1);
  aubio_pitch_t *o = new_aubio_pitch("yin", 1024, 1024, 44100);
  if (!in || !out || !o || aubio_pitch_set_unit(o, "midi"))
    return 1;
  for (i = 0; i < 1024; i++) {
    in->data[i] = (smpl_t)(.5 * sin(2. * M_PI * 440. * i / 44100.));
  }
  aubio_pitch_do(o, in, out);
  before = out->data[0];
  EXPECT_LOGGED(if (!aubio_pitch_set_unit(o, NULL)) err = 1);
  aubio_pitch_do(o, in, out);
  if (fabs(before - 69.) > .1 || out->data[0] != before) {
    PRINT_ERR("440 Hz: %f midi, then %f\n", before, out->data[0]);
    err = 1;
  }
  del_aubio_pitch(o);
  del_fvec(out);
  del_fvec(in);
  return err;
}

// yinfft's spectral weighting falls steeply below 200 Hz and its Hann window
// shortens the autocorrelation, and both moved the minimum of the yin
// function to a shorter lag: a 42 Hz sine read 82 cents sharp at
// 4096/500/30000, and 159 cents sharp at 4096/735/44100
static int test_yinfft_bass(void) {
  const smpl_t freqs[] = {42., 50., 60., 71., 84., 100., 150.};
  const uint_t configs[][3] = {{4096, 500, 30000}, {4096, 735, 44100}};
  uint_t c, i;
  for (c = 0; c < 2; c++) {
    for (i = 0; i < sizeof(freqs) / sizeof(freqs[0]); i++) {
      smpl_t found = pitch_of_sine("yinfft", "Hz", configs[c][0], configs[c][1],
                                   configs[c][2], freqs[i]);
      double cents = 1200. * log2(found / freqs[i]);
      if (!(fabs(cents) < 5.)) {
        PRINT_ERR("yinfft %u/%u/%u on %.0f Hz: found %f Hz (%+.1f cents)\n",
                  configs[c][0], configs[c][1], configs[c][2], freqs[i], found,
                  cents);
        return 1;
      }
    }
  }
  // a tolerance above 1 lets silence through, at lag 0: nothing to refine
  {
    fvec_t *in = new_fvec(256);
    fvec_t *out = new_fvec(1);
    aubio_pitch_t *o = new_aubio_pitch("yinfft", 1024, 256, 44100);
    if (!in || !out || !o || aubio_pitch_set_tolerance(o, (smpl_t)1.5))
      return 1;
    for (i = 0; i < 8; i++)
      aubio_pitch_do(o, in, out);
    del_aubio_pitch(o);
    del_fvec(out);
    del_fvec(in);
  }
  return 0;
}

// a method that finds no period gives 0, not the samplerate over 0
static int test_no_period(void) {
  const uint_t win_s = 1024, samplerate = 44100;
  uint_t i, err = 0;
  fvec_t *in = new_fvec(win_s);
  fvec_t *out = new_fvec(1);
  aubio_pitch_t *o = new_aubio_pitch("yinfft", win_s, win_s, samplerate);
  // nothing of the yin function of a tone is under a tolerance of -1
  if (!in || !out || !o || aubio_pitch_set_tolerance(o, -1))
    return 1;
  for (i = 0; i < win_s; i++) {
    in->data[i] = (smpl_t)(.5 * sin(2. * M_PI * 440. * i / samplerate));
  }
  aubio_pitch_do(o, in, out);
  if (out->data[0] != 0.) {
    PRINT_ERR("no period: %f Hz\n", out->data[0]);
    err = 1;
  }
  del_aubio_pitch(o);
  del_fvec(out);
  del_fvec(in);
  return err;
}

// a tone too low for the buffer has no period in it: yin and yinfast gave 88200
// Hz, twice the samplerate, for some blocks of it
static int test_too_low_tone(void) {
  const char_t *methods[] = {"yin", "yinfast"};
  const smpl_t freqs[] = {1., 3., 5., 10., 15.};
  const smpl_t tolerances[] = {(smpl_t).15, 2.};
  const uint_t win_s = 2048, hop_s = 512, samplerate = 44100;
  uint_t m, f, k, n, i, err = 0;
  fvec_t *in = new_fvec(hop_s);
  fvec_t *out = new_fvec(1);
  if (!in || !out)
    return 1;
  for (m = 0; m < 2; m++) {
    for (f = 0; f < sizeof(freqs) / sizeof(freqs[0]); f++) {
      for (k = 0; k < 2; k++) {
        aubio_pitch_t *o =
            new_aubio_pitch(methods[m], win_s, hop_s, samplerate);
        if (!o || aubio_pitch_set_tolerance(o, tolerances[k]))
          return 1;
        for (n = 0; n < 100; n++) {
          for (i = 0; i < hop_s; i++) {
            in->data[i] = (smpl_t)(.5 * sin(2. * M_PI * freqs[f] *
                                            (n * hop_s + i) / samplerate));
          }
          aubio_pitch_do(o, in, out);
          if (!(out->data[0] >= 0 && out->data[0] <= 200) ||
              !(aubio_pitch_get_confidence(o) <= 1)) {
            PRINT_ERR("%s, tolerance %.2f, block %d of %.0f Hz: found %f Hz, "
                      "confidence %f\n",
                      methods[m], tolerances[k], n, freqs[f], out->data[0],
                      aubio_pitch_get_confidence(o));
            err = 1;
          }
        }
        del_aubio_pitch(o);
      }
    }
  }
  del_fvec(out);
  del_fvec(in);
  return err;
}

// a sound that starts in the second half of the window, after silence: yinfast
// took the rounding of its energy for a pitch
static int test_start_after_silence(void) {
  const char_t *methods[] = {"yin", "yinfast"};
  uint_t m, k, i, err = 0;
  fvec_t *in = new_fvec(2048);
  fvec_t *out = new_fvec(1);
  if (!in || !out)
    return 1;
  for (m = 0; m < 2; m++) {
    aubio_pitch_t *o = new_aubio_pitch(methods[m], 2048, 2048, 44100);
    if (!o)
      return 1;
    for (k = 1100; k < 1900; k += 50) {
      for (i = 0; i < in->length; i++) {
        in->data[i] =
            i < k ? 0 : (smpl_t)(.5 * sin(2. * M_PI * 440. * (i - k) / 44100.));
      }
      aubio_pitch_do(o, in, out);
      if (out->data[0] != 0) {
        PRINT_ERR("%s, 440 Hz from sample %d on: found %f Hz\n", methods[m], k,
                  out->data[0]);
        err = 1;
      }
    }
    del_aubio_pitch(o);
  }
  del_fvec(out);
  del_fvec(in);
  return err;
}

// a quiet tone on an offset: yinfast lost it in the rounding of the offset
static int test_tone_on_offset(void) {
  const char_t *methods[] = {"yin", "yinfast"};
  uint_t m, n, i, err = 0;
  fvec_t *in = new_fvec(512);
  fvec_t *out = new_fvec(1);
  if (!in || !out)
    return 1;
  for (m = 0; m < 2; m++) {
    aubio_pitch_t *o = new_aubio_pitch(methods[m], 2048, 512, 44100);
    if (!o)
      return 1;
    for (n = 0; n < 20; n++) {
      for (i = 0; i < in->length; i++) {
        in->data[i] = (smpl_t)(.9 + .001 * sin(2. * M_PI * 440. *
                                               (n * 512 + i) / 44100.));
      }
      aubio_pitch_do(o, in, out);
      if (n >= 4 && !(fabs(out->data[0] - 440) < 5)) {
        PRINT_ERR("%s, block %d of 440 Hz on an offset: found %f Hz\n",
                  methods[m], n, out->data[0]);
        err = 1;
      }
    }
    del_aubio_pitch(o);
  }
  del_fvec(out);
  del_fvec(in);
  return err;
}

// mcomb looks for the pitch in the first hop_size samples of a block, and a
// longer one is no error
static int test_mcomb_long_block(void) {
  const uint_t win_s = 4096, hop_s = 512, samplerate = 44100;
  uint_t n, i, t = 0, err = 0;
  uint_t logged_before = aubio_tests_logged;
  fvec_t *block = new_fvec(2 * hop_s);
  fvec_t *head = new_fvec(hop_s);
  fvec_t *out = new_fvec(1);
  fvec_t *twin_out = new_fvec(1);
  aubio_pitch_t *o = new_aubio_pitch("mcomb", win_s, hop_s, samplerate);
  aubio_pitch_t *twin = new_aubio_pitch("mcomb", win_s, hop_s, samplerate);
  if (!block || !head || !out || !twin_out || !o || !twin)
    return 1;
  aubio_tests_capture_log();
  for (n = 0; n < 4 * win_s / hop_s && !err; n++) {
    for (i = 0; i < hop_s; i++, t++) {
      head->data[i] = (smpl_t)(.5 * sin(2. * M_PI * 440. * t / samplerate));
      block->data[i] = head->data[i];
      block->data[hop_s + i] =
          (smpl_t)(.5 * sin(2. * M_PI * 1000. * t / samplerate));
    }
    aubio_pitch_do(o, block, out);
    aubio_pitch_do(twin, head, twin_out);
    if (memcmp(out->data, twin_out->data, sizeof(smpl_t)) ||
        aubio_pitch_get_confidence(o) != aubio_pitch_get_confidence(twin))
      err = 1;
  }
  aubio_log_reset();
  if (!(out->data[0] > 0))
    err = 1;
  if (err)
    PRINT_ERR("mcomb on long blocks: %f, on their start %f\n", out->data[0],
              twin_out->data[0]);
  if (aubio_tests_logged != logged_before) {
    PRINT_ERR("mcomb on long blocks logged %u messages\n",
              aubio_tests_logged - logged_before);
    err = 1;
  }
  del_aubio_pitch(twin);
  del_aubio_pitch(o);
  del_fvec(twin_out);
  del_fvec(out);
  del_fvec(head);
  del_fvec(block);
  return err;
}

// a block with a value that no sound has is read as silence by every method: it
// has no pitch, and pitch and confidence are the same as with zeros in its
// place. After a NaN, yin and yinfast gave a confidence of NaN and the lowest
// pitch there is for as long as it was in the window
static int test_not_finite(uint_t in_hops) {
  const char_t *methods[] = {"yin",   "yinfast", "yinfft",  "pyinfft",
                             "mcomb", "fcomb",   "schmitt", "specacf"};
  const smpl_t bad[] = {(smpl_t)NAN, (smpl_t)INFINITY, -(smpl_t)INFINITY,
                        (smpl_t)1e30};
  const uint_t win_s = 2048, hop_s = 512, samplerate = 44100, hops = 24;
  uint_t m, b, n, i;
  int err = 0;
  // a longer block is taken as well: then only its end is broken
  fvec_t *in = new_fvec(in_hops * hop_s);
  fvec_t *out = new_fvec(1), *expected = new_fvec(1);
  if (!in || !out || !expected)
    return 1;
  for (m = 0; m < sizeof(methods) / sizeof(methods[0]); m++) {
    for (b = 0; b < sizeof(bad) / sizeof(bad[0]); b++) {
      aubio_pitch_t *o = new_aubio_pitch(methods[m], win_s, hop_s, samplerate);
      aubio_pitch_t *ref =
          new_aubio_pitch(methods[m], win_s, hop_s, samplerate);
      if (!o || !ref)
        return 1;
      for (n = 0; n < hops; n++) {
        for (i = 0; i < in->length; i++)
          in->data[i] = (smpl_t)(.5 * sin(2. * M_PI * 440. * (n * hop_s + i) /
                                          samplerate));
        if (n == 10)
          in->data[(in_hops - 1) * hop_s + b * 100] = bad[b];
        aubio_pitch_do(o, in, out);
        if (n == 10)
          fvec_zeros(in);
        aubio_pitch_do(ref, in, expected);
        // an infinity is loud, a NaN has no level, and zeros are silent
        if (out->data[0] != expected->data[0] ||
            aubio_pitch_get_confidence(o) != aubio_pitch_get_confidence(ref) ||
            (n == 10 && out->data[0] != 0)) {
          PRINT_ERR("%s, %f, %d blocks on: pitch %f, confidence %f instead of "
                    "%f, %f\n",
                    methods[m], (double)bad[b], (int)n - 10,
                    (double)out->data[0], (double)aubio_pitch_get_confidence(o),
                    (double)expected->data[0],
                    (double)aubio_pitch_get_confidence(ref));
          err = 1;
        }
      }
      // and the tone is found again, where the blocks follow each other
      if (in_hops == 1 && !(fabs(out->data[0] - 440.) < 5.)) {
        PRINT_ERR("%s: %f Hz at the end\n", methods[m], (double)out->data[0]);
        err = 1;
      }
      del_aubio_pitch(o);
      del_aubio_pitch(ref);
    }
  }
  del_fvec(expected);
  del_fvec(out);
  del_fvec(in);
  return err;
}

int main(void) {
  // 1. allocate some memory
  uint_t n = 0;              // frame counter
  uint_t win_s = 1024;       // window size
  uint_t hop_s = win_s / 4;  // hop size
  uint_t samplerate = 44100; // samplerate
  // create some vectors
  fvec_t *input = new_fvec(hop_s); // input buffer
  fvec_t *out = new_fvec(1);       // output candidates
  // create pitch object
  aubio_pitch_t *o = new_aubio_pitch("default", win_s, hop_s, samplerate);

  // 2. do something with it
  while (n < 100) {
    // get `hop_s` new samples into `input`
    // ...
    // exectute pitch
    aubio_pitch_do(o, input, out);
    // do something with output candidates
    // ...
    n++;
  };

  // 3. clean up memory
  del_aubio_pitch(o);
  del_fvec(out);
  del_fvec(input);
  aubio_cleanup();

  EXPECT_LOGGED(if (new_aubio_pitch(0, win_s, hop_s, samplerate)) return 1);
  EXPECT_LOGGED(
      if (new_aubio_pitch("unknown", win_s, hop_s, samplerate)) return 1);
  EXPECT_LOGGED(if (new_aubio_pitch("default", win_s, 0, samplerate)) return 1);
  EXPECT_LOGGED(if (new_aubio_pitch("default", 0, hop_s, samplerate)) return 1);
  EXPECT_LOGGED(
      if (new_aubio_pitch("default", hop_s, win_s, samplerate)) return 1);
  EXPECT_LOGGED(if (new_aubio_pitch("default", win_s, hop_s, 0)) return 1);
  // yin needs a difference function of at least one lag
  EXPECT_LOGGED(if (new_aubio_pitch("yin", 1, 1, samplerate)) return 1);
  // mcomb's adaptive threshold reads 16 bins around each spectral bin
  EXPECT_LOGGED(if (new_aubio_pitch("mcomb", 16, 16, samplerate)) return 1);
  // the smallest buffer yin and mcomb accept runs (under ASan in CI)
  {
    const char_t *methods[] = {"yin", "mcomb"};
    // 32: mcomb's phase vocoder needs a power of two with ooura
    const uint_t sizes[] = {2, 32};
    uint_t m, i;
    for (m = 0; m < 2; m++) {
      fvec_t *in = new_fvec(sizes[m]);
      fvec_t *cand = new_fvec(1);
      o = new_aubio_pitch(methods[m], sizes[m], sizes[m], samplerate);
      if (!in || !cand || !o)
        return 1;
      for (i = 0; i < sizes[m]; i++)
        in->data[i] = (smpl_t)(i % 3) - 1;
      aubio_pitch_do(o, in, cand);
      aubio_pitch_do(o, in, cand);
      del_aubio_pitch(o);
      del_fvec(cand);
      del_fvec(in);
    }
  }

  o = new_aubio_pitch("default", win_s, hop_s, samplerate);

  // each unit, and the name it is read back with
  {
    const char_t *units[][2] = {
        {"default", "Hz"}, {"midi", "midi"}, {"freq", "Hz"},
        {"cent", "cent"},  {"hertz", "Hz"},  {"bin", "bin"},
        {"Hertz", "Hz"},   {"f0", "Hz"},     {"Hz", "Hz"}};
    uint_t i;
    if (strcmp(aubio_pitch_get_unit(o), "Hz") != 0)
      return 1;
    for (i = 0; i < sizeof(units) / sizeof(units[0]); i++) {
      if (aubio_pitch_set_unit(o, units[i][0]) ||
          strcmp(aubio_pitch_get_unit(o), units[i][1]) != 0)
        return 1;
    }
    if (aubio_pitch_set_unit(o, "bin"))
      return 1;
    EXPECT_LOGGED(if (!aubio_pitch_set_unit(o, "unknown")) return 1);
    if (strcmp(aubio_pitch_get_unit(o), "bin") != 0)
      return 1;
  }
  if (test_no_unit())
    return 1;

  if (aubio_pitch_set_tolerance(o, (smpl_t)0.3))
    return 1;
  // a non-finite tolerance is rejected and the previous one kept
  EXPECT_LOGGED(if (!aubio_pitch_set_tolerance(o, (smpl_t)NAN)) return 1);
  EXPECT_LOGGED(if (!aubio_pitch_set_tolerance(o, (smpl_t)INFINITY)) return 1);
  if (aubio_pitch_get_tolerance(o) != (smpl_t)0.3)
    return 1;
  if (aubio_pitch_set_silence(o, 0))
    return 1;
  if (aubio_pitch_set_silence(o, -200))
    return 1;
  EXPECT_LOGGED(if (!aubio_pitch_set_silence(o, -300)) return 1);
  del_aubio_pitch(o);

  // fft based might fail with non power of 2
  EXPECT_LOGGED_UNLESS(
      o = new_aubio_pitch("yinfft", win_s + 1, hop_s, samplerate), o);
  if (o)
    del_aubio_pitch(o);
  EXPECT_LOGGED_UNLESS(
      o = new_aubio_pitch("yinfast", win_s + 1, hop_s, samplerate), o);
  if (o)
    del_aubio_pitch(o);
  EXPECT_LOGGED_UNLESS(
      o = new_aubio_pitch("fcomb", win_s + 1, hop_s, samplerate), o);
  if (o)
    del_aubio_pitch(o);
  EXPECT_LOGGED_UNLESS(
      o = new_aubio_pitch("mcomb", win_s + 1, hop_s, samplerate), o);
  if (o)
    del_aubio_pitch(o);
  EXPECT_LOGGED_UNLESS(
      o = new_aubio_pitch("specacf", win_s + 1, hop_s, samplerate), o);
  if (o)
    del_aubio_pitch(o);

  if (test_confidence())
    return 1;
  if (test_units())
    return 1;
  if (test_yinfft_bass())
    return 1;
  if (test_no_period())
    return 1;
  if (test_too_low_tone())
    return 1;
  if (test_tone_on_offset())
    return 1;
  if (test_start_after_silence())
    return 1;
  if (test_mcomb_long_block())
    return 1;
  if (test_not_finite(1) || test_not_finite(2))
    return 1;

  return 0;
}
