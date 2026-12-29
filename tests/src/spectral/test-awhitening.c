#include <aubio.h>
#include "utils_tests.h"
#include "test_signal.h"

int test_wrong_params(void);

// floors that give NaN on silence, or leave nothing but zeros
static int refuse_floors(aubio_spectral_whitening_t *o) {
  const smpl_t bad[] = {0, -1, (smpl_t)NAN, (smpl_t)INFINITY,
                        -(smpl_t)INFINITY};
  smpl_t floor = aubio_spectral_whitening_get_floor(o);
  uint_t i;
  for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
    uint_t err = 0;
    EXPECT_LOGGED(err = aubio_spectral_whitening_set_floor(o, bad[i]));
    if (err == 0)
      return 1;
    if (aubio_spectral_whitening_get_floor(o) != floor)
      return 1;
  }
  return 0;
}

// a few spectra followed by silence
static void fill_grain(cvec_t *grain, uint_t n) {
  uint_t j;
  for (j = 0; j < grain->length; j++) {
    grain->norm[j] = n < 4 ? (smpl_t)((n + 1) * j) / 10 : 0;
    grain->phas[j] = 0;
  }
}

static int test_refused_floor(void) {
  int err = 1;
  uint_t n, j;
  aubio_spectral_whitening_t *o = new_aubio_spectral_whitening(16, 8, 44100);
  aubio_spectral_whitening_t *ref = new_aubio_spectral_whitening(16, 8, 44100);
  cvec_t *grain = new_cvec(16);
  cvec_t *expected = new_cvec(16);
  if (!o || !ref || !grain || !expected)
    goto beach;
  for (n = 0; n < 8; n++) {
    if (refuse_floors(o))
      goto beach;
    fill_grain(grain, n);
    fill_grain(expected, n);
    aubio_spectral_whitening_do(o, grain);
    aubio_spectral_whitening_do(ref, expected);
    for (j = 0; j < grain->length; j++) {
      if (!isfinite(grain->norm[j]) || grain->norm[j] != expected->norm[j])
        goto beach;
    }
  }
  err = 0;
beach:
  del_aubio_spectral_whitening(o);
  del_aubio_spectral_whitening(ref);
  if (grain)
    del_cvec(grain);
  if (expected)
    del_cvec(expected);
  return err;
}

// a negative relaxation time made the peaks grow until nothing but zeros was
// left, also after a good one was set again
static int test_refused_relax_time(void) {
  const smpl_t bad[] = {-1, (smpl_t)NAN, -(smpl_t)INFINITY};
  int err = 1;
  uint_t i, n, j;
  aubio_spectral_whitening_t *o = new_aubio_spectral_whitening(16, 8, 44100);
  aubio_spectral_whitening_t *ref = new_aubio_spectral_whitening(16, 8, 44100);
  cvec_t *grain = new_cvec(16);
  cvec_t *expected = new_cvec(16);
  if (!o || !ref || !grain || !expected)
    goto beach;
  for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
    uint_t refused = 0;
    EXPECT_LOGGED(refused = aubio_spectral_whitening_set_relax_time(o, bad[i]));
    if (!refused || aubio_spectral_whitening_get_relax_time(o) != 250)
      goto beach;
  }
  for (n = 0; n < 8; n++) {
    fill_grain(grain, n);
    fill_grain(expected, n);
    aubio_spectral_whitening_do(o, grain);
    aubio_spectral_whitening_do(ref, expected);
    for (j = 0; j < grain->length; j++) {
      if (grain->norm[j] != expected->norm[j])
        goto beach;
    }
  }
  // with 0, or -0, no peak is kept: each grain is divided by its own norm
  for (i = 0; i < 2; i++) {
    if (aubio_spectral_whitening_set_relax_time(o, i ? -(smpl_t)0. : 0) != 0)
      goto beach;
    for (n = 0; n < 4; n++) {
      fill_grain(grain, 3 - n);
      aubio_spectral_whitening_do(o, grain);
      for (j = 1; j < grain->length; j++) {
        if (grain->norm[j] != 1)
          goto beach;
      }
    }
  }
  err = 0;
beach:
  del_aubio_spectral_whitening(o);
  del_aubio_spectral_whitening(ref);
  if (grain)
    del_cvec(grain);
  if (expected)
    del_cvec(expected);
  return err;
}

static int test_small_floor(void) {
  int err = 1;
  uint_t j;
  const smpl_t small = (smpl_t)1.e-30;
  aubio_spectral_whitening_t *o = new_aubio_spectral_whitening(16, 8, 44100);
  cvec_t *grain = new_cvec(16);
  if (!o || !grain)
    goto beach;
  if (aubio_spectral_whitening_set_floor(o, small) != 0 ||
      aubio_spectral_whitening_get_floor(o) != small)
    goto beach;
  // the peaks start from the new floor
  aubio_spectral_whitening_reset(o);
  cvec_zeros(grain);
  aubio_spectral_whitening_do(o, grain);
  for (j = 0; j < grain->length; j++) {
    if (grain->norm[j] != 0)
      goto beach;
  }
  err = 0;
beach:
  del_aubio_spectral_whitening(o);
  if (grain)
    del_cvec(grain);
  return err;
}

int main(void) {
  PRINT_MSG("running the built-in tests\n");
  if (test_refused_floor() || test_refused_relax_time() || test_small_floor())
    return 1;
  return test_wrong_params();
}

// whiten the test signal (test_signal.h) and resynthesise it
static int test_on_signal(void) {
  sint_t err = 0;
  uint_t samplerate = TEST_SIGNAL_SAMPLERATE;
  uint_t win_size = 1024;
  uint_t hop_size = 512;
  uint_t n_frames = 0, read = 0, pos = 0, j;

  fvec_t *vec = new_fvec(hop_size);
  fvec_t *out = new_fvec(hop_size); // output buffer
  fvec_t *scale = new_fvec(hop_size);
  cvec_t *fftgrain = new_cvec(win_size); // fft norm and phase
  if (!vec) {
    err = 1;
    goto beach_fvec;
  }

  aubio_pvoc_t *pv = new_aubio_pvoc(win_size, hop_size);
  if (!pv) {
    err = 1;
    goto beach_pvoc;
  }

  aubio_spectral_whitening_t *awhitening =
      new_aubio_spectral_whitening(win_size, hop_size, samplerate);
  if (!awhitening) {
    err = 1;
    goto beach_awhitening;
  }

  aubio_spectral_whitening_set_relax_time(awhitening, 20.);
  fvec_set_all(scale, 3.);

  PRINT_MSG("spectral whitening relaxation time is %f\n",
            aubio_spectral_whitening_get_relax_time(awhitening));

  do {
    test_signal_do(vec, &pos, &read);
    aubio_pvoc_do(pv, vec, fftgrain);
    // apply spectral whitening
    aubio_spectral_whitening_do(awhitening, fftgrain);
    // rebuild the signal
    aubio_pvoc_rdo(pv, fftgrain, out);
    // make louder
    fvec_weight(out, scale);
    // make sure we dont saturate
    fvec_clamp(out, 1.);
    for (j = 0; j < hop_size; j++) {
      if (!isfinite(out->data[j]))
        err = 1;
    }
    n_frames += read;
  } while (read == hop_size);

  PRINT_MSG("whitened %d frames at %dHz (%d blocks)\n", n_frames, samplerate,
            n_frames / hop_size);

  del_aubio_spectral_whitening(awhitening);
beach_awhitening:
  del_aubio_pvoc(pv);
beach_pvoc:
  del_fvec(vec);
  del_fvec(out);
  del_fvec(scale);
  del_cvec(fftgrain);
beach_fvec:
  return err;
}

int test_wrong_params(void) {
  uint_t buf_size = 512;
  uint_t hop_size = 256;
  uint_t samplerate = 44100;
  aubio_spectral_whitening_t *o;

  EXPECT_LOGGED(
      if (new_aubio_spectral_whitening(0, hop_size, samplerate)) return 1);
  EXPECT_LOGGED(
      if (new_aubio_spectral_whitening(buf_size, 0, samplerate)) return 1);
  EXPECT_LOGGED(
      if (new_aubio_spectral_whitening(buf_size, hop_size, 0)) return 1);

  o = new_aubio_spectral_whitening(buf_size, hop_size, samplerate);

  aubio_spectral_whitening_get_relax_time(o);
  aubio_spectral_whitening_get_floor(o);

  del_aubio_spectral_whitening(o);

  return test_on_signal();
}
