#include <math.h>
#include <aubio.h>
#include "utils_tests.h"

int test_short_freqs (void);
int test_wrong_mel_params (void);

// count the rows of coeffs, from row first on, that are not all zeros
static uint_t count_nonzero_rows (fmat_t *coeffs, uint_t first)
{
  uint_t i, j, count = 0;
  for (i = first; i < coeffs->height; i++) {
    for (j = 0; j < coeffs->length; j++) {
      if (coeffs->data[i][j] != 0.) {
        count++;
        break;
      }
    }
  }
  return count;
}

// set_triangle_bands with fewer than n_filters + 2 frequencies fills only the
// filters it has frequencies for, and leaves the others to zero
int test_short_freqs (void)
{
  uint_t win_s = 1024, n_filters = 40;
  smpl_t samplerate = 44100.;
  uint_t err = 0;
  aubio_filterbank_t *fb = new_aubio_filterbank (n_filters, win_s);
  fmat_t *coeffs;
  fvec_t *freqs3 = new_fvec (3);
  fvec_t *freqs2 = new_fvec (2);
  fvec_t *freqs1 = new_fvec (1);

  if (!fb || !freqs3 || !freqs2 || !freqs1) return 1;
  coeffs = aubio_filterbank_get_coeffs (fb);

  freqs3->data[0] = 100.; freqs3->data[1] = 200.; freqs3->data[2] = 300.;
  freqs2->data[0] = 100.; freqs2->data[1] = 200.;
  freqs1->data[0] = 100.;

  // 3 frequencies: one triangle
  EXPECT_LOGGED(err = aubio_filterbank_set_triangle_bands (fb, freqs3,
        samplerate));
  if (err != 0) return 1;
  if (count_nonzero_rows (coeffs, 0) != 1) return 1;
  if (count_nonzero_rows (coeffs, 1) != 0) return 1;

  // 2 frequencies, as LedFx's melbank with 0 samples sends: no triangle
  EXPECT_LOGGED(err = aubio_filterbank_set_triangle_bands (fb, freqs2,
        samplerate));
  if (err != 0) return 1;
  if (count_nonzero_rows (coeffs, 0) != 0) return 1;

  // 1 frequency: no triangle, and no unsigned underflow
  EXPECT_LOGGED(err = aubio_filterbank_set_triangle_bands (fb, freqs1,
        samplerate));
  if (err != 0) return 1;
  if (count_nonzero_rows (coeffs, 0) != 0) return 1;

  del_aubio_filterbank (fb);

  // slaney defines 40 filters; a bank of 128 gets 40 and 88 zero rows
  fb = new_aubio_filterbank (128, win_s);
  if (!fb) return 1;
  coeffs = aubio_filterbank_get_coeffs (fb);
  EXPECT_LOGGED(err = aubio_filterbank_set_mel_coeffs_slaney (fb,
        samplerate));
  if (err != 0) return 1;
  if (count_nonzero_rows (coeffs, 0) != 40) return 1;
  if (count_nonzero_rows (coeffs, 40) != 0) return 1;

  del_aubio_filterbank (fb);
  del_fvec (freqs3);
  del_fvec (freqs2);
  del_fvec (freqs1);
  return 0;
}

// set_mel_coeffs and set_mel_coeffs_htk reject an empty or reversed range and
// non-finite values, which gave infinite coefficients
int test_wrong_mel_params (void)
{
  uint_t i, j;
  aubio_filterbank_t *fb = new_aubio_filterbank (24, 4096);
  fmat_t *coeffs;
  smpl_t nan_ = (smpl_t)NAN, inf_ = (smpl_t)INFINITY;

  if (!fb) return 1;
  coeffs = aubio_filterbank_get_coeffs (fb);

  EXPECT_LOGGED(if (!aubio_filterbank_set_mel_coeffs (fb, 30000., 1000., 1000.)) return 1);
  EXPECT_LOGGED(if (!aubio_filterbank_set_mel_coeffs (fb, 30000., 2000., 1000.)) return 1);
  EXPECT_LOGGED(if (!aubio_filterbank_set_mel_coeffs (fb, 30000., 20000., 0.)) return 1);
  EXPECT_LOGGED(if (!aubio_filterbank_set_mel_coeffs (fb, 30000., nan_, 1000.)) return 1);
  EXPECT_LOGGED(if (!aubio_filterbank_set_mel_coeffs (fb, 30000., 0., nan_)) return 1);
  EXPECT_LOGGED(if (!aubio_filterbank_set_mel_coeffs (fb, 30000., 0., inf_)) return 1);
  EXPECT_LOGGED(if (!aubio_filterbank_set_mel_coeffs (fb, 30000., -inf_, 1000.)) return 1);
  EXPECT_LOGGED(if (!aubio_filterbank_set_mel_coeffs (fb, nan_, 0., 1000.)) return 1);
  EXPECT_LOGGED(if (!aubio_filterbank_set_mel_coeffs (fb, inf_, 0., 1000.)) return 1);

  EXPECT_LOGGED(if (!aubio_filterbank_set_mel_coeffs_htk (fb, 30000., 1000., 1000.)) return 1);
  EXPECT_LOGGED(if (!aubio_filterbank_set_mel_coeffs_htk (fb, 30000., 2000., 1000.)) return 1);
  EXPECT_LOGGED(if (!aubio_filterbank_set_mel_coeffs_htk (fb, 30000., nan_, 1000.)) return 1);
  EXPECT_LOGGED(if (!aubio_filterbank_set_mel_coeffs_htk (fb, 30000., 0., inf_)) return 1);
  EXPECT_LOGGED(if (!aubio_filterbank_set_mel_coeffs_htk (fb, nan_, 0., 1000.)) return 1);

  EXPECT_LOGGED(if (!aubio_filterbank_set_mel_coeffs_slaney (fb, nan_)) return 1);
  EXPECT_LOGGED(if (!aubio_filterbank_set_mel_coeffs_slaney (fb, inf_)) return 1);

  // valid ranges still work, and give finite coefficients
  if (aubio_filterbank_set_mel_coeffs (fb, 30000., 20., 15000.)) return 1;
  if (aubio_filterbank_set_mel_coeffs (fb, 30000., 0., 0.)) return 1;
  if (aubio_filterbank_set_mel_coeffs_htk (fb, 30000., 20., 15000.)) return 1;
  for (i = 0; i < coeffs->height; i++) {
    for (j = 0; j < coeffs->length; j++) {
      if (isnan(coeffs->data[i][j]) || isinf(coeffs->data[i][j])) return 1;
    }
  }

  del_aubio_filterbank (fb);
  return 0;
}

int main (void)
{
  uint_t samplerate = 16000; // samplerate of signal to filter
  uint_t win_s = 512; // fft size
  uint_t n_filters = 40; // number of filters

  if (test_short_freqs ()) return 1;
  if (test_wrong_mel_params ()) return 1;

  cvec_t *in_spec = new_cvec (win_s); // input vector of samples
  fvec_t *out_filters = new_fvec (n_filters); // per-band outputs

  // create filterbank object
  aubio_filterbank_t *o = new_aubio_filterbank (n_filters, win_s);

  // assign Mel-frequency coefficients
  aubio_filterbank_set_mel_coeffs_slaney (o, (smpl_t)samplerate);

  // apply filterbank ten times
  uint_t n = 10;
  while (n) {
    aubio_filterbank_do (o, in_spec, out_filters);
    n--;
  }

  // print out filter coefficients
  fmat_t *coeffs; // pointer to the coefficients
  coeffs = aubio_filterbank_get_coeffs (o);
  fmat_print (coeffs);

  //fvec_print (out_filters);

  del_aubio_filterbank (o);
  del_cvec (in_spec);
  del_fvec (out_filters);
  aubio_cleanup ();

  return 0;
}
