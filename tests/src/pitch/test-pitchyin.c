#define AUBIO_UNSTABLE 1

// this file uses the unstable aubio api, please use aubio_pitch instead
// see src/pitch/pitch.h and tests/src/pitch/test-pitch.c

#include <aubio.h>
#include "utils_tests.h"

// an input shorter than the object was made for is refused: it was read past its
// end. The object goes on as before
static int test_short_input(void) {
  const uint_t lengths[] = {0, 1, 100, 1023, 1024, 1500, 2047};
  uint_t k, i, err = 0;
  smpl_t period, confidence;
  aubio_pitchyin_t *o = new_aubio_pitchyin(2048);
  fvec_t *full = new_fvec(2048), *out = new_fvec(1);
  if (!o || !full || !out)
    return 1;
  for (i = 0; i < full->length; i++) {
    full->data[i] = (smpl_t)sin(2. * M_PI * i / 50.);
  }
  aubio_pitchyin_do(o, full, out);
  period = out->data[0];
  confidence = aubio_pitchyin_get_confidence(o);
  for (k = 0; k < sizeof(lengths) / sizeof(lengths[0]); k++) {
    fvec_t empty = {0, NULL}, *in = lengths[k] ? new_fvec(lengths[k]) : &empty;
    if (!in)
      return 1;
    for (i = 0; i < in->length; i++) {
      in->data[i] = full->data[i];
    }
    EXPECT_LOGGED(aubio_pitchyin_do(o, in, out));
    if (out->data[0] != 0 || aubio_pitchyin_get_confidence(o) != 0) {
      PRINT_ERR("an input of %d: found a period of %f, confidence %f\n",
                lengths[k], out->data[0], aubio_pitchyin_get_confidence(o));
      err = 1;
    }
    aubio_pitchyin_do(o, full, out);
    if (out->data[0] != period ||
        aubio_pitchyin_get_confidence(o) != confidence) {
      PRINT_ERR("after an input of %d: found a period of %f, not %f\n",
                lengths[k], out->data[0], period);
      err = 1;
    }
    if (in != &empty)
      del_fvec(in);
  }
  // one sample more is none too few
  {
    fvec_t *longer = new_fvec(2049);
    if (!longer)
      return 1;
    for (i = 0; i < full->length; i++) {
      longer->data[i] = full->data[i];
    }
    aubio_pitchyin_do(o, longer, out);
    if (out->data[0] != period) {
      PRINT_ERR("an input of 2049: found a period of %f, not %f\n",
                out->data[0], period);
      err = 1;
    }
    del_fvec(longer);
  }
  del_aubio_pitchyin(o);
  del_fvec(full);
  del_fvec(out);
  return (int)err;
}

int main(void) {
  uint_t n = 10;       // compute n times
  uint_t win_s = 1024; // window size
  // create some vectors
  fvec_t *input_signal = new_fvec(win_s); // input signal
  fvec_t *output_cands = new_fvec(1);     // output candidates
  // create pitch object
  aubio_pitchyin_t *p = new_aubio_pitchyin(win_s);

  while (n--) {
    aubio_pitchyin_do(p, input_signal, output_cands);
  };

  fvec_print(output_cands);

  del_fvec(input_signal);
  del_fvec(output_cands);
  del_aubio_pitchyin(p);

  // a 1-sample buffer has no lag to compare: rejected, not a NULL yin vector
  if (new_aubio_pitchyin(1))
    return 1;
  if (new_aubio_pitchyin(0))
    return 1;
  p = new_aubio_pitchyin(2);
  if (!p)
    return 1;
  del_aubio_pitchyin(p);

  if (test_short_input())
    return 1;

  aubio_cleanup();

  return 0;
}
