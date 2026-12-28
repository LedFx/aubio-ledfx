#define AUBIO_UNSTABLE 1

// this file uses the unstable aubio api, please use aubio_pitch instead
// see src/pitch/pitch.h and tests/src/pitch/test-pitch.c

#include <aubio.h>
#include "utils_tests.h"

int main (void)
{
  uint_t n = 10; // compute n times
  uint_t win_s = 1024; // window size
  uint_t hop_s = win_s/4; // hop size
  // create some vectors
  cvec_t * in_cvec = new_cvec (win_s); // input fftgrain
  fvec_t * out_cands = new_fvec (1); // pitch candidate
  // create pitch object
  aubio_pitchmcomb_t * mcomb = new_aubio_pitchmcomb(win_s, hop_s);

  while ( n-- ) {
    aubio_pitchmcomb_do (mcomb, in_cvec, out_cands);
    // fvec_print(out_cands);
  };

  // clean up before exiting
  del_aubio_pitchmcomb(mcomb);
  del_cvec(in_cvec);
  del_fvec(out_cands);

  // below 30 samples, the spectrum is shorter than the 16 bins the adaptive
  // threshold reads around each bin: rejected instead of read past its end
  if (new_aubio_pitchmcomb(16, 16)) return 1;
  if (new_aubio_pitchmcomb(28, 7)) return 1;
  mcomb = new_aubio_pitchmcomb(30, 15);
  in_cvec = new_cvec(30);
  out_cands = new_fvec(1);
  if (!mcomb || !in_cvec || !out_cands) return 1;
  cvec_norm_set_all(in_cvec, 1.);
  in_cvec->norm[3] = 10.;
  aubio_pitchmcomb_do (mcomb, in_cvec, out_cands);
  del_aubio_pitchmcomb(mcomb);
  del_cvec(in_cvec);
  del_fvec(out_cands);

  // hop size 0 is refused, hop size 1 is the smallest one
  EXPECT_LOGGED (if (new_aubio_pitchmcomb(1024, 0)) return 1);
  mcomb = new_aubio_pitchmcomb(1024, 1);
  in_cvec = new_cvec(1024);
  out_cands = new_fvec(1);
  if (!mcomb || !in_cvec || !out_cands) return 1;
  cvec_norm_set_all(in_cvec, 1.);
  in_cvec->norm[30] = 10.;
  aubio_pitchmcomb_do (mcomb, in_cvec, out_cands);
  if (!isfinite(out_cands->data[0])) return 1;
  del_aubio_pitchmcomb(mcomb);
  del_cvec(in_cvec);
  del_fvec(out_cands);

  aubio_cleanup();

  return 0;
}
