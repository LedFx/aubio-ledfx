#include <aubio.h>
#include "utils_tests.h"
#include "test_signal.h"
#include <float.h>
#include <stdint.h>
#include "onset/onset_priv.h"

int test_wrong_params(void);
int test_on_signal(void);
int test_past_2_32_samples(void);
int test_low_latency(void);
int test_low_latency_defaults(void);
int test_digital_silence(void);
int test_quiet_start(void);
int test_after_pop(void);
int test_after_louder_music(void);
int test_quiet_song(void);
int test_noise_after_a_song(void);
int test_bass_over_noise(void);
int test_method_settings(void);
int test_default_picker_thresholds(void);
int test_times_that_do_not_fit(void);
int test_refused_time_messages(void);
int test_refused_compression(void);
int test_huge_compression(void);
int test_defaults_after_specflux(void);
int test_last_before_the_start(void);
int test_broken_block(void);
int count_clicks(const char_t *method, sint_t low_latency, uint_t *found,
                 smpl_t *hops_late);

int main(void) {
  PRINT_MSG("running the built-in tests\n");
  return test_wrong_params();
}

// the onset detector over the test signal (test_signal.h)
int test_on_signal(void) {
  uint_t err = 0;
  uint_t samplerate = TEST_SIGNAL_SAMPLERATE;
  uint_t win_s = 1024; // window size
  uint_t hop_size = win_s / 4;
  uint_t n_frames = 0, read = 0, pos = 0;

  // create some vectors
  fvec_t *in = new_fvec(hop_size); // input audio buffer
  fvec_t *out = new_fvec(2);       // output position

  // create onset object
  aubio_onset_t *o = new_aubio_onset("default", win_s, hop_size, samplerate);

  do {
    // put some fresh data in input vector
    test_signal_do(in, &pos, &read);
    // execute onset
    aubio_onset_do(o, in, out);
    // do something with the onsets
    if (out->data[0] != 0) {
      PRINT_MSG("onset at %.3fms, %.3fs, frame %d\n",
                aubio_onset_get_last_ms(o), aubio_onset_get_last_s(o),
                aubio_onset_get_last(o));
    }
    n_frames += read;
  } while (read == hop_size);

  PRINT_MSG("read %.2fs, %d frames at %dHz (%d blocks)\n",
            n_frames * 1. / samplerate, n_frames, samplerate,
            n_frames / hop_size);

  // clean up memory
  del_aubio_onset(o);
  del_fvec(in);
  del_fvec(out);
  aubio_cleanup();

  return err;
}

int test_wrong_params(void) {
  uint_t win_size = 1024;
  uint_t hop_size = win_size / 2;
  uint_t samplerate = 44100;
  // hop_size < 1
  EXPECT_LOGGED(if (new_aubio_onset("default", 5, 0, samplerate)) return 1);

  // buf_size < 2
  EXPECT_LOGGED(if (new_aubio_onset("default", 1, 1, samplerate)) return 1);

  // buf_size < hop_size
  EXPECT_LOGGED(
      if (new_aubio_onset("default", hop_size, win_size, samplerate)) return 1);

  // samplerate < 1
  EXPECT_LOGGED(if (new_aubio_onset("default", 1024, 512, 0)) return 1);

  // specdesc creation failed
  EXPECT_LOGGED(if (new_aubio_onset("abcd", win_size, win_size / 2,
                                    samplerate)) return 1);

  // no method
  EXPECT_LOGGED(
      if (new_aubio_onset(NULL, win_size, win_size / 2, samplerate)) return 1);

  aubio_onset_t *o;

  // pv creation might fail
  EXPECT_LOGGED_UNLESS(o = new_aubio_onset("default", 5, 2, samplerate), o);
  if (o)
    del_aubio_onset(o);

  o = new_aubio_onset("default", win_size, hop_size, samplerate);
  EXPECT_LOGGED(
      if (!aubio_onset_set_default_parameters(o, "wrong_type")) return 1);

  // any value but 0 switches the whitening on
  aubio_onset_set_awhitening(o, 2);
  if (aubio_onset_get_awhitening(o) != 1.)
    return 1;
  aubio_onset_set_awhitening(o, 0);
  if (aubio_onset_get_awhitening(o) != 0.)
    return 1;

  // no method: refused, and every parameter is kept
  if (aubio_onset_set_low_latency(o, 1))
    return 1;
  aubio_onset_set_minioi(o, 1234);
  aubio_onset_set_delay(o, 2345);
  aubio_onset_set_silence(o, -33.);
  aubio_onset_set_awhitening(o, 1);
  aubio_onset_set_compression(o, 3.);
  aubio_onset_set_threshold(o, (smpl_t)0.625);
  EXPECT_LOGGED(if (!aubio_onset_set_default_parameters(o, NULL)) return 1);
  if (aubio_onset_get_low_latency(o) != 1)
    return 1;
  if (aubio_onset_get_minioi(o) != 1234)
    return 1;
  if (aubio_onset_get_delay(o) != 2345)
    return 1;
  if (aubio_onset_get_silence(o) != -33.)
    return 1;
  if (aubio_onset_get_awhitening(o) != 1.)
    return 1;
  if (aubio_onset_get_compression(o) != 3.)
    return 1;
  if (aubio_onset_get_threshold(o) != (smpl_t)0.625)
    return 1;
  del_aubio_onset(o);

  if (test_past_2_32_samples())
    return 1;
  if (test_low_latency())
    return 1;
  if (test_digital_silence())
    return 1;
  if (test_broken_block())
    return 1;
  if (test_quiet_start())
    return 1;
  if (test_after_pop())
    return 1;
  if (test_after_louder_music())
    return 1;
  if (test_quiet_song())
    return 1;
  if (test_noise_after_a_song())
    return 1;
  if (test_bass_over_noise())
    return 1;
  if (test_method_settings())
    return 1;
  if (test_default_picker_thresholds())
    return 1;
  if (test_times_that_do_not_fit())
    return 1;
  if (test_refused_time_messages())
    return 1;
  if (test_refused_compression())
    return 1;
  if (test_huge_compression())
    return 1;
  if (test_defaults_after_specflux())
    return 1;
  if (test_last_before_the_start())
    return 1;

  return test_on_signal();
}

// The sample counts were 32 bit. Past 2^32 samples (39.8 hours at 30000 Hz)
// the count wrapped, every onset looked like a double of the last one, and
// none was reported for another 2^32 samples. The count is moved to 1000 hops
// before the wrap; it must not land on 0 there, where the start-of-file
// branch would hide the bug, so it is not a multiple of the hop.
int test_past_2_32_samples(void) {
  const uint_t win_size = 4096, hop_size = 4000, samplerate = 30000;
  const uint_t period = 8;  // a click every 8 hops
  const uint_t span = 1000; // hops on each side of the wrap
  uint_t i, j, before = 0, after = 0, err = 0;
  uint32_t seed = 1;
  smpl_t last_s;
  aubio_onset_t *o = new_aubio_onset("energy", win_size, hop_size, samplerate);
  fvec_t *quiet = new_fvec(hop_size);
  fvec_t *click = new_fvec(hop_size);
  fvec_t *out = new_fvec(1);
  if (!o || !quiet || !click || !out)
    return 1;
  // quiet noise, so that the frames after a click are not silent
  for (j = 0; j < hop_size; j++) {
    seed = seed * 1664525u + 1013904223u;
    quiet->data[j] = (smpl_t)(2e-3 * ((seed >> 8) / 16777216. - .5));
    click->data[j] = quiet->data[j];
    if (j >= 100 && j < 400) {
      click->data[j] += (smpl_t)(.5 - .5 * cos(2. * M_PI * (j - 100) / 300.));
    }
  }
  aubio_onset_skip(o, ((uint64_t)1 << 32) - (uint64_t)span * hop_size - 1234);
  for (i = 0; i < 2 * span; i++) {
    aubio_onset_do(o, (i % period == 0) ? click : quiet, out);
    if (out->data[0] > 0) {
      if (i < span)
        before++;
      else
        after++;
    }
  }
  last_s = aubio_onset_get_last_s(o);
  PRINT_MSG("past 2^32 samples: %d onsets in the %d hops before, %d after, "
            "last at %.2fs\n",
            before, span, after, last_s);
  // one click every period hops on each side
  if (before + 2 < span / period || after + 2 < span / period) {
    PRINT_ERR("onsets were lost past 2^32 samples\n");
    err = 1;
  }
  if (last_s < (smpl_t)(4294967296. / samplerate)) {
    PRINT_ERR("aubio_onset_get_last_s wrapped: %.2fs\n", last_s);
    err = 1;
  }
  del_aubio_onset(o);
  del_fvec(quiet);
  del_fvec(click);
  del_fvec(out);
  return err;
}

static int last_is(const aubio_onset_t *o, uint_t samples) {
  const smpl_t s = (smpl_t)((double)samples / 44100);
  return aubio_onset_get_last(o) == samples && aubio_onset_get_last_s(o) == s &&
         aubio_onset_get_last_ms(o) == s * 1000;
}

// the time of the last onset is 0 before the first one, and with a delay that
// would put it before the start: it was 2^32 samples later
int test_last_before_the_start(void) {
  const uint_t hop_size = 512;
  uint_t low_latency, i, j, err = 0;
  fvec_t *in = new_fvec(hop_size), *out = new_fvec(1);
  if (!in || !out)
    return 1;
  for (low_latency = 0; low_latency < 2; low_latency++) {
    aubio_onset_t *o = new_aubio_onset("hfc", 1024, hop_size, 44100);
    uint_t seed = 1, last = 0;
    if (!o || aubio_onset_set_low_latency(o, low_latency))
      return 1;
    fvec_zeros(in);
    for (i = 0; i < 60 && !last; i++) {
      if (!last_is(o, 0)) {
        PRINT_ERR("%u samples before the first onset\n",
                  aubio_onset_get_last(o));
        err = 1;
        break;
      }
      for (j = 0; i >= 40 && j < hop_size; j++)
        in->data[j] = (smpl_t)(.5 * utils_lcg_noise(&seed));
      aubio_onset_do(o, in, out);
      if (out->data[0] > 0)
        last = aubio_onset_get_last(o);
    }
    aubio_onset_set_delay(o, 1000000);
    if (!last || !last_is(o, 0)) {
      PRINT_ERR("onset at %u, and at %u with a delay of 1000000\n", last,
                aubio_onset_get_last(o));
      err = 1;
    }
    del_aubio_onset(o);
  }
  del_fvec(in);
  del_fvec(out);
  return err;
}

// noise bursts every 16 hops over quiet noise: how many are found, and how
// many hops after the hop of the burst, on average
int count_clicks(const char_t *method, sint_t low_latency, uint_t *found,
                 smpl_t *hops_late) {
  const uint_t win_size = 2048, hop_size = 512, samplerate = 44100;
  const uint_t period = 16, n_clicks = 40;
  uint_t i, j, late = 0;
  uint32_t seed = 1;
  aubio_onset_t *o = new_aubio_onset(method, win_size, hop_size, samplerate);
  fvec_t *in = new_fvec(hop_size);
  fvec_t *out = new_fvec(1);
  if (!o || !in || !out)
    return 1;
  if (low_latency >= 0 && aubio_onset_set_low_latency(o, (uint_t)low_latency))
    return 1;
  *found = 0;
  for (i = 0; i < period * n_clicks; i++) {
    for (j = 0; j < hop_size; j++) {
      double r;
      seed = seed * 1664525u + 1013904223u;
      r = (seed >> 8) / 16777216. - .5;
      in->data[j] = (smpl_t)(4e-3 * r);
      if (i % period == 0 && j >= 100) {
        in->data[j] += (smpl_t)(r * exp(-(j - 100.) / 60.));
      }
    }
    aubio_onset_do(o, in, out);
    if (out->data[0] > 0 && i >= period) {
      (*found)++;
      late += i % period;
    }
  }
  *hops_late = *found ? (smpl_t)late / (smpl_t)*found : 0;
  PRINT_MSG("%s, low latency %d: %d of %d bursts, %.2f hops late\n", method,
            aubio_onset_get_low_latency(o), *found, n_clicks - 1, *hops_late);
  del_aubio_onset(o);
  del_fvec(in);
  del_fvec(out);
  return 0;
}

int test_low_latency(void) {
  uint_t found[3];
  smpl_t late[3];
  aubio_onset_t *o = new_aubio_onset("superflux", 2048, 512, 44100);
  if (!o)
    return 1;
  // superflux picks with the low-latency mode by default
  if (aubio_onset_get_low_latency(o) != 1 ||
      fabs(aubio_onset_get_threshold(o) - 0.04) > 1e-6 ||
      aubio_onset_get_delay(o) != 2048 / 4) {
    PRINT_ERR("superflux: unexpected defaults\n");
    return 1;
  }
  // switching sets the threshold and delay of the mode
  if (aubio_onset_set_low_latency(o, 0) ||
      aubio_onset_get_low_latency(o) != 0 ||
      fabs(aubio_onset_get_threshold(o) - 1.) > 1e-6 ||
      aubio_onset_get_delay(o) != (uint_t)(4.3 * 512)) {
    PRINT_ERR("superflux: unexpected defaults with the default picker\n");
    return 1;
  }
  del_aubio_onset(o);
  // hfc picks with the low-latency mode by default too
  o = new_aubio_onset("hfc", 2048, 512, 44100);
  if (!o || aubio_onset_get_low_latency(o) != 1 ||
      fabs(aubio_onset_get_threshold(o) - 0.1) > 1e-6 ||
      aubio_onset_get_delay(o) != 2048 / 4) {
    PRINT_ERR("hfc: unexpected low-latency defaults\n");
    return 1;
  }
  // set_low_latency(0) goes back to the default picker, and (1) back again
  if (aubio_onset_set_low_latency(o, 0) ||
      aubio_onset_get_low_latency(o) != 0 ||
      fabs(aubio_onset_get_threshold(o) - 0.058) > 1e-6 ||
      aubio_onset_get_delay(o) != (uint_t)(4.3 * 512) ||
      aubio_onset_set_low_latency(o, 1) ||
      fabs(aubio_onset_get_threshold(o) - 0.1) > 1e-6 ||
      aubio_onset_get_delay(o) != 2048 / 4) {
    PRINT_ERR("hfc: switching the picker did not set its defaults\n");
    return 1;
  }
  // set_default_parameters goes back to the method's mode
  aubio_onset_set_low_latency(o, 0);
  aubio_onset_set_default_parameters(o, "hfc");
  if (aubio_onset_get_low_latency(o) != 1)
    return 1;
  del_aubio_onset(o);
  if (test_low_latency_defaults())
    return 1;

  // the low-latency mode reports each burst on its own hop, the default
  // picker three hops later
  if (count_clicks("hfc", 0, &found[0], &late[0]))
    return 1;
  if (count_clicks("hfc", -1, &found[1], &late[1]))
    return 1;
  if (count_clicks("superflux", -1, &found[2], &late[2]))
    return 1;
  if (found[0] != 39 || found[1] != 39 || found[2] != 39 ||
      late[1] + 2 > late[0] || late[2] + 2 > late[0]) {
    PRINT_ERR("the low-latency mode missed bursts or was not earlier\n");
    return 1;
  }
  return 0;
}

// The picker each method starts with, and the low-latency threshold of the
// window nearest to the one asked for
int test_low_latency_defaults(void) {
  const struct {
    const char_t *method;
    uint_t low_latency;
  } modes[] = {
      {"default", 1},     {"hfc", 1},
      {"complex", 1},     {"complexdomain", 1},
      {"phase", 1},       {"specdiff", 1},
      {"kl", 1},          {"mkl", 1},
      {"specflux", 1},    {"superflux", 1},
      {"wphase", 1},      {"energy", 0},
      {"old_default", 0},
  };
  const struct {
    const char_t *method;
    uint_t win;
    double threshold;
  } thr[] = {
      {"hfc", 1024, 0.15},
      {"hfc", 2048, 0.1},
      {"hfc", 4096, 0.07},
      // windows outside the table use the nearest one
      {"hfc", 256, 0.15},
      {"hfc", 512, 0.15},
      {"hfc", 8192, 0.07},
      {"default", 1024, 0.15},
      {"specflux", 1024, 0.3},
      {"complex", 4096, 0.05},
      {"mkl", 4096, 0.04},
      {"kl", 2048, 0.15},
      {"kl", 1024, 0.23},
      {"kl", 4096, 0.13},
      {"superflux", 2048, 0.04},
      {"superflux", 4096, 0.2},
      {"wphase", 1024, 0.1},
      {"wphase", 2048, 0.1},
      {"wphase", 4096, 0.08},
      // with set_low_latency(1)
      {"energy", 1024, 0.6},
  };
  uint_t i;
  for (i = 0; i < sizeof(modes) / sizeof(modes[0]); i++) {
    aubio_onset_t *o = new_aubio_onset(modes[i].method, 1024, 256, 44100);
    if (!o || aubio_onset_get_low_latency(o) != modes[i].low_latency) {
      PRINT_ERR("%s: expected low latency %d by default\n", modes[i].method,
                modes[i].low_latency);
      return 1;
    }
    del_aubio_onset(o);
  }
  for (i = 0; i < sizeof(thr) / sizeof(thr[0]); i++) {
    aubio_onset_t *o = new_aubio_onset(thr[i].method, thr[i].win, 256, 44100);
    if (!o || aubio_onset_set_low_latency(o, 1) ||
        fabs(aubio_onset_get_threshold(o) - thr[i].threshold) > 1e-6 ||
        aubio_onset_get_delay(o) != thr[i].win / 4) {
      PRINT_ERR("%s at %d: expected threshold %.2f, got %f\n", thr[i].method,
                thr[i].win, thr[i].threshold,
                o ? aubio_onset_get_threshold(o) : 0.);
      return 1;
    }
    del_aubio_onset(o);
  }
  return 0;
}

// Clicks over exact zeros, at LedFx's settings. The silence gate tested only
// the hop where the peak picker confirms the peak, some hops after the click,
// which is silent here: hfc found 0 of 64 clicks (#120). With quiet noise
// instead of zeros, so that no hop is silent, it found all of them. An onset
// in a silence longer than the window is still dropped.
int test_digital_silence(void) {
  const uint_t win_size = 4096, hop_size = 500, samplerate = 30000;
  const uint_t n_clicks = 64, click_len = 450;
  const smpl_t period = (smpl_t)(60. / 128. * samplerate);
  uint_t i, j, k, n_hops, found = 0, err = 0;
  uint_t low_latency, starts[64];
  fvec_t *signal, *in = new_fvec(hop_size), *out = new_fvec(1);
  n_hops = (uint_t)((n_clicks * period + samplerate) / hop_size);
  signal = new_fvec(n_hops * hop_size);
  if (!signal || !in || !out)
    return 1;
  for (k = 0; k < n_clicks; k++) {
    uint_t start = (uint_t)floor(samplerate + k * period + .5);
    starts[k] = start;
    for (j = 0; j < click_len; j++) {
      smpl_t t = (smpl_t)j / samplerate;
      signal->data[start + j] =
          (smpl_t)(.7 * sin(2. * M_PI * 1000. * t) * exp(-t / .01));
    }
  }
  for (low_latency = 0; low_latency < 2; low_latency++) {
    aubio_onset_t *o = new_aubio_onset("hfc", win_size, hop_size, samplerate);
    uint_t hit[64] = {0};
    if (!o || aubio_onset_set_low_latency(o, low_latency))
      return 1;
    found = 0;
    for (i = 0; i < n_hops; i++) {
      for (j = 0; j < hop_size; j++)
        in->data[j] = signal->data[i * hop_size + j];
      aubio_onset_do(o, in, out);
      if (out->data[0] > 0) {
        smpl_t last = (smpl_t)aubio_onset_get_last(o);
        for (k = 0; k < n_clicks; k++) {
          if (!hit[k] && fabs(last - (smpl_t)starts[k]) < .05 * samplerate) {
            hit[k] = 1;
            found++;
          }
        }
      }
    }
    PRINT_MSG("hfc, low latency %d, clicks over digital silence: %d of %d\n",
              low_latency, found, n_clicks);
    if (found != n_clicks)
      err = 1;
    // a peak in a silence longer than the window is dropped: after this
    // long silence, noise far below the threshold gives no onset
    fvec_zeros(in);
    for (i = 0; i < 2 * win_size / hop_size; i++)
      aubio_onset_do(o, in, out);
    for (i = 0; i < 40; i++) {
      for (j = 0; j < hop_size; j++) {
        in->data[j] = (i % 8 == 0 && j < 50) ? (smpl_t)1e-5 : 0.;
      }
      aubio_onset_do(o, in, out);
      if (out->data[0] > 0) {
        PRINT_ERR("an onset in digital silence was reported\n");
        err = 1;
      }
    }
    del_aubio_onset(o);
  }
  del_fvec(signal);
  del_fvec(in);
  del_fvec(out);
  return err;
}

// Noise below the silence threshold from the start: the window fills with
// it, and the descriptor rises to a peak a few hops in. The silent hops
// before the start count as silent, so that peak is dropped.
int test_quiet_start(void) {
  const uint_t win_size = 4096, hop_size = 500, samplerate = 30000;
  const char_t *methods[] = {"hfc", "energy", "specflux", "complex"};
  uint_t i, j, m, err = 0;
  uint32_t seed = 1;
  fvec_t *in = new_fvec(hop_size), *out = new_fvec(1);
  if (!in || !out)
    return 1;
  for (m = 0; m < sizeof(methods) / sizeof(methods[0]); m++) {
    aubio_onset_t *o =
        new_aubio_onset(methods[m], win_size, hop_size, samplerate);
    uint_t found = 0;
    if (!o)
      return 1;
    for (i = 0; i < 40; i++) {
      for (j = 0; j < hop_size; j++) {
        seed = seed * 1664525u + 1013904223u;
        // about -80 dB, after 3 hops of zeros
        in->data[j] =
            i < 3 ? 0 : (smpl_t)(3.5e-4 * ((seed >> 8) / 16777216. - .5));
      }
      aubio_onset_do(o, in, out);
      if (out->data[0] > 0)
        found++;
    }
    PRINT_MSG("%s, quiet noise from the start: %d onsets\n", methods[m], found);
    if (found)
      err = 1;
    del_aubio_onset(o);
  }
  del_fvec(in);
  del_fvec(out);
  return err;
}

// Noise bursts every 24 hops, with one 20 dB louder half way: the onsets
// after it are found again within a second. The running maximum the
// low-latency picker measures them against used to stay at the pop, and hid
// 6 of the first 17 (hfc) to all of them (kl, specdiff).
int test_after_pop(void) {
  const uint_t win_size = 1024, hop_size = 500, samplerate = 30000;
  const uint_t period = 24, n_bursts = 40, pop = 20 * 24 + 9;
  // the last one also gets a block that the phase vocoder reads as silence,
  // 0.4 s before the pop: its huge level must not pass for loud music
  const char_t *methods[] = {"default", "hfc",      "complex", "specdiff", "kl",
                             "mkl",     "specflux", "wphase",  "hfc"};
  uint_t i, j, m, err = 0;
  fvec_t *in = new_fvec(hop_size), *out = new_fvec(1);
  if (!in || !out)
    return 1;
  for (m = 0; m < sizeof(methods) / sizeof(methods[0]); m++) {
    aubio_onset_t *o =
        new_aubio_onset(methods[m], win_size, hop_size, samplerate);
    uint_t seed = 1, before = 0, after = 0, extra = 0;
    if (!o)
      return 1;
    for (i = 0; i < period * n_bursts; i++) {
      // bursts of 40 ms that decay, over a floor 50 dB below them
      double t = (double)((i % period) * hop_size) / samplerate;
      for (j = 0; j < hop_size; j++) {
        double g = 1e-4 + .03 * exp(-(t + (double)j / samplerate) / .01);
        if (i == pop)
          g = .3;
        in->data[j] = (smpl_t)(g * utils_lcg_noise(&seed));
      }
      if (i == pop - 24 && m == sizeof(methods) / sizeof(methods[0]) - 1)
        in->data[0] = (smpl_t)1e11;
      aubio_onset_do(o, in, out);
      if (out->data[0] == 0 || i < period)
        continue;
      if (i % period > 1) {
        if (i > pop + 3)
          extra++;
      } else if (i < pop)
        before++;
      else if (i > pop + samplerate / hop_size)
        after++;
    }
    PRINT_MSG("%s: %d of 20 bursts before a pop, %d of 17 from 1 s after it, "
              "%d other onsets\n",
              methods[m], before, after, extra);
    if (before < 19 || after < 16 || extra > 1)
      err = 1;
    del_aubio_onset(o);
  }
  del_fvec(in);
  del_fvec(out);
  return err;
}

// Noise bursts four times a second, that get 20 to 40 dB quieter after 6 s:
// they are found again from 1.1 s later on, at any rate. The running maximum
// stayed at the louder ones, and hid them for up to 16 s (LedFx/LedFx#3402).
// With silent, only the noise floor goes on, which must not be reported. wphase
// is left out of that: it does report some noise after a song.
int test_after_louder_music(void) {
  const char_t *methods[] = {"default", "hfc", "wphase"};
  const struct {
    uint_t samplerate, hop_size, win_size;
  } rates[] = {{30000, 500, 1024}, {30000, 250, 1024}, {30000, 1000, 1024},
               {44100, 735, 1024}, {48000, 800, 1024}, {44100, 512, 2048}};
  const double drops[] = {20., 30., 40.}, period = .25, drop_at = 6.;
  uint_t r, m, d, i, j, silent, err = 0;
  for (r = 0; r < sizeof(rates) / sizeof(rates[0]); r++) {
    const uint_t samplerate = rates[r].samplerate, hop_size = rates[r].hop_size;
    fvec_t *in = new_fvec(hop_size), *out = new_fvec(1);
    if (!in || !out)
      return 1;
    for (m = 0; m < sizeof(methods) / sizeof(methods[0]); m++)
      for (d = 0; d < sizeof(drops) / sizeof(drops[0]); d++)
        for (silent = 0; silent < 2; silent++) {
          aubio_onset_t *o;
          uint_t seed = 1, found = 0, last = 0;
          if (silent && strcmp(methods[m], "wphase") == 0)
            continue;
          o = new_aubio_onset(methods[m], rates[r].win_size, hop_size,
                              samplerate);
          if (!o)
            return 1;
          for (i = 0; i < 12 * samplerate / hop_size; i++) {
            double end = (double)((i + 1) * hop_size) / samplerate;
            double time;
            uint_t burst;
            for (j = 0; j < hop_size; j++) {
              double t = (double)(i * hop_size + j) / samplerate;
              double g = .5 * exp(-fmod(t, period) / .01);
              if (t >= drop_at)
                g *= silent ? 0. : pow(10., -drops[d] / 20.);
              g += silent ? pow(10., -(drops[d] + 20.) / 20.) : 1e-5;
              in->data[j] = (smpl_t)(g * utils_lcg_noise(&seed));
            }
            aubio_onset_do(o, in, out);
            if (out->data[0] == 0 || end < drop_at + 1.1)
              continue;
            // the burst it belongs to starts within 50 ms of it
            time = aubio_onset_get_last_s(o);
            burst = (uint_t)floor(time / period + .5);
            if (!silent && (fabs(time - burst * period) > .05 || burst == last))
              continue;
            found++;
            last = burst;
          }
          if (found != (silent ? 0 : 19)) {
            PRINT_ERR(
                "%s, %d Hz, hop %d: %d onsets from 1.1 s after %s of %.0f dB, "
                "expected %d\n",
                methods[m], samplerate, hop_size, found,
                silent ? "music, in noise" : "a drop", drops[d],
                silent ? 0 : 19);
            err = 1;
          }
          del_aubio_onset(o);
        }
    del_fvec(in);
    del_fvec(out);
  }
  return err;
}

// A song 30 dB quieter than the one before, without a reset: from 2 s on, every
// burst is found. kl could miss them for 10 s and more, as the whitening kept the level
// of the loud song. complex, specdiff, mkl and specflux still can.
int test_quiet_song(void) {
  const char_t *methods[] = {"default", "wphase", "kl"};
  const uint_t samplerate = 30000, hop_size = 500, period = 24;
  const uint_t quiet_from = 20 * 24, end = 50 * 24;
  uint_t m, i, j, err = 0;
  fvec_t *in = new_fvec(hop_size), *out = new_fvec(1);
  if (!in || !out)
    return 1;
  for (m = 0; m < sizeof(methods) / sizeof(methods[0]); m++) {
    aubio_onset_t *o = new_aubio_onset(methods[m], 1024, hop_size, samplerate);
    uint_t seed = 1, found = 0;
    if (!o)
      return 1;
    for (i = 0; i < end; i++) {
      double level = .5 * (i < quiet_from ? 1. : pow(10., -30. / 20.));
      for (j = 0; j < hop_size; j++) {
        double t = (double)((i % period) * hop_size + j) / samplerate;
        in->data[j] =
            (smpl_t)((level * exp(-t / .01) + 3e-5) * utils_lcg_noise(&seed));
      }
      aubio_onset_do(o, in, out);
      if (i >= quiet_from + 5 * period && i % period <= 1 && out->data[0] > 0)
        found++;
    }
    if (found != 25) {
      PRINT_ERR("%s: %d of 25 bursts from 2 s after a drop of 30 dB\n",
                methods[m], found);
      err = 1;
    }
    del_aubio_onset(o);
  }
  del_fvec(in);
  del_fvec(out);
  return err;
}

// Noise 50 dB below the song before it is not reported. kl did, 5 times a second.
// phase, energy, complex and wphase still can.
int test_noise_after_a_song(void) {
  const char_t *methods[] = {"default", "specdiff", "kl", "mkl", "specflux"};
  const uint_t samplerate = 30000, hop_size = 500, period = 24;
  const uint_t song = 20 * 24, end = 60 * 24;
  uint_t m, i, j, err = 0;
  fvec_t *in = new_fvec(hop_size), *out = new_fvec(1);
  if (!in || !out)
    return 1;
  for (m = 0; m < sizeof(methods) / sizeof(methods[0]); m++) {
    aubio_onset_t *o = new_aubio_onset(methods[m], 4096, hop_size, samplerate);
    uint_t seed = 1, before = 0, after = 0;
    double low = 0.;
    if (!o)
      return 1;
    for (i = 0; i < end; i++) {
      for (j = 0; j < hop_size; j++) {
        double t = (double)((i % period) * hop_size + j) / samplerate;
        double white = utils_lcg_noise(&seed);
        // falls by 6 dB per octave from 50 Hz up
        low = .99 * low + white;
        in->data[j] = (smpl_t)(2.5e-4 * low +
                               (i < song ? .5 : 0.) * exp(-t / .01) * white);
      }
      aubio_onset_do(o, in, out);
      if (out->data[0] > 0 && i < song)
        before++;
      if (out->data[0] > 0 && i >= song + 5 * period)
        after++;
    }
    if (before < 17 || after > 0) {
      PRINT_ERR("%s: %d onsets in 20 bursts, %d in the noise after them\n",
                methods[m], before, after);
      err = 1;
    }
    del_aubio_onset(o);
  }
  del_fvec(in);
  del_fvec(out);
  return err;
}

// Kicks of 50 Hz without a click, over steady noise 20 dB below them: energy, wphase
// and specdiff find them all. With a short whitening, which gives energy and specdiff
// a better F on music as a whole, they found next to none.
int test_bass_over_noise(void) {
  const char_t *methods[] = {"energy", "wphase", "specdiff"};
  const uint_t samplerate = 30000, hop_size = 500, period = 30, kicks = 40;
  uint_t m, i, j, err = 0;
  fvec_t *in = new_fvec(hop_size), *out = new_fvec(1);
  if (!in || !out)
    return 1;
  for (m = 0; m < sizeof(methods) / sizeof(methods[0]); m++) {
    aubio_onset_t *o = new_aubio_onset(methods[m], 1024, hop_size, samplerate);
    uint_t seed = 1, last = kicks, found = 0;
    if (!o)
      return 1;
    for (i = 0; i < kicks * period; i++) {
      for (j = 0; j < hop_size; j++) {
        double t = (double)((i % period) * hop_size + j) / samplerate;
        in->data[j] = (smpl_t)(.5 * exp(-t / .07) * sin(2. * M_PI * 50. * t) +
                               .05 * utils_lcg_noise(&seed));
      }
      aubio_onset_do(o, in, out);
      if (out->data[0] > 0 && i % period < 5 && i / period != last) {
        found++;
        last = i / period;
      }
    }
    if (found + 1 < kicks) {
      PRINT_ERR("%s: %d of %d kicks over noise\n", methods[m], found, kicks);
      err = 1;
    }
    del_aubio_onset(o);
  }
  del_fvec(in);
  del_fvec(out);
  return err;
}

// what each method does to the spectrum first
int test_method_settings(void) {
  const struct {
    const char_t *method;
    double compression;
    uint_t awhitening;
  } want[] = {
      {"default", 1., 0},       {"hfc", 1., 0},       {"energy", 0., 0},
      {"complex", 1., 1},       {"phase", 0., 0},     {"wphase", 0., 0},
      {"complexdomain", 1., 1}, {"specdiff", 0., 0},  {"kl", 1., 1},
      {"mkl", .02, 1},          {"specflux", 10., 1}, {"superflux", 0., 0},
      {"old_default", 0., 0},
  };
  uint_t i, err = 0;
  for (i = 0; i < sizeof(want) / sizeof(want[0]); i++) {
    aubio_onset_t *o = new_aubio_onset(want[i].method, 1024, 512, 44100);
    if (!o)
      return 1;
    if (fabs(aubio_onset_get_compression(o) - want[i].compression) > 1e-6 ||
        aubio_onset_get_awhitening(o) != want[i].awhitening) {
      PRINT_ERR("%s: compression %f, whitening %f\n", want[i].method,
                aubio_onset_get_compression(o), aubio_onset_get_awhitening(o));
      err = 1;
    }
    del_aubio_onset(o);
  }
  return err;
}

// the thresholds of the default picker
int test_default_picker_thresholds(void) {
  const struct {
    const char_t *method;
    double threshold;
  } want[] = {
      {"default", .058},   {"hfc", .058},          {"energy", .3},
      {"complex", .15},    {"complexdomain", .15}, {"phase", .3},
      {"wphase", .3},      {"specdiff", .3},       {"kl", .28},
      {"mkl", .05},        {"specflux", .18},      {"superflux", 1.},
      {"old_default", .3},
  };
  uint_t i, err = 0;
  for (i = 0; i < sizeof(want) / sizeof(want[0]); i++) {
    aubio_onset_t *o = new_aubio_onset(want[i].method, 1024, 512, 44100);
    if (!o || aubio_onset_set_low_latency(o, 0))
      return 1;
    if (fabs(aubio_onset_get_threshold(o) - want[i].threshold) > 1e-6) {
      PRINT_ERR("%s: expected threshold %.3f, got %f\n", want[i].method,
                want[i].threshold, aubio_onset_get_threshold(o));
      err = 1;
    }
    del_aubio_onset(o);
  }
  return err;
}

// Times that do not fit a uint_t in samples are refused, and the value in
// place is kept. They used to be converted anyway.
int test_times_that_do_not_fit(void) {
  // a power of two, so that 131072 s are exactly 2^32 samples
  const uint_t samplerate = 32768;
  const smpl_t bad[] = {(smpl_t)131072., (smpl_t)1e30, (smpl_t)INFINITY,
                        (smpl_t)NAN};
  // the largest float below 131072
  const smpl_t fits = (smpl_t)131071.9921875;
  aubio_onset_t *o = new_aubio_onset("default", 1024, 512, samplerate);
  uint_t i, ret = 0, err = 0;
  if (!o)
    return 1;
  if (aubio_onset_set_minioi_s(o, fits) || aubio_onset_set_delay_s(o, fits) ||
      aubio_onset_get_minioi(o) != 4294967040u ||
      aubio_onset_get_delay(o) != 4294967040u) {
    PRINT_ERR("the longest time that fits was not taken\n");
    err = 1;
  }
  for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
    EXPECT_LOGGED(ret = aubio_onset_set_minioi_s(o, bad[i]));
    if (ret == 0)
      err = 1;
    EXPECT_LOGGED(ret = aubio_onset_set_minioi_ms(o, bad[i] * 1000));
    if (ret == 0)
      err = 1;
    EXPECT_LOGGED(ret = aubio_onset_set_delay_s(o, bad[i]));
    if (ret == 0)
      err = 1;
    EXPECT_LOGGED(ret = aubio_onset_set_delay_ms(o, bad[i] * 1000));
    if (ret == 0)
      err = 1;
    if (aubio_onset_get_minioi(o) != 4294967040u ||
        aubio_onset_get_delay(o) != 4294967040u) {
      PRINT_ERR("%g s changed the value\n", (double)bad[i]);
      err = 1;
    }
  }
  del_aubio_onset(o);
  return err;
}

// a refused time is logged as the caller gave it, with its unit and the name of
// its setting, and the value in place is kept
int test_refused_time_messages(void) {
  // 131072 s at 32768 Hz are exactly 2^32 samples
  const smpl_t bad[] = {(smpl_t)NAN, (smpl_t)INFINITY, -1., (smpl_t)131072.};
  const struct {
    const char *name, *unit;
    smpl_t per_s;
    uint_t (*set)(aubio_onset_t *o, smpl_t time);
  } settings[] = {{"minioi", "s", 1, aubio_onset_set_minioi_s},
                  {"minioi", "ms", 1000, aubio_onset_set_minioi_ms},
                  {"delay", "s", 1, aubio_onset_set_delay_s},
                  {"delay", "ms", 1000, aubio_onset_set_delay_ms}};
  aubio_onset_t *o = new_aubio_onset("default", 1024, 512, 32768);
  uint_t i, k, ret, err = 0;
  if (!o)
    return 1;
  aubio_onset_set_minioi(o, 1234);
  aubio_onset_set_delay(o, 2345);
  for (k = 0; k < sizeof(settings) / sizeof(settings[0]); k++)
    for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
      const char *unit = settings[k].unit;
      smpl_t time = bad[i] * settings[k].per_s;
      char message[KEPT_LOG_SIZE] = "", why[64], expected[256];
      if (bad[i] > 0 && isfinite(bad[i]))
        snprintf(why, sizeof(why), "fit in 32 bits as samples");
      else
        snprintf(why, sizeof(why), "be 0 %s or more and finite", unit);
      snprintf(expected, sizeof(expected),
               "AUBIO ERROR: onset: %s should %s, got %g %s\n",
               settings[k].name, why, (double)time, unit);
      aubio_log_set_level_function(AUBIO_LOG_ERR, aubio_tests_keep_log,
                                   message);
      ret = settings[k].set(o, time);
      aubio_log_reset();
      if (ret == 0 || strcmp(message, expected) != 0 ||
          aubio_onset_get_minioi(o) != 1234 ||
          aubio_onset_get_delay(o) != 2345) {
        PRINT_ERR("%s of %g %s: %s", settings[k].name, (double)time, unit,
                  message);
        err = 1;
      }
    }
  del_aubio_onset(o);
  return err;
}

// hop i of a loud decaying sine that starts again every half second, at
// 30000 Hz with a hop of 500
static void loud_notes(fvec_t *in, uint_t i) {
  uint_t j;
  for (j = 0; j < in->length; j++) {
    double t = (double)((i % 30) * in->length + j) / 30000.;
    in->data[j] = (smpl_t)(.9 * exp(-t / .05) * sin(2. * M_PI * 440. * t));
  }
}

// runs both objects over the hops from start to end and compares what they
// give. Returns the number of onsets, or -1 if they differ
static sint_t same_onsets(aubio_onset_t *a, aubio_onset_t *b, uint_t start,
                          uint_t end) {
  fvec_t *in = new_fvec(500), *out_a = new_fvec(1), *out_b = new_fvec(1);
  uint_t i;
  sint_t found = 0;
  for (i = start; i < end && found >= 0; i++) {
    loud_notes(in, i);
    aubio_onset_do(a, in, out_a);
    aubio_onset_do(b, in, out_b);
    if (out_a->data[0] > 0)
      found++;
    if (out_a->data[0] != out_b->data[0] ||
        aubio_onset_get_descriptor(a) != aubio_onset_get_descriptor(b))
      found = -1;
  }
  del_fvec(in);
  del_fvec(out_a);
  del_fvec(out_b);
  return found;
}

// a block with a value that no sound has gives what one of zeros gives, then and
// later, also when it is longer than the hop and only its end is broken. At the
// start it was an onset
int test_broken_block(void) {
  const char_t *methods[] = {"hfc", "complex", "superflux"};
  const smpl_t bad[] = {(smpl_t)NAN, (smpl_t)INFINITY, -(smpl_t)INFINITY,
                        (smpl_t)1e30};
  const uint_t hop_size = 500;
  uint_t m, b, hops, i, err = 0;
  fvec_t *out = new_fvec(1), *expected = new_fvec(1);
  if (!out || !expected)
    return 1;
  for (m = 0; m < sizeof(methods) / sizeof(methods[0]); m++)
    for (b = 0; b < sizeof(bad) / sizeof(bad[0]); b++)
      for (hops = 1; hops <= 2; hops++) {
        fvec_t *in = new_fvec(hops * hop_size);
        aubio_onset_t *o = new_aubio_onset(methods[m], 1024, hop_size, 30000);
        aubio_onset_t *ref = new_aubio_onset(methods[m], 1024, hop_size, 30000);
        if (!in || !o || !ref)
          return 1;
        for (i = 0; i < 120; i++) {
          const uint_t broken = i == 0 || i == 30 || i == 31 || i == 75;
          if (i < 10)
            fvec_zeros(in);
          else
            loud_notes(in, i);
          if (broken)
            in->data[(hops - 1) * hop_size + 7] = bad[b];
          aubio_onset_do(o, in, out);
          if (broken)
            fvec_zeros(in);
          aubio_onset_do(ref, in, expected);
          if (out->data[0] != expected->data[0] ||
              aubio_onset_get_descriptor(o) !=
                  aubio_onset_get_descriptor(ref)) {
            PRINT_ERR(
                "%s, %f in hop %u of a block: at block %u the onset is %f "
                "and the descriptor %f, with zeros %f and %f\n",
                methods[m], (double)bad[b], hops, i, (double)out->data[0],
                (double)aubio_onset_get_descriptor(o),
                (double)expected->data[0],
                (double)aubio_onset_get_descriptor(ref));
            err = 1;
            break;
          }
        }
        del_aubio_onset(ref);
        del_aubio_onset(o);
        del_fvec(in);
      }
  del_fvec(expected);
  del_fvec(out);
  return err;
}

// a factor that is not finite or below 0 is refused and changes nothing: an
// infinity would stay in the peak picker's running maximum
int test_refused_compression(void) {
  const char_t *methods[] = {"hfc", "phase", "complex"};
  const smpl_t bad[] = {(smpl_t)NAN, (smpl_t)INFINITY, (smpl_t)-INFINITY, -1.};
  uint_t m, k, ret = 0;
  for (m = 0; m < sizeof(methods) / sizeof(methods[0]); m++) {
    aubio_onset_t *o = new_aubio_onset(methods[m], 1024, 500, 30000);
    aubio_onset_t *ref = new_aubio_onset(methods[m], 1024, 500, 30000);
    smpl_t compression;
    sint_t found;
    if (!o || !ref || same_onsets(o, ref, 0, 60) < 0)
      return 1;
    compression = aubio_onset_get_compression(o);
    for (k = 0; k < sizeof(bad) / sizeof(bad[0]); k++) {
      EXPECT_LOGGED(ret = aubio_onset_set_compression(o, bad[k]));
      if (ret == 0 || aubio_onset_get_compression(o) != compression) {
        PRINT_ERR("%s: compression %f was taken\n", methods[m], bad[k]);
        return 1;
      }
    }
    found = same_onsets(o, ref, 60, 180);
    PRINT_MSG("%s, after refused compressions: %d onsets\n", methods[m], found);
    if (found < 1)
      return 1;
    del_aubio_onset(o);
    del_aubio_onset(ref);
  }
  return 0;
}

// a huge factor is kept as set, the output stays finite, and the onsets come
// back once the factor is put back. The peak picker's running maximum has to
// decay first, which with these methods takes up to 35 s
int test_huge_compression(void) {
  const char_t *methods[] = {"hfc", "phase", "complex"};
  const smpl_t huge[] = {(smpl_t)1e38, (smpl_t)FLT_MAX};
  const uint_t set = 60, put_back = 120, end = 120 + 40 * 60;
  uint_t m, k, i;
  fvec_t *in = new_fvec(500), *out = new_fvec(1);
  if (!in || !out)
    return 1;
  for (m = 0; m < sizeof(methods) / sizeof(methods[0]); m++)
    for (k = 0; k < sizeof(huge) / sizeof(huge[0]); k++) {
      aubio_onset_t *o = new_aubio_onset(methods[m], 1024, 500, 30000);
      smpl_t compression;
      uint_t found = 0;
      if (!o)
        return 1;
      compression = aubio_onset_get_compression(o);
      for (i = 0; i < end && !found; i++) {
        if (i == set && (aubio_onset_set_compression(o, huge[k]) ||
                         aubio_onset_get_compression(o) != huge[k]))
          return 1;
        if (i == put_back && aubio_onset_set_compression(o, compression))
          return 1;
        loud_notes(in, i);
        aubio_onset_do(o, in, out);
        if (!isfinite(out->data[0]) ||
            !isfinite(aubio_onset_get_descriptor(o))) {
          PRINT_ERR("%s, compression %g: output not finite at hop %d\n",
                    methods[m], (double)huge[k], i);
          return 1;
        }
        if (i >= put_back && out->data[0] > 0)
          found = i;
      }
      if (!found) {
        PRINT_ERR("%s: no onsets after compression %g\n", methods[m],
                  (double)huge[k]);
        return 1;
      }
      PRINT_MSG("%s, after compression %g: an onset %d hops later\n",
                methods[m], (double)huge[k], found - put_back);
      del_aubio_onset(o);
    }
  del_fvec(in);
  del_fvec(out);
  return 0;
}

// set_default_parameters also sets back what specflux changes in the
// whitening: as no audio came in between, a later method finds the same as in a
// new object
int test_defaults_after_specflux(void) {
  const char_t *pairs[][2] = {{"kl", "specflux"}, {"specflux", "kl"}};
  uint_t p;
  for (p = 0; p < 2; p++) {
    aubio_onset_t *o = new_aubio_onset(pairs[p][0], 1024, 500, 30000);
    aubio_onset_t *ref = new_aubio_onset(pairs[p][0], 1024, 500, 30000);
    if (!o || !ref || aubio_onset_set_default_parameters(o, pairs[p][1]) ||
        aubio_onset_set_default_parameters(o, pairs[p][0]))
      return 1;
    if (same_onsets(o, ref, 0, 180) < 1) {
      PRINT_ERR("%s after %s differs from a new object\n", pairs[p][0],
                pairs[p][1]);
      return 1;
    }
    del_aubio_onset(o);
    del_aubio_onset(ref);
  }
  return 0;
}
