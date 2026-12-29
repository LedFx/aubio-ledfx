#include <aubio.h>
#include "utils_tests.h"
#include "test_signal.h"

int test_wrong_params(void);

int main(void) {
  PRINT_MSG("running the built-in tests\n");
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
