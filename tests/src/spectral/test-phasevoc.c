#include <aubio.h>
#include "utils_tests.h"

int test_hop_above_half_window (void);

// with hop_s > win_s / 2 only win_s - hop_s samples of the previous frame
// overlap the next one: rdo must not read past them
int test_hop_above_half_window (void)
{
  uint_t win_s = 1024, hop_s = 735, i, n;
  aubio_pvoc_t *pv = new_aubio_pvoc (win_s, hop_s);
  fvec_t *in = new_fvec (hop_s);
  cvec_t *fftgrain = new_cvec (win_s);
  fvec_t *out = new_fvec (hop_s);
  if (!pv || !in || !fftgrain || !out) return 1;
  for (n = 0; n < 4; n++) {
    for (i = 0; i < hop_s; i++) {
      in->data[i] = (smpl_t)(((i * 7 + n * 13) % 17) / 8.5 - 1.);
    }
    aubio_pvoc_do (pv, in, fftgrain);
    aubio_pvoc_rdo (pv, fftgrain, out);
  }
  del_aubio_pvoc (pv);
  del_fvec (in);
  del_cvec (fftgrain);
  del_fvec (out);
  return 0;
}

int main (void)
{
  if (test_hop_above_half_window ()) return 1;

  uint_t n = 6; // compute n times
  uint_t win_s = 32; // window size
  uint_t hop_s = win_s / 4; // hop size

  fvec_t * in = new_fvec (hop_s); // input buffer
  cvec_t * fftgrain = new_cvec (win_s); // fft norm and phase
  fvec_t * out = new_fvec (hop_s); // output buffer

  // allocate fft and other memory space
  aubio_pvoc_t * pv = new_aubio_pvoc(win_s,hop_s);

  EXPECT_LOGGED(if (new_aubio_pvoc(win_s, 0)) return 1);

  if (aubio_pvoc_get_win(pv) != win_s) return 1;
  if (aubio_pvoc_get_hop(pv) != hop_s) return 1;

  if (aubio_pvoc_set_window(pv, "hanningz") != 0) return 1;

  // fill input with some data
  fvec_set_all (in, 1.);
  fvec_print (in);

  while ( n-- ) {
    // get some fresh input data
    // ..

    // execute phase vocoder
    aubio_pvoc_do (pv,in,fftgrain);

    // do something with fftgrain
    // ...
    cvec_print (fftgrain);

    // optionally rebuild the signal
    aubio_pvoc_rdo(pv,fftgrain,out);

    // and do something with the result
    // ...
    fvec_print (out);
  }

  // clean up
  del_fvec(in);
  del_cvec(fftgrain);
  del_fvec(out);
  del_aubio_pvoc(pv);
  aubio_cleanup();

  return 0;
}
