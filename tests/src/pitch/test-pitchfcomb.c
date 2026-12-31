#define AUBIO_UNSTABLE 1

// this file uses the unstable aubio api, please use aubio_pitch instead
// see src/pitch/pitch.h and tests/src/pitch/test-pitch.c

#include <aubio.h>
#include "utils_tests.h"

// sounds whose lowest harmonics are weak or missing, as those of a low note
// from a small speaker: a harmonic was given, or a pitch between two of them
static int check_harmonics(void) {
  static const struct {
    double freq;
    double amps[8];
  } sounds[] = {
      {110., {0, .3, .3, .2, .1}},     {110., {.05, .4, .1, .2}},
      {196., {0, .3, .2, .2, .1}},     {220., {.1, .1, .4, .1, .1}},
      {98., {.3, .15, .1, .08, .06}},  {440., {.3, .2, .1}},
      {146.8, {.02, .3, .02, .2, .1}},
  };
  aubio_pitchfcomb_t *o = new_aubio_pitchfcomb(2048, 512);
  fvec_t *in = new_fvec(2048), *out = new_fvec(1);
  uint_t s, i, h;
  int failed = 0;
  if (!o || !in || !out)
    return 1;
  for (s = 0; s < sizeof(sounds) / sizeof(sounds[0]); s++) {
    double found;
    for (i = 0; i < in->length; i++) {
      double v = 0;
      for (h = 0; h < 8; h++) {
        v += sounds[s].amps[h] *
             sin(2. * M_PI * sounds[s].freq * (h + 1) * i / 44100. + h * h);
      }
      in->data[i] = (smpl_t)v;
    }
    aubio_pitchfcomb_do(o, in, out);
    found = out->data[0] * 44100. / 2048.;
    if (!(fabs(found / sounds[s].freq - 1) < .01) ||
        !(aubio_pitchfcomb_get_confidence(o) > .7)) {
      PRINT_ERR("sound %d of %f Hz: found %f Hz, confidence %f\n", s,
                sounds[s].freq, found, aubio_pitchfcomb_get_confidence(o));
      failed = 1;
    }
  }
  del_aubio_pitchfcomb(o);
  del_fvec(in);
  del_fvec(out);
  return failed;
}

// noise gets no pitch as long as the tolerance is at its default: a pitch
// was given whatever the sound. At 1 any pitch passes. The confidence stays the
// same, and tells noise from a note
static int check_tolerance(void) {
  aubio_pitchfcomb_t *o = new_aubio_pitchfcomb(2048, 512);
  fvec_t *noise = new_fvec(2048), *out = new_fvec(1);
  uint_t i, frame, refused = 0, passed = 0, n_frames = 50;
  uint_t seed = 1;
  smpl_t confidence;
  int failed = 0;
  if (!o || !noise || !out)
    return 1;
  if (aubio_pitchfcomb_get_tolerance(o) != (smpl_t).5) {
    PRINT_ERR("default tolerance is %f\n", aubio_pitchfcomb_get_tolerance(o));
    failed = 1;
  }
  for (frame = 0; frame < n_frames; frame++) {
    for (i = 0; i < noise->length; i++) {
      seed = (seed * 1103515245u + 12345u) & 0x7fffffffu;
      noise->data[i] = (smpl_t)seed / (smpl_t)0x7fffffff - (smpl_t).5;
    }
    aubio_pitchfcomb_set_tolerance(o, (smpl_t).5);
    aubio_pitchfcomb_do(o, noise, out);
    refused += out->data[0] == 0;
    confidence = aubio_pitchfcomb_get_confidence(o);
    aubio_pitchfcomb_set_tolerance(o, 1);
    aubio_pitchfcomb_do(o, noise, out);
    passed += out->data[0] > 0;
    if (aubio_pitchfcomb_get_confidence(o) != confidence || confidence > .6) {
      PRINT_ERR("noise: confidence %f, then %f\n", confidence,
                aubio_pitchfcomb_get_confidence(o));
      failed = 1;
    }
  }
  if (refused < n_frames * 8 / 10 || passed < n_frames * 9 / 10) {
    PRINT_ERR("of %d frames of noise %d were refused by the default tolerance, "
              "%d passed that of 1\n",
              n_frames, refused, passed);
    failed = 1;
  }
  del_aubio_pitchfcomb(o);
  del_fvec(noise);
  del_fvec(out);
  return failed;
}

// one click in silence has a flat spectrum, whose rounding made peaks with no
// place between the bins
static int check_click(void) {
  aubio_pitchfcomb_t *o = new_aubio_pitchfcomb(2048, 512);
  fvec_t *in = new_fvec(2048), *out = new_fvec(1);
  uint_t i;
  int failed = 0;
  if (!o || !in || !out)
    return 1;
  for (i = 1; i < in->length; i += 3) {
    smpl_t confidence;
    fvec_zeros(in);
    in->data[i] = (smpl_t).5;
    aubio_pitchfcomb_do(o, in, out);
    confidence = aubio_pitchfcomb_get_confidence(o);
    if (!(out->data[0] >= 0 && out->data[0] <= 1024) ||
        !(confidence >= 0 && confidence <= 1)) {
      PRINT_ERR("click at %d: found bin %f, confidence %f\n", i, out->data[0],
                confidence);
      failed = 1;
    }
  }
  del_aubio_pitchfcomb(o);
  del_fvec(in);
  del_fvec(out);
  return failed;
}

// a sound too faint for its spectrum to have a logarithm: its peaks had no place,
// NaN, which was made an integer. Only a sanitizer sees that
static int check_faint(void) {
  aubio_pitchfcomb_t *o = new_aubio_pitchfcomb(2048, 512);
  fvec_t *in = new_fvec(2048), *out = new_fvec(1);
  double amp;
  uint_t i;
  int failed = 0;
  if (!o || !in || !out)
    return 1;
  for (amp = 1e-10; amp > 1e-46; amp /= 10) {
    smpl_t confidence;
    for (i = 0; i < in->length; i++) {
      in->data[i] = (smpl_t)(amp * sin(2. * M_PI * i / 50.));
    }
    aubio_pitchfcomb_do(o, in, out);
    confidence = aubio_pitchfcomb_get_confidence(o);
    // bin 2048 / 50 or nothing
    if (!(out->data[0] == 0 || fabs((double)out->data[0] - 40.96) < .1) ||
        !(confidence >= 0 && confidence <= 1)) {
      PRINT_ERR("a tone of %g: found bin %f, confidence %f\n", amp,
                out->data[0], confidence);
      failed = 1;
    }
  }
  del_aubio_pitchfcomb(o);
  del_fvec(in);
  del_fvec(out);
  return failed;
}

// an input longer than the object was made for is refused: it ran past the end
// of its buffers. The object goes on as before
static int check_wrong_length(void) {
  const uint_t lengths[] = {2049, 2050, 9000};
  uint_t k, i;
  int failed = 0;
  smpl_t expected, confidence;
  aubio_pitchfcomb_t *o = new_aubio_pitchfcomb(2048, 512);
  fvec_t *full = new_fvec(2048), *out = new_fvec(1);
  if (!o || !full || !out)
    return 1;
  for (i = 0; i < full->length; i++) {
    full->data[i] = (smpl_t)(.5 * sin(2. * M_PI * i / 50.));
  }
  aubio_pitchfcomb_do(o, full, out);
  expected = out->data[0];
  confidence = aubio_pitchfcomb_get_confidence(o);
  if (!(expected > 0)) {
    PRINT_ERR("a tone: found nothing\n");
    failed = 1;
  }
  for (k = 0; k < sizeof(lengths) / sizeof(lengths[0]); k++) {
    fvec_t empty = {0, NULL}, *in = lengths[k] ? new_fvec(lengths[k]) : &empty;
    if (!in)
      return 1;
    for (i = 0; i < in->length; i++) {
      in->data[i] = full->data[i % full->length];
    }
    EXPECT_LOGGED(aubio_pitchfcomb_do(o, in, out));
    if (out->data[0] != 0 || aubio_pitchfcomb_get_confidence(o) != 0) {
      PRINT_ERR("an input of %d: found %f, confidence %f\n", lengths[k],
                out->data[0], aubio_pitchfcomb_get_confidence(o));
      failed = 1;
    }
    aubio_pitchfcomb_do(o, full, out);
    if (out->data[0] != expected ||
        aubio_pitchfcomb_get_confidence(o) != confidence) {
      PRINT_ERR("after an input of %d: found %f, not %f\n", lengths[k],
                out->data[0], expected);
      failed = 1;
    }
    if (in != &empty)
      del_fvec(in);
  }
  del_aubio_pitchfcomb(o);
  del_fvec(full);
  del_fvec(out);
  return failed;
}

int main(void) {
  int failed = 0;
  uint_t i = 0;
  uint_t win_s = 1024;      // window size
  uint_t hop_s = win_s / 4; // hop size
  // create some vectors
  fvec_t *in = new_fvec(hop_s); // input buffer
  fvec_t *out = new_fvec(1);    // output candidates
  // create pitch object
  aubio_pitchfcomb_t *o = new_aubio_pitchfcomb(win_s, hop_s);

  while (i < 10) {
    aubio_pitchfcomb_do(o, in, out);
    i++;
  };

  del_aubio_pitchfcomb(o);
  del_fvec(out);
  del_fvec(in);
  failed |= check_harmonics();
  failed |= check_click();
  failed |= check_faint();
  failed |= check_tolerance();
  failed |= check_wrong_length();
  aubio_cleanup();
  return failed;
}
