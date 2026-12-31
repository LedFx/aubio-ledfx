#include <aubio.h>
#include "utils_tests.h"
#include "test_signal.h"
#include <stdint.h>
#include "tempo/tempo_priv.h"

int test_wrong_params(void);
int test_hop_larger_than_win_message(void);
int test_small_step(uint_t win_size, uint_t hop_size, uint_t samplerate);
int test_past_2_32_samples(void);
int test_gapped_clicks(uint_t win_size, uint_t hop_size, uint_t samplerate,
                       smpl_t hold);
int test_complexdomain(void);
int test_prior(void);
int test_fast_response(void);
int test_phase(uint_t win_size, uint_t hop_size, uint_t samplerate);

/* what the tests below run on */
static const char_t *tracker = "default";

int main(void) {
  PRINT_MSG("running the built-in tests\n");
  return test_wrong_params();
}

// the beat tracker over the test signal (test_signal.h)
static int test_on_signal(void) {
  uint_t err = 0;
  uint_t samplerate = TEST_SIGNAL_SAMPLERATE;
  uint_t win_size = 1024; // window size
  uint_t hop_size = win_size / 4;
  uint_t n_frames = 0, read = 0, pos = 0;

  // create some vectors
  fvec_t *in = new_fvec(hop_size); // input audio buffer
  fvec_t *out = new_fvec(1);       // output position

  // create tempo object
  aubio_tempo_t *o = new_aubio_tempo("default", win_size, hop_size, samplerate);

  if (!o) {
    err = 1;
    goto beach_tempo;
  }

  do {
    // put some fresh data in input vector
    test_signal_do(in, &pos, &read);
    // execute tempo
    aubio_tempo_do(o, in, out);
    // do something with the beats
    if (out->data[0] != 0) {
      PRINT_MSG("beat at %.3fms, %.3fs, frame %d, %.2f bpm "
                "with confidence %.2f\n",
                aubio_tempo_get_last_ms(o), aubio_tempo_get_last_s(o),
                aubio_tempo_get_last(o), aubio_tempo_get_bpm(o),
                aubio_tempo_get_confidence(o));
    }
    n_frames += read;
  } while (read == hop_size);

  PRINT_MSG("read %.2fs, %d frames at %dHz (%d blocks)\n",
            n_frames * 1. / samplerate, n_frames, samplerate,
            n_frames / hop_size);

  // clean up memory
  del_aubio_tempo(o);
beach_tempo:
  del_fvec(in);
  del_fvec(out);
  aubio_cleanup();

  return err;
}

int test_wrong_params(void) {
  uint_t win_size = 1024;
  uint_t hop_size = 256;
  uint_t samplerate = 44100;
  aubio_tempo_t *t;
  fvec_t *in, *out;
  uint_t i;

  // test wrong method fails
  EXPECT_LOGGED(if (new_aubio_tempo("undefined", win_size, hop_size,
                                    samplerate)) return 1);

  // no method
  EXPECT_LOGGED(
      if (new_aubio_tempo(NULL, win_size, hop_size, samplerate)) return 1);

  // test hop > win fails
  EXPECT_LOGGED(
      if (new_aubio_tempo("default", hop_size, win_size, samplerate)) return 1);
  if (test_hop_larger_than_win_message())
    return 1;

  // test null hop_size fails
  EXPECT_LOGGED(
      if (new_aubio_tempo("default", win_size, 0, samplerate)) return 1);

  // test 1 buf_size fails
  EXPECT_LOGGED(if (new_aubio_tempo("default", 1, 1, samplerate)) return 1);

  // test null samplerate fails
  EXPECT_LOGGED(
      if (new_aubio_tempo("default", win_size, hop_size, 0)) return 1);

  // test 6 s of more hops than a vector holds, then than a uint_t holds
  EXPECT_LOGGED(if (new_aubio_tempo("default", 32, 1, 357913942)) return 1);
  EXPECT_LOGGED(if (new_aubio_tempo("default", 32, 1, 722546000)) return 1);

  // test short sizes workaround
  t = new_aubio_tempo("default", 2048, 2048, 500);
  if (!t)
    return 1;

  del_aubio_tempo(t);

  // a hop of a quarter of the samplerate or more leaves a step of 3
  // detection frames: more beats fall in one step than o->out holds
  tracker = "specflux";
  if (test_small_step(4096, 4096, 8000))
    return 1;
  if (test_small_step(1024, 512, 1000))
    return 1;
  tracker = "default";
  if (test_small_step(4096, 4096, 8000))
    return 1;
  if (test_small_step(1024, 512, 1000))
    return 1;

  // a window of 12 days: the bins where the bands end are past the spectrum,
  // and do not fit a uint_t before they are limited to it, which a sanitizer
  // (float-cast-overflow) reports
  t = new_aubio_tempo("default", 1u << 20, 512, 1);
  if (!t)
    return 1;
  del_aubio_tempo(t);

  if (test_past_2_32_samples())
    return 1;
  for (i = 0; i < 2; i++) {
    tracker = i ? "specflux" : "default";
    if (test_gapped_clicks(4096, 500, 30000, 0) ||
        test_gapped_clicks(1024, 512, 44100, 0) ||
        test_gapped_clicks(2048, 1024, 48000, 0) ||
        test_gapped_clicks(4096, 500, 30000, 2) ||
        test_gapped_clicks(1024, 512, 44100, 2) ||
        test_gapped_clicks(2048, 1024, 48000, 2))
      return 1;
    if (test_phase(4096, 500, 30000) || test_phase(1024, 512, 44100) ||
        test_phase(2048, 1024, 48000))
      return 1;
  }

  if (test_complexdomain())
    return 1;

  if (test_prior())
    return 1;
  if (test_fast_response())
    return 1;

  t = new_aubio_tempo("default", win_size, hop_size, samplerate);
  if (!t)
    return 1;

  in = new_fvec(hop_size);
  out = new_fvec(1);

  // up to step = (next_power_of_two(5.8 * samplerate / hop_size ) / 4 )
  for (i = 0; i < 256 + 1; i++) {
    aubio_tempo_do(t, in, out);
    PRINT_MSG("beat at %.3fms, %.3fs, frame %d, %.2f bpm "
              "with confidence %.2f, was tatum %d\n",
              aubio_tempo_get_last_ms(t), aubio_tempo_get_last_s(t),
              aubio_tempo_get_last(t), aubio_tempo_get_bpm(t),
              aubio_tempo_get_confidence(t), aubio_tempo_was_tatum(t));
  }

  del_aubio_tempo(t);
  del_fvec(in);
  del_fvec(out);

  return test_on_signal();
}

static char_t tempo_last_error[256];

static void tempo_keep_error(sint_t level, const char_t *message, void *data) {
  (void)level;
  (void)data;
  strncpy(tempo_last_error, message, sizeof(tempo_last_error) - 1);
  tempo_last_error[sizeof(tempo_last_error) - 1] = '\0';
}

// the error named the window size as the hop size and the other way round
int test_hop_larger_than_win_message(void) {
  aubio_tempo_t *t;
  tempo_last_error[0] = '\0';
  aubio_log_set_level_function(AUBIO_LOG_ERR, tempo_keep_error, NULL);
  t = new_aubio_tempo("default", 256, 1024, 44100);
  aubio_log_reset();
  if (t) {
    del_aubio_tempo(t);
    return 1;
  }
  if (!strstr(tempo_last_error,
              "hop size (1024) is larger than window size (256)")) {
    PRINT_ERR("unexpected error message: %s", tempo_last_error);
    return 1;
  }
  return 0;
}

// clicks four times a second over a tone, 200 hops: the beat tracker wrote
// more beats than its step-long output holds, and aubio_tempo_do read them
// back (heap-buffer-overflow under AddressSanitizer)
int test_small_step(uint_t win_size, uint_t hop_size, uint_t samplerate) {
  uint_t i, j, n = 0, beats = 0;
  uint_t click = samplerate / 4;
  aubio_tempo_t *t = new_aubio_tempo(tracker, win_size, hop_size, samplerate);
  fvec_t *in = new_fvec(hop_size);
  fvec_t *out = new_fvec(1);
  if (!t || !in || !out)
    return 1;
  for (i = 0; i < 200; i++) {
    for (j = 0; j < hop_size; j++, n++) {
      in->data[j] = (smpl_t)(0.3 * sin(2. * M_PI * 220. * n / samplerate));
      if (n % click == 0)
        in->data[j] += (smpl_t)0.9;
    }
    aubio_tempo_do(t, in, out);
    if (out->data[0] != 0)
      beats++;
  }
  PRINT_MSG("tempo(%s, %d, %d, %d): %d beats, %.2f bpm\n", tracker, win_size,
            hop_size, samplerate, beats, aubio_tempo_get_bpm(t));
  del_aubio_tempo(t);
  del_fvec(in);
  del_fvec(out);
  return 0;
}

// The sample counts were 32 bit: past 2^32 samples (39.8 hours at 30000 Hz)
// the time of the last beat went back to 0. The count is moved to 1000 hops
// before the wrap.
int test_past_2_32_samples(void) {
  const uint_t win_size = 4096, hop_size = 4000, samplerate = 30000;
  const uint_t period = 8;  // a click every 8 hops, 56 bpm
  const uint_t span = 1000; // hops on each side of the wrap
  uint_t i, j, beats = 0, err = 0;
  uint32_t seed = 1;
  smpl_t last_s;
  aubio_tempo_t *t = new_aubio_tempo("default", win_size, hop_size, samplerate);
  fvec_t *quiet = new_fvec(hop_size);
  fvec_t *click = new_fvec(hop_size);
  fvec_t *out = new_fvec(1);
  if (!t || !quiet || !click || !out)
    return 1;
  for (j = 0; j < hop_size; j++) {
    seed = seed * 1664525u + 1013904223u;
    quiet->data[j] = (smpl_t)(2e-3 * ((seed >> 8) / 16777216. - .5));
    click->data[j] = quiet->data[j];
    if (j >= 100 && j < 400) {
      click->data[j] += (smpl_t)(.5 - .5 * cos(2. * M_PI * (j - 100) / 300.));
    }
  }
  aubio_tempo_skip(t, ((uint64_t)1 << 32) - (uint64_t)span * hop_size - 1234);
  for (i = 0; i < 2 * span; i++) {
    aubio_tempo_do(t, (i % period == 0) ? click : quiet, out);
    if (out->data[0] != 0 && i >= span)
      beats++;
  }
  last_s = aubio_tempo_get_last_s(t);
  PRINT_MSG("past 2^32 samples: %d beats in the %d hops after, last at "
            "%.2fs, %.2f bpm\n",
            beats, span, last_s, aubio_tempo_get_bpm(t));
  if (beats == 0) {
    PRINT_ERR("no beats past 2^32 samples\n");
    err = 1;
  }
  if (last_s < (smpl_t)(4294967296. / samplerate)) {
    PRINT_ERR("aubio_tempo_get_last_s wrapped: %.2fs\n", last_s);
    err = 1;
  }
  del_aubio_tempo(t);
  del_fvec(quiet);
  del_fvec(click);
  del_fvec(out);
  return err;
}

// 30 ms clicks at 120 bpm with digital silence between them, the first at
// 0.5 s, then 4 s of silence. The silence gate tested only the hop of each
// beat, and beats come a few milliseconds early: every beat fell in the
// silent hop before its click and was dropped (0 of 23 at 30000/500), while
// aubio_tempo_get_last moved on regardless. Once the clicks stop, the beats go
// on for the hold.
int test_gapped_clicks(uint_t win_size, uint_t hop_size, uint_t samplerate,
                       smpl_t hold) {
  uint_t j, n = 0, clicks = 0, beats = 0, ghosts = 0, after = 0;
  uint_t period = samplerate / 2, first = samplerate / 2;
  uint_t len = 12 * samplerate, end = 16 * samplerate;
  uint_t click_len = 3 * samplerate / 100;
  uint_t last;
  aubio_tempo_t *t = new_aubio_tempo(tracker, win_size, hop_size, samplerate);
  fvec_t *in = new_fvec(hop_size);
  fvec_t *out = new_fvec(1);
  int err = 0;
  if (!t || !in || !out || aubio_tempo_set_hold_s(t, hold))
    return 1;
  last = aubio_tempo_get_last(t);
  while (n + hop_size <= end) {
    for (j = 0; j < hop_size; j++, n++) {
      in->data[j] = 0.;
      if (n >= first && n < len) {
        uint_t k = (n - first) % period;
        if (k == 0)
          clicks++;
        if (k < click_len) {
          smpl_t s = (smpl_t)k / samplerate;
          in->data[j] =
              (smpl_t)(0.5 * sin(2. * M_PI * 1000. * s) * exp(-s / 0.005));
        }
      }
    }
    aubio_tempo_do(t, in, out);
    if (out->data[0] != 0) {
      beats++;
      if (n > len)
        after++;
    } else if (aubio_tempo_get_last(t) != last) {
      ghosts++;
    }
    last = aubio_tempo_get_last(t);
  }
  PRINT_MSG(
      "tempo(%s, %d, %d, %d), hold %.0f s, on gapped clicks: %d beats for "
      "%d clicks, %d once they stop, %d last beats moved without a beat, "
      "%.2f bpm\n",
      tracker, win_size, hop_size, samplerate, hold, beats, clicks, after,
      ghosts, aubio_tempo_get_bpm(t));
  // the first two seconds or so go to finding the tempo
  if (beats + 5 < clicks) {
    PRINT_ERR("only %d beats for %d clicks\n", beats, clicks);
    err = 1;
  }
  if (ghosts) {
    PRINT_ERR("aubio_tempo_get_last moved %d times without a beat\n", ghosts);
    err = 1;
  }
  // the beat due one period after the last click can still be reported, and
  // with the hold those of 2 s from that click on
  if (hold > 0 ? after < 3 || after > 4 : after > 1) {
    PRINT_ERR("%d beats once the clicks stopped\n", after);
    err = 1;
  }
  del_aubio_tempo(t);
  del_fvec(in);
  del_fvec(out);
  return err;
}

// "complexdomain" is another name of "complex", but had no latency of its own:
// its beats came with the latency of "specflux"
int test_complexdomain(void) {
  uint_t samplerate = 30000, hop_size = 500, i, j, n = 0, beats = 0;
  aubio_tempo_t *a = new_aubio_tempo("complex", 4096, hop_size, samplerate);
  aubio_tempo_t *b =
      new_aubio_tempo("complexdomain", 4096, hop_size, samplerate);
  fvec_t *in = new_fvec(hop_size);
  fvec_t *oa = new_fvec(1), *ob = new_fvec(1);
  int err = 0;
  if (!a || !b || !in || !oa || !ob)
    return 1;
  for (i = 0; i < 16 * samplerate / hop_size; i++) {
    for (j = 0; j < hop_size; j++, n++) {
      double s = (double)(n % (samplerate / 2)) / samplerate;
      in->data[j] =
          (smpl_t)(0.5 * sin(2. * M_PI * 1000. * s) * exp(-s / 0.005));
    }
    aubio_tempo_do(a, in, oa);
    aubio_tempo_do(b, in, ob);
    beats += oa->data[0] != 0;
    if (oa->data[0] != ob->data[0] ||
        aubio_tempo_get_last(a) != aubio_tempo_get_last(b)) {
      PRINT_ERR("complexdomain differs from complex at hop %d\n", i);
      err = 1;
      break;
    }
  }
  if (!err && beats < 20) {
    PRINT_ERR("complex: only %d beats\n", beats);
    err = 1;
  }
  del_aubio_tempo(a);
  del_aubio_tempo(b);
  del_fvec(in);
  del_fvec(oa);
  del_fvec(ob);
  return err;
}

// noise bursts at bpm, every other one at weak times the level, as a tempo
// object at 30000/500/4096 reads them after 20 s; prior > 0 sets the prior
static smpl_t accented_bpm(const char_t *method, double bpm, double weak,
                           double prior) {
  uint_t samplerate = 30000, hop_size = 500, i, j, n = 0, k, seed = 1;
  double burst = samplerate / 50., period = 60. * samplerate / bpm;
  smpl_t found;
  aubio_tempo_t *t = new_aubio_tempo(method, 4096, hop_size, samplerate);
  fvec_t *in = new_fvec(hop_size);
  fvec_t *out = new_fvec(1);
  if (!t || !in || !out)
    return -1;
  if (prior > 0 && aubio_tempo_set_prior(t, (smpl_t)prior, 1))
    return -1;
  for (i = 0; i < 20 * samplerate / hop_size; i++) {
    for (j = 0; j < hop_size; j++, n++) {
      double since, noise;
      k = (uint_t)floor(n / period);
      since = n - floor(k * period + .5);
      in->data[j] = 0.;
      if (since >= 0 && since < burst) {
        seed = seed * 1103515245u + 12345u;
        noise = ((seed >> 8) & 0xffff) / 32768. - 1.;
        in->data[j] = (smpl_t)(noise * exp(-since / (0.004 * samplerate)) *
                               (k % 2 ? weak : 1.));
      }
    }
    aubio_tempo_do(t, in, out);
  }
  found = aubio_tempo_get_bpm(t);
  del_aubio_tempo(t);
  del_fvec(in);
  del_fvec(out);
  return found;
}

// the tempo prior was fixed at 120 bpm: 174 bpm with a weaker backbeat read
// 87, and 85 bpm with a strong half-beat read 170
int test_prior(void) {
  static const char_t *methods[] = {"default", "specflux"};
  smpl_t found;
  uint_t i;
  aubio_tempo_t *t = new_aubio_tempo("default", 4096, 500, 30000);
  if (!t)
    return 1;
  if (aubio_tempo_get_prior(t) != 120. || aubio_tempo_get_prior_width(t) != 1.)
    return 1;
  // out of the range of periods, or not positive
  EXPECT_LOGGED(if (!aubio_tempo_set_prior(t, 0., 1.)) return 1);
  EXPECT_LOGGED(if (!aubio_tempo_set_prior(t, 20., 1.)) return 1);
  EXPECT_LOGGED(if (!aubio_tempo_set_prior(t, 5000., 1.)) return 1);
  EXPECT_LOGGED(if (!aubio_tempo_set_prior(t, 90, 0)) return 1);
  if (aubio_tempo_get_prior(t) != 120.)
    return 1;
  if (aubio_tempo_set_prior(t, 90, (smpl_t).5))
    return 1;
  if (aubio_tempo_get_prior(t) != 90 || aubio_tempo_get_prior_width(t) != .5)
    return 1;
  del_aubio_tempo(t);

  for (i = 0; i < 2; i++) {
    found = accented_bpm(methods[i], 174., .3, 0.);
    PRINT_MSG("%s, 174 bpm, weak backbeat: %.2f bpm\n", methods[i], found);
    if (!(fabs(found - 87.) <= 2.))
      return 1;
    found = accented_bpm(methods[i], 174., .3, 170.);
    PRINT_MSG("%s, 174 bpm, weak backbeat, prior at 170: %.2f bpm\n",
              methods[i], found);
    if (!(fabs(found - 174.) <= 3.))
      return 1;
  }
  /* where the hits are this much alike, each is a beat to "default" */
  found = accented_bpm("specflux", 170., .7, 90.);
  PRINT_MSG("85 bpm, strong half-beat, prior at 90: %.2f bpm\n", found);
  if (!(fabs(found - 85.) <= 2.))
    return 1;
  return 0;
}

// fast_response is on by default (off in 0.5.1 only), can be turned off,
// and can only change before the first hop
int test_fast_response(void) {
  aubio_tempo_t *t = new_aubio_tempo("default", 4096, 500, 30000);
  fvec_t *in = new_fvec(500);
  fvec_t *out = new_fvec(1);
  if (!t || !in || !out)
    return 1;
  if (aubio_tempo_get_fast_response(t) != 1)
    return 1;
  if (aubio_tempo_set_prior(t, 90., 1.))
    return 1;
  if (aubio_tempo_set_fast_response(t, 0))
    return 1;
  if (aubio_tempo_get_fast_response(t) != 0)
    return 1;
  if (aubio_tempo_get_prior(t) != 90.)
    return 1;
  aubio_tempo_do(t, in, out);
  EXPECT_LOGGED(if (!aubio_tempo_set_fast_response(t, 1)) return 1);
  if (aubio_tempo_get_fast_response(t) != 0)
    return 1;
  del_aubio_tempo(t);
  del_fvec(in);
  del_fvec(out);
  return 0;
}

// the beat phase: 0 before any tempo and in silence, in [0, 1), the pulse is
// max(cos(2 pi phase), 0), and on clicks at 120 bpm it is near 0 at the end
// of each hop a click starts in, once the tempo is found
int test_phase(uint_t win_size, uint_t hop_size, uint_t samplerate) {
  uint_t j, n = 0, period = samplerate / 2, clicks = 0, near = 0;
  uint_t click_len = 3 * samplerate / 100;
  aubio_tempo_t *t = new_aubio_tempo(tracker, win_size, hop_size, samplerate);
  fvec_t *in = new_fvec(hop_size);
  fvec_t *out = new_fvec(1);
  int err = 0;
  if (!t || !in || !out)
    return 1;
  aubio_tempo_do(t, in, out);
  if (aubio_tempo_get_phase(t) != 0 || aubio_tempo_get_pulse(t) != 0)
    return 1;
  while (n + hop_size <= 16 * samplerate) {
    uint_t onset = 0;
    double ph, d;
    for (j = 0; j < hop_size; j++, n++) {
      uint_t k = n % period;
      in->data[j] = 0.;
      if (n < 12 * samplerate && k < click_len) {
        double s = (double)k / samplerate;
        in->data[j] =
            (smpl_t)(0.5 * sin(2. * M_PI * 1000. * s) * exp(-s / 0.005));
        if (k == 0)
          onset = 1;
      }
    }
    aubio_tempo_do(t, in, out);
    ph = aubio_tempo_get_phase(t);
    if (ph < 0 || ph >= 1) {
      PRINT_ERR("phase %f out of [0, 1)\n", ph);
      err = 1;
    }
    d = cos(2. * M_PI * ph);
    // both 0: no phase, before the tempo is found or in silence
    if ((ph != 0 || aubio_tempo_get_pulse(t) != 0) &&
        fabs(aubio_tempo_get_pulse(t) - (d > 0 ? d : 0)) > 1e-5) {
      PRINT_ERR("pulse %f for phase %f\n", aubio_tempo_get_pulse(t), ph);
      err = 1;
    }
    if (onset && n > 6 * samplerate) {
      clicks++;
      d = ph > .5 ? 1. - ph : ph;
      if (d < .1)
        near++;
    }
  }
  PRINT_MSG("tempo(%s, %d, %d, %d): phase within 0.1 of the beat at %d of %d "
            "clicks, %.2f bpm\n",
            tracker, win_size, hop_size, samplerate, near, clicks,
            aubio_tempo_get_bpm(t));
  if (near + 1 < clicks)
    err = 1;
  del_aubio_tempo(t);
  del_fvec(in);
  del_fvec(out);
  return err;
}
