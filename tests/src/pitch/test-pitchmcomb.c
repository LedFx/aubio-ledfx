#define AUBIO_UNSTABLE 1

// this file uses the unstable aubio api, please use aubio_pitch instead
// see src/pitch/pitch.h and tests/src/pitch/test-pitch.c

#include <aubio.h>
#include "utils_tests.h"

// a spectrum shorter than that of the window is refused: it was read past its
// end. The object goes on like one that never got it
static int check_short_spectrum(void) {
  const uint_t windows[] = {0, 1, 100, 1024, 2046, 2047};
  uint_t k, i, n;
  int failed = 0;
  aubio_pitchmcomb_t *o = new_aubio_pitchmcomb(2048, 512);
  aubio_pitchmcomb_t *twin = new_aubio_pitchmcomb(2048, 512);
  cvec_t *full = new_cvec(2048);
  fvec_t *out = new_fvec(1), *expected = new_fvec(1);
  if (!o || !twin || !full || !out || !expected)
    return 1;
  for (n = 1; n < 10; n++) {
    full->norm[40 * n] = (smpl_t)(10. / n);
  }
  for (k = 0; k < sizeof(windows) / sizeof(windows[0]); k++) {
    cvec_t empty = {0, NULL, NULL};
    cvec_t *in = windows[k] ? new_cvec(windows[k]) : &empty;
    if (!in)
      return 1;
    for (i = 0; i < in->length; i++) {
      in->norm[i] = full->norm[i];
      in->phas[i] = 1;
    }
    out->data[0] = 1;
    EXPECT_LOGGED(aubio_pitchmcomb_do(o, in, out));
    if (out->data[0] != 0) {
      PRINT_ERR("%d bins: found %f\n", in->length, out->data[0]);
      failed = 1;
    }
    for (i = 0; i < full->length; i++) {
      full->phas[i] = (smpl_t).1 * (smpl_t)(k + 1);
    }
    aubio_pitchmcomb_do(o, full, out);
    aubio_pitchmcomb_do(twin, full, expected);
    if (out->data[0] != expected->data[0] || !(out->data[0] > 0)) {
      PRINT_ERR("after %d bins: found %f, not %f\n", in->length, out->data[0],
                expected->data[0]);
      failed = 1;
    }
    if (in != &empty)
      del_cvec(in);
  }
  del_aubio_pitchmcomb(o);
  del_aubio_pitchmcomb(twin);
  del_cvec(full);
  del_fvec(out);
  del_fvec(expected);
  return failed;
}

#define RATE 44100

// what mcomb gives after some seconds of a spectrum with peaks in two bins
static double run(aubio_pitchmcomb_t *mcomb, uint_t hop_s, double seconds,
                  uint_t bin, double level, uint_t other, double other_level) {
  cvec_t *in_cvec = new_cvec(1024);
  fvec_t *out_cands = new_fvec(1);
  uint_t n = (uint_t)(seconds * RATE / hop_s) + 1;
  double found = -1.;
  if (in_cvec && out_cands) {
    in_cvec->norm[bin] = (smpl_t)level;
    in_cvec->norm[other] = (smpl_t)other_level;
    in_cvec->norm[2 * other] = (smpl_t)(other_level * .3);
    // broken, and to be passed over
    in_cvec->norm[400] = NAN;
    while (n--)
      aubio_pitchmcomb_do(mcomb, in_cvec, out_cands);
    found = out_cands->data[0];
  }
  if (in_cvec)
    del_cvec(in_cvec);
  if (out_cands)
    del_fvec(out_cands);
  return found;
}

// the level of steady noise is followed, at the same speed for any hop
static int test_steady_level(uint_t hop_s) {
  aubio_pitchmcomb_t *mcomb = new_aubio_pitchmcomb(1024, hop_s);
  int failed = 0;
  if (!mcomb || aubio_pitchmcomb_set_samplerate(mcomb, RATE))
    return 1;
#define CHECK_BIN(found, bin)                                                  \
  do {                                                                         \
    const double got = (found);                                                \
    if (fabs(got - (bin)) > 1.) {                                              \
      PRINT_ERR("hop %u, line %d: %f, not %f\n", hop_s, __LINE__, got,         \
                (double)(bin));                                                \
      failed = 1;                                                              \
    }                                                                          \
  } while (0)
  // a loud tone in bin 32 hides a note in bin 114 that begins 1 s later, but not
  // one that begins 8 s later
  CHECK_BIN(run(mcomb, hop_s, 1., 32, 5.5, 114, 0.), 32);
  CHECK_BIN(run(mcomb, hop_s, 0., 32, 5.5, 114, 3.), 32);
  aubio_pitchmcomb_reset(mcomb);
  CHECK_BIN(run(mcomb, hop_s, 8., 32, 5.5, 114, 0.), 32);
  CHECK_BIN(run(mcomb, hop_s, 0., 32, 5.5, 114, 3.), 114);
  // it stays the pitch when only something faint is left without it
  CHECK_BIN(run(mcomb, hop_s, 0., 32, 5.5, 114, 2.), 32);
  // a note far above the noise isn't taken for it after 20 s: a softer one
  // doesn't hide it
  aubio_pitchmcomb_reset(mcomb);
  CHECK_BIN(run(mcomb, hop_s, 8., 60, .1, 32, 0.), 60);
  CHECK_BIN(run(mcomb, hop_s, 20., 32, 5.5, 114, 0.), 32);
  CHECK_BIN(run(mcomb, hop_s, 0., 32, 5.5, 114, 3.), 32);
  del_aubio_pitchmcomb(mcomb);
  return failed;
}

int main(void) {
  uint_t n = 10;            // compute n times
  uint_t win_s = 1024;      // window size
  uint_t hop_s = win_s / 4; // hop size
  // create some vectors
  cvec_t *in_cvec = new_cvec(win_s); // input fftgrain
  fvec_t *out_cands = new_fvec(1);   // pitch candidate
  // create pitch object
  aubio_pitchmcomb_t *mcomb = new_aubio_pitchmcomb(win_s, hop_s);

  while (n--) {
    aubio_pitchmcomb_do(mcomb, in_cvec, out_cands);
    // fvec_print(out_cands);
  };

  // clean up before exiting
  del_aubio_pitchmcomb(mcomb);
  del_cvec(in_cvec);
  del_fvec(out_cands);

  // below 30 samples, the spectrum has no room for a comb: rejected
  if (new_aubio_pitchmcomb(16, 16))
    return 1;
  if (new_aubio_pitchmcomb(28, 7))
    return 1;
  mcomb = new_aubio_pitchmcomb(30, 15);
  in_cvec = new_cvec(30);
  out_cands = new_fvec(1);
  if (!mcomb || !in_cvec || !out_cands)
    return 1;
  cvec_norm_set_all(in_cvec, 1.);
  in_cvec->norm[3] = 10.;
  aubio_pitchmcomb_do(mcomb, in_cvec, out_cands);
  del_aubio_pitchmcomb(mcomb);
  del_cvec(in_cvec);
  del_fvec(out_cands);

  // hop size 0 is refused, hop size 1 is the smallest one
  EXPECT_LOGGED(if (new_aubio_pitchmcomb(1024, 0)) return 1);
  mcomb = new_aubio_pitchmcomb(1024, 1);
  in_cvec = new_cvec(1024);
  out_cands = new_fvec(1);
  if (!mcomb || !in_cvec || !out_cands)
    return 1;
  cvec_norm_set_all(in_cvec, 1.);
  in_cvec->norm[30] = 10.;
  aubio_pitchmcomb_do(mcomb, in_cvec, out_cands);
  if (fabs(out_cands->data[0] - 30.) > 1e-3)
    return 1;
  // a broken bin elsewhere doesn't hide the peak
  in_cvec->norm[100] = NAN;
  aubio_pitchmcomb_do(mcomb, in_cvec, out_cands);
  if (fabs(out_cands->data[0] - 30.) > 1e-3)
    return 1;
  // nor does it, with an infinite one, make the pitch NaN
  in_cvec->norm[30] = INFINITY;
  aubio_pitchmcomb_do(mcomb, in_cvec, out_cands);
  if (!isfinite(out_cands->data[0]) ||
      !isfinite(aubio_pitchmcomb_get_confidence(mcomb)))
    return 1;
  // hum at 86 Hz, louder than the two partials of a tone at 1292 Hz: it is
  // the pitch until mcomb knows the frequencies
  cvec_zeros(in_cvec);
  in_cvec->norm[2] = 10.;
  in_cvec->norm[30] = 5.;
  in_cvec->norm[60] = 3.;
  aubio_pitchmcomb_do(mcomb, in_cvec, out_cands);
  if (fabs(out_cands->data[0] - 2.) > 1e-3)
    return 1;
  if (aubio_pitchmcomb_set_samplerate(mcomb, 44100))
    return 1;
  aubio_pitchmcomb_do(mcomb, in_cvec, out_cands);
  if (fabs(out_cands->data[0] - 30.) > 1e-3)
    return 1;
  del_aubio_pitchmcomb(mcomb);

  del_cvec(in_cvec);
  del_fvec(out_cands);

  if (check_short_spectrum())
    return 1;

  if (test_steady_level(64) || test_steady_level(1024))
    return 1;

  aubio_cleanup();

  return 0;
}
