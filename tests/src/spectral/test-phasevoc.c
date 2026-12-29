#include <aubio.h>
#include "spectral/spectral_priv.h"
#include "utils_tests.h"

int test_hop_above_half_window(void);

// with hop_s > win_s / 2 only win_s - hop_s samples of the previous frame
// overlap the next one: rdo must not read past them
int test_hop_above_half_window(void) {
  uint_t win_s = 1024, hop_s = 735, i, n;
  aubio_pvoc_t *pv = new_aubio_pvoc(win_s, hop_s);
  fvec_t *in = new_fvec(hop_s);
  cvec_t *fftgrain = new_cvec(win_s);
  fvec_t *out = new_fvec(hop_s);
  if (!pv || !in || !fftgrain || !out)
    return 1;
  for (n = 0; n < 4; n++) {
    for (i = 0; i < hop_s; i++) {
      in->data[i] = (smpl_t)(((i * 7 + n * 13) % 17) / 8.5 - 1.);
    }
    aubio_pvoc_do(pv, in, fftgrain);
    aubio_pvoc_rdo(pv, fftgrain, out);
  }
  del_aubio_pvoc(pv);
  del_fvec(in);
  del_cvec(fftgrain);
  del_fvec(out);
  return 0;
}

int test_invalid_input(void);

// a block with one sample that is not finite, or is huge, gives the spectra
// that a block of zeros gives, in that frame and in the ones after it; a
// sample at the limit is kept
int test_invalid_input(void) {
  const smpl_t bad[] = {(smpl_t)NAN,  (smpl_t)INFINITY, (smpl_t)-INFINITY,
                        (smpl_t)1e30, (smpl_t)-3e38,    (smpl_t)1.01e10};
  uint_t win_s = 1024, hop_s = 256, n_bad = sizeof(bad) / sizeof(bad[0]);
  uint_t b, i, n, err = 0;
  for (b = 0; b <= n_bad; b++) {
    aubio_pvoc_t *pv = new_aubio_pvoc(win_s, hop_s);
    aubio_pvoc_t *ref = new_aubio_pvoc(win_s, hop_s);
    fvec_t *in = new_fvec(hop_s), *zeros = new_fvec(hop_s);
    cvec_t *g = new_cvec(win_s), *h = new_cvec(win_s);
    uint_t differ = 0;
    if (!pv || !ref || !in || !zeros || !g || !h)
      return 1;
    for (n = 0; n < 12; n++) {
      for (i = 0; i < hop_s; i++)
        in->data[i] = (smpl_t)(((i * 7 + n * 13) % 17) / 8.5 - 1.);
      if (n == 5)
        in->data[100] = b < n_bad ? bad[b] : (smpl_t)1e9;
      aubio_pvoc_do(pv, in, g);
      aubio_pvoc_do(ref, n == 5 ? zeros : in, h);
      for (i = 0; i < g->length; i++)
        if (g->norm[i] != h->norm[i] || g->phas[i] != h->phas[i])
          differ++;
    }
    // 1e9 is large but valid: it must not be dropped
    if ((b < n_bad) == (differ != 0)) {
      PRINT_ERR("invalid input %d: %d bins differ from a silent block\n", b,
                differ);
      err = 1;
    }
    del_aubio_pvoc(pv);
    del_aubio_pvoc(ref);
    del_fvec(in);
    del_fvec(zeros);
    del_cvec(g);
    del_cvec(h);
  }
  return err;
}

int test_spectrum_length(void);

// a spectrum with another number of bins, or a block shorter than the hop, is
// refused, and the phase vocoder goes on as one that never got it
int test_spectrum_length(void) {
  uint_t win_s = 32, hop_s = 8, i, n, err = 0;
  aubio_pvoc_t *pv = new_aubio_pvoc(win_s, hop_s);
  aubio_pvoc_t *ref = new_aubio_pvoc(win_s, hop_s);
  fvec_t *in = new_fvec(hop_s), *other = new_fvec(hop_s);
  fvec_t *out = new_fvec(hop_s), *refout = new_fvec(hop_s);
  cvec_t *g = new_cvec(win_s), *h = new_cvec(win_s);
  cvec_t *shorter = new_cvec(win_s - 2), *longer = new_cvec(win_s + 2);
  fvec_t *brief = new_fvec(hop_s - 1);
  if (!pv || !ref || !in || !other || !out || !refout || !g || !h || !shorter ||
      !longer || !brief)
    return 1;
  fvec_set_all(other, (smpl_t)0.5);
  cvec_norm_set_all(shorter, 1.);
  for (n = 0; n < 12; n++) {
    for (i = 0; i < hop_s; i++)
      in->data[i] = (smpl_t)(((i * 7 + n * 13) % 17) / 8.5 - 1.);
    aubio_pvoc_do(pv, in, g);
    aubio_pvoc_do(ref, in, h);
    aubio_pvoc_rdo(pv, g, out);
    aubio_pvoc_rdo(ref, h, refout);
    EXPECT_LOGGED(aubio_pvoc_do(pv, other, shorter));
    EXPECT_LOGGED(aubio_pvoc_do(pv, other, longer));
    EXPECT_LOGGED(aubio_pvoc_do_norm(pv, other, shorter));
    EXPECT_LOGGED(aubio_pvoc_do_norm(pv, other, longer));
    EXPECT_LOGGED(aubio_pvoc_rdo(pv, shorter, out));
    fvec_set_all(brief, (smpl_t)0.5);
    EXPECT_LOGGED(aubio_pvoc_do(pv, brief, g));
    EXPECT_LOGGED(aubio_pvoc_do_norm(pv, brief, g));
    EXPECT_LOGGED(aubio_pvoc_rdo(pv, g, brief));
    for (i = 0; i < brief->length; i++)
      if (brief->data[i] != (smpl_t)0.5)
        err = 1;
    for (i = 0; i < g->length; i++)
      if (g->norm[i] != h->norm[i] || g->phas[i] != h->phas[i])
        err = 1;
    for (i = 0; i < hop_s; i++)
      if (out->data[i] != refout->data[i])
        err = 1;
  }
  if (err)
    PRINT_ERR("a refused call changed the phase vocoder or its output\n");
  del_aubio_pvoc(pv);
  del_aubio_pvoc(ref);
  del_fvec(in);
  del_fvec(other);
  del_fvec(out);
  del_fvec(refout);
  del_cvec(g);
  del_cvec(h);
  del_cvec(shorter);
  del_cvec(longer);
  del_fvec(brief);
  return err;
}

int main(void) {
  if (test_hop_above_half_window())
    return 1;
  if (test_spectrum_length())
    return 1;
  if (test_invalid_input())
    return 1;

  uint_t n = 6;             // compute n times
  uint_t win_s = 32;        // window size
  uint_t hop_s = win_s / 4; // hop size

  fvec_t *in = new_fvec(hop_s);       // input buffer
  cvec_t *fftgrain = new_cvec(win_s); // fft norm and phase
  fvec_t *out = new_fvec(hop_s);      // output buffer

  // allocate fft and other memory space
  aubio_pvoc_t *pv = new_aubio_pvoc(win_s, hop_s);

  EXPECT_LOGGED(if (new_aubio_pvoc(win_s, 0)) return 1);

  if (aubio_pvoc_get_win(pv) != win_s)
    return 1;
  if (aubio_pvoc_get_hop(pv) != hop_s)
    return 1;

  if (aubio_pvoc_set_window(pv, "hanningz") != 0)
    return 1;
  EXPECT_LOGGED(if (aubio_pvoc_set_window(pv, NULL) == 0) return 1);

  // fill input with some data
  fvec_set_all(in, 1.);
  fvec_print(in);

  while (n--) {
    // get some fresh input data
    // ..

    // execute phase vocoder
    aubio_pvoc_do(pv, in, fftgrain);

    // do something with fftgrain
    // ...
    cvec_print(fftgrain);

    // optionally rebuild the signal
    aubio_pvoc_rdo(pv, fftgrain, out);

    // and do something with the result
    // ...
    fvec_print(out);
  }

  // clean up
  del_fvec(in);
  del_cvec(fftgrain);
  del_fvec(out);
  del_aubio_pvoc(pv);
  aubio_cleanup();

  return 0;
}
