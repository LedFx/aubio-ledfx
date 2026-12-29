#define AUBIO_UNSTABLE 1

#include <aubio.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include "utils_tests.h"

// not in a public header; defined in src/tempo/beattracking.c
uint_t fvec_gettimesig(fvec_t *acf, uint_t acflen, uint_t gp);

// Every period that fits must stay inside acf (aubio#434): a long period
// used to read up to 6 * gp + 1. Run under AddressSanitizer
// (build.yml) to catch a regression.
static int test_gettimesig(void) {
  uint_t len = 64, gp, ts;
  fvec_t *acf = new_fvec(len);
  fvec_set_all(acf, 1.);
  for (gp = 0; gp < len; gp++) {
    ts = fvec_gettimesig(acf, len, gp);
    if (ts != 3 && ts != 4)
      return 1;
  }
  // energy at 3 periods wins, at 4 periods loses
  fvec_zeros(acf);
  acf->data[30] = 1.;
  if (fvec_gettimesig(acf, len, 10) != 3)
    return 1;
  fvec_zeros(acf);
  acf->data[40] = 1.;
  if (fvec_gettimesig(acf, len, 10) != 4)
    return 1;
  del_fvec(acf);
  return 0;
}

// frames with NaN, infinity and huge values, given to the tracker directly:
// the period stays a number, and good frames find the tempo again. In the
// three bad frames of each case the period used to become NaN, which was then
// converted to the number of beats
static int test_frames_not_finite(void) {
  const smpl_t largest =
      sizeof(smpl_t) == sizeof(float) ? (smpl_t)FLT_MAX : (smpl_t)DBL_MAX;
  const smpl_t values[] = {NAN,           INFINITY, -INFINITY, (smpl_t)1e30,
                           (smpl_t)-1e30, largest,  -largest};
  // the step of the first bad frame, one value in how many is bad, the seed
  // of the choice, and fast response, whose step is 85 frames, not 128
  const uint_t cases[2][4] = {{23, 54, 1409785857u, 0},
                              {20, 49, 161736193u, 1}};
  fvec_t *frame = new_fvec(512), *out = new_fvec(128);
  uint_t c, i, step;
  int err = 0;
  for (c = 0; c < 2; c++) {
    aubio_beattracking_t *o = new_aubio_beattracking(512, 512, 44100);
    aubio_beattracking_t *clean = new_aubio_beattracking(512, 512, 44100);
    const uint_t at = cases[c][0], every = cases[c][1];
    const uint_t hop = cases[c][3] ? 85 : 128;
    uint_t seed = cases[c][2];
    if (!frame || !out || !o || !clean)
      return 1;
    aubio_beattracking_set_fast_response(o, cases[c][3]);
    aubio_beattracking_set_fast_response(clean, cases[c][3]);
    for (step = 0; step < 60; step++) {
      // a peak every 43 frames
      for (i = 0; i < frame->length; i++)
        frame->data[i] = (i + step * hop) % 43 == 0;
      aubio_beattracking_do(clean, frame, out);
      if (step >= at && step < at + 3) {
        for (i = 0; i < frame->length; i++) {
          seed = seed * 1103515245u + 12345u;
          if ((seed >> 8) % every == 0)
            frame->data[i] = values[(seed >> 20) % 7];
        }
      }
      aubio_beattracking_do(o, frame, out);
      if (!isfinite(aubio_beattracking_get_period(o)) ||
          !isfinite(aubio_beattracking_get_bpm(o)) ||
          !isfinite(aubio_beattracking_get_confidence(o)))
        err = 1;
    }
    if (!(aubio_beattracking_get_bpm(clean) > 0) ||
        fabs((double)aubio_beattracking_get_bpm(o) -
             (double)aubio_beattracking_get_bpm(clean)) > 1)
      err = 1;
    if (err) {
      PRINT_ERR("case %d: %f bpm, %f without\n", c,
                (double)aubio_beattracking_get_bpm(o),
                (double)aubio_beattracking_get_bpm(clean));
    }
    del_aubio_beattracking(o);
    del_aubio_beattracking(clean);
  }
  del_fvec(frame);
  del_fvec(out);
  return err;
}

// a frame of another length than the tracker's window is refused: a longer one
// used to be written past the end of the autocorrelation, and a shorter one
// read past its own end with fast response
static int test_frame_length(void) {
  const uint_t lengths[] = {2000, 513, 511, 100, 1};
  fvec_t *out = new_fvec(128), *good = new_fvec(512);
  uint_t i, fast;
  if (!out || !good)
    return 1;
  for (fast = 0; fast < 2; fast++) {
    aubio_beattracking_t *o = new_aubio_beattracking(512, 512, 44100);
    if (!o)
      return 1;
    aubio_beattracking_set_fast_response(o, fast);
    for (i = 0; i < sizeof(lengths) / sizeof(lengths[0]); i++) {
      fvec_t *frame = new_fvec(lengths[i]);
      if (!frame)
        return 1;
      fvec_ones(frame);
      fvec_ones(out);
      EXPECT_LOGGED(aubio_beattracking_do(o, frame, out));
      if (out->data[0] != 0 || aubio_beattracking_get_period(o) != 0)
        return 1;
      del_fvec(frame);
    }
    // the right length still works
    for (i = 0; i < good->length; i++)
      good->data[i] = i % 43 == 0;
    for (i = 0; i < 10; i++)
      aubio_beattracking_do(o, good, out);
    if (!(aubio_beattracking_get_bpm(o) > 0))
      return 1;
    del_aubio_beattracking(o);
  }
  del_fvec(out);
  del_fvec(good);
  return 0;
}

int main(void) {
  uint_t i = 0;
  int err = 0;
  if (test_gettimesig()) {
    fprintf(stderr, "fvec_gettimesig failed\n");
    return 1;
  }
  if (test_frames_not_finite()) {
    fprintf(stderr, "a frame that is not finite broke the tracker\n");
    return 1;
  }
  if (test_frame_length()) {
    fprintf(stderr, "a frame of another length\n");
    return 1;
  }
  uint_t win_s = 1024;               // window size
  fvec_t *in = new_fvec(win_s);      // input buffer
  fvec_t *out = new_fvec(win_s / 4); // output beat position

  // create beattracking object
  aubio_beattracking_t *tempo = new_aubio_beattracking(win_s, 256, 44100);

  smpl_t bpm, confidence;

  while (i < 10) {
    // put some fresh data in feature vector
    // ...

    aubio_beattracking_do(tempo, in, out);
    // do something  with the beats
    // ...

    // get bpm and confidence
    bpm = aubio_beattracking_get_bpm(tempo);
    confidence = aubio_beattracking_get_confidence(tempo);
    fprintf(stderr, "found bpm %f with confidence %f\n", bpm, confidence);
    // nothing periodic in silence: no tempo, rather than the 120 bpm prior
    if (bpm != 0. || confidence != 0. || out->data[0] != 0.) {
      fprintf(stderr, "silence gave a tempo or beats\n");
      err = 1;
      break;
    }
    i++;
  };

  del_aubio_beattracking(tempo);
  del_fvec(in);
  del_fvec(out);
  aubio_cleanup();

  return err;
}
