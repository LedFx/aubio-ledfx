#include <aubio.h>
#include "utils_tests.h"

// run a sine through a pitch object, return the confidence after the last
// frame (by then the buffer holds only the tone) and the pitch found
static smpl_t
confidence_on_sine (const char_t * method, uint_t win_s, uint_t hop_s,
    uint_t samplerate, smpl_t freq, smpl_t * found)
{
  uint_t n, i, t = 0;
  smpl_t conf = -1.;
  fvec_t *input = new_fvec (hop_s);
  fvec_t *out = new_fvec (1);
  aubio_pitch_t *o = new_aubio_pitch (method, win_s, hop_s, samplerate);
  if (!input || !out || !o) return -1.;
  for (n = 0; n < 4 * win_s / hop_s + 4; n++) {
    for (i = 0; i < hop_s; i++, t++) {
      input->data[i] = (smpl_t)(.5 * sin (2. * M_PI * freq * t / samplerate));
    }
    aubio_pitch_do (o, input, out);
    conf = aubio_pitch_get_confidence (o);
  }
  *found = out->data[0];
  del_aubio_pitch (o);
  del_fvec (out);
  del_fvec (input);
  return conf;
}

static int
test_confidence (void)
{
  smpl_t found = 0., conf;
  // aubio#167: yinfft's confidence read yin[0] whenever the period was
  // longer than samplerate / 1300 Hz, and was 0 for every note below that
  conf = confidence_on_sine ("yinfft", 4096, 735, 44100, 440., &found);
  if (conf < .9 || conf > 1. || fabs (found - 440.) > 2.) {
    PRINT_ERR ("yinfft on 440 Hz: found %f Hz, confidence %f\n", found, conf);
    return 1;
  }
  // specacf's confidence was its tolerance, 0.85 whatever the input
  conf = confidence_on_sine ("specacf", 2048, 512, 44100, 440., &found);
  if (conf < .9 || conf > 1. || fabs (found - 440.) > 2.) {
    PRINT_ERR ("specacf on 440 Hz: found %f Hz, confidence %f\n", found, conf);
    return 1;
  }
  // aubio#255, aubio#414: the period of a high note is not a whole number of
  // samples, and yinfft returned a sub-multiple of it (3000 Hz gave 1000 Hz,
  // 5000 Hz gave 833 Hz)
  {
    const smpl_t high[] = { 2500., 3000., 5000. };
    uint_t i;
    for (i = 0; i < sizeof(high) / sizeof(high[0]); i++) {
      confidence_on_sine ("yinfft", 4096, 735, 44100, high[i], &found);
      if (fabs (12. * log2 (found / high[i])) > .5) {
        PRINT_ERR ("yinfft on %.0f Hz: found %f Hz\n", high[i], found);
        return 1;
      }
    }
  }
  conf = confidence_on_sine ("specacf", 2048, 512, 44100, 0., &found);
  if (conf != 0.) {
    PRINT_ERR ("specacf on silence: confidence %f\n", conf);
    return 1;
  }
  return 0;
}

int main (void)
{
  // 1. allocate some memory
  uint_t n = 0; // frame counter
  uint_t win_s = 1024; // window size
  uint_t hop_s = win_s / 4; // hop size
  uint_t samplerate = 44100; // samplerate
  // create some vectors
  fvec_t *input = new_fvec (hop_s); // input buffer
  fvec_t *out = new_fvec (1); // output candidates
  // create pitch object
  aubio_pitch_t *o = new_aubio_pitch ("default", win_s, hop_s, samplerate);

  // 2. do something with it
  while (n < 100) {
    // get `hop_s` new samples into `input`
    // ...
    // exectute pitch
    aubio_pitch_do (o, input, out);
    // do something with output candidates
    // ...
    n++;
  };

  // 3. clean up memory
  del_aubio_pitch (o);
  del_fvec (out);
  del_fvec (input);
  aubio_cleanup ();

  EXPECT_LOGGED(if (new_aubio_pitch(0, win_s, hop_s, samplerate)) return 1);
  EXPECT_LOGGED(if (new_aubio_pitch("unknown", win_s, hop_s, samplerate)) return 1);
  EXPECT_LOGGED(if (new_aubio_pitch("default", win_s,     0, samplerate)) return 1);
  EXPECT_LOGGED(if (new_aubio_pitch("default",     0, hop_s, samplerate)) return 1);
  EXPECT_LOGGED(if (new_aubio_pitch("default", hop_s, win_s, samplerate)) return 1);
  EXPECT_LOGGED(if (new_aubio_pitch("default", win_s, hop_s,          0)) return 1);
  // yin needs a difference function of at least one lag
  EXPECT_LOGGED(if (new_aubio_pitch("yin", 1, 1, samplerate)) return 1);
  // mcomb's adaptive threshold reads 16 bins around each spectral bin
  EXPECT_LOGGED(if (new_aubio_pitch("mcomb", 16, 16, samplerate)) return 1);
  // the smallest buffer yin and mcomb accept runs (under ASan in CI)
  {
    const char_t *methods[] = { "yin", "mcomb" };
    // 32: mcomb's phase vocoder needs a power of two with ooura
    const uint_t sizes[] = { 2, 32 };
    uint_t m, i;
    for (m = 0; m < 2; m++) {
      fvec_t *in = new_fvec (sizes[m]);
      fvec_t *cand = new_fvec (1);
      o = new_aubio_pitch (methods[m], sizes[m], sizes[m], samplerate);
      if (!in || !cand || !o) return 1;
      for (i = 0; i < sizes[m]; i++) in->data[i] = (smpl_t)(i % 3) - 1;
      aubio_pitch_do (o, in, cand);
      aubio_pitch_do (o, in, cand);
      del_aubio_pitch (o);
      del_fvec (cand);
      del_fvec (in);
    }
  }

  o = new_aubio_pitch("default", win_s, hop_s, samplerate);

  if (aubio_pitch_set_unit(o, "freq")) return 1;
  if (aubio_pitch_set_unit(o, "hertz")) return 1;
  if (aubio_pitch_set_unit(o, "Hertz")) return 1;
  if (aubio_pitch_set_unit(o, "Hz")) return 1;
  if (aubio_pitch_set_unit(o, "f0")) return 1;
  if (aubio_pitch_set_unit(o, "midi")) return 1;
  if (aubio_pitch_set_unit(o, "cent")) return 1;
  if (aubio_pitch_set_unit(o, "bin")) return 1;
  EXPECT_LOGGED(if (!aubio_pitch_set_unit(o, "unknown")) return 1);

  if (aubio_pitch_set_tolerance(o, (smpl_t)0.3)) return 1;
  // a non-finite tolerance is rejected and the previous one kept
  EXPECT_LOGGED(if (!aubio_pitch_set_tolerance(o, (smpl_t)NAN)) return 1);
  EXPECT_LOGGED(if (!aubio_pitch_set_tolerance(o, (smpl_t)INFINITY)) return 1);
  if (aubio_pitch_get_tolerance(o) != (smpl_t)0.3) return 1;
  if (aubio_pitch_set_silence(o, 0)) return 1;
  if (aubio_pitch_set_silence(o, -200)) return 1;
  EXPECT_LOGGED(if (!aubio_pitch_set_silence(o, -300)) return 1);
  del_aubio_pitch(o);

  // fft based might fail with non power of 2
  EXPECT_LOGGED_UNLESS(o = new_aubio_pitch("yinfft", win_s + 1, hop_s, samplerate), o);
  if (o) del_aubio_pitch(o);
  EXPECT_LOGGED_UNLESS(o = new_aubio_pitch("yinfast", win_s + 1, hop_s, samplerate), o);
  if (o) del_aubio_pitch(o);
  EXPECT_LOGGED_UNLESS(o = new_aubio_pitch("fcomb", win_s + 1, hop_s, samplerate), o);
  if (o) del_aubio_pitch(o);
  EXPECT_LOGGED_UNLESS(o = new_aubio_pitch("mcomb", win_s + 1, hop_s, samplerate), o);
  if (o) del_aubio_pitch(o);
  EXPECT_LOGGED_UNLESS(o = new_aubio_pitch("specacf", win_s + 1, hop_s, samplerate), o);
  if (o) del_aubio_pitch(o);

  if (test_confidence()) return 1;

  return 0;
}
