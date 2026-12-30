#include <aubio.h>
#include "utils_tests.h"

int main(void) {
  uint_t n, i;
  uint_t win_s = 1024; // window size
  uint_t hop_s = 256;  // hop size
  uint_t k = 33; // bin of the sine: its frequency is k * samplerate / win_s
  double phase = 0.;
  double in_energy = 0., stead_energy = 0.;
  uint_t jumped = 0;

  // create some vectors
  fvec_t *in = new_fvec(hop_s);       // input buffer
  cvec_t *fftgrain = new_cvec(win_s); // fft norm and phase
  cvec_t *cstead = new_cvec(win_s);   // fft norm and phase
  cvec_t *ctrans = new_cvec(win_s);   // fft norm and phase
  fvec_t *stead = new_fvec(hop_s);    // output buffer
  fvec_t *trans = new_fvec(hop_s);    // output buffer

  // create phase vocoder for analysis of input signal
  aubio_pvoc_t *pv = new_aubio_pvoc(win_s, hop_s);
  // create transient/steady-state separation object
  aubio_tss_t *tss = new_aubio_tss(win_s, hop_s);
  // create phase vocoder objects for synthesis of output signals
  aubio_pvoc_t *pvt = new_aubio_pvoc(win_s, hop_s);
  aubio_pvoc_t *pvs = new_aubio_pvoc(win_s, hop_s);

  // A bin is steady while its phase advances evenly: tss compares the second
  // difference of the phase with parm = threshold * 2pi * hop_s /
  // (win_s / 2 + 1), and with (alpha + beta) * parm once the bin is steady.
  // With these settings the two are 0.09 and 0.66 radians; with the default
  // threshold of 0.25 the second is above pi, so no jump would show. The jump of
  // 2.5 radians below enters the window over 4 hops, and on the second one the
  // second difference is about 1.1 radians, well above both.
  aubio_tss_set_alpha(tss, 4.);
  aubio_tss_set_beta(tss, 3.);
  aubio_tss_set_threshold(tss, (smpl_t).03);

  // refused, and the settings above stay, or the sine below would be lost
  EXPECT_LOGGED(assert(aubio_tss_set_alpha(tss, NAN)));
  EXPECT_LOGGED(assert(aubio_tss_set_alpha(tss, INFINITY)));
  EXPECT_LOGGED(assert(aubio_tss_set_beta(tss, NAN)));
  EXPECT_LOGGED(assert(aubio_tss_set_beta(tss, -INFINITY)));
  EXPECT_LOGGED(assert(aubio_tss_set_threshold(tss, NAN)));
  EXPECT_LOGGED(assert(aubio_tss_set_threshold(tss, INFINITY)));

  /* execute stft */
  for (n = 0; n < 36; n++) {
    if (n == 20)
      phase += 2.5; // the sine's phase jumps
    if (n == 32)
      aubio_tss_set_threshold(tss, 0.);
    for (i = 0; i < hop_s; i++) {
      in->data[i] = (smpl_t)(.5 * sin(phase));
      phase += 2. * M_PI * k / win_s;
    }

    // fftgrain = pv(in)
    aubio_pvoc_do(pv, in, fftgrain);
    // ctrans, cstead = tss (fftgrain)
    aubio_tss_do(tss, fftgrain, ctrans, cstead);
    // stead = pvt_inverse (cstead)
    // trans = pvt_inverse (ctrans)
    aubio_pvoc_rdo(pvt, cstead, stead);
    aubio_pvoc_rdo(pvs, ctrans, trans);

    // once the window is full, and again some hops after the jump, the sine is
    // in the steady part only
    if ((n >= 8 && n < 20) || (n >= 28 && n < 32)) {
      assert(fftgrain->norm[k] > 0);
      assert(cstead->norm[k] == fftgrain->norm[k]);
      assert(ctrans->norm[k] == 0);
    }
    // soon after the jump it is in the transient part instead
    if (n >= 20 && n < 24 && ctrans->norm[k] > 0 && cstead->norm[k] == 0)
      jumped = 1;
    // with a threshold of 0 nothing is steady
    if (n >= 32) {
      for (i = 0; i < cstead->length; i++)
        assert(cstead->norm[i] == 0);
    }
    // the steady part gives the sine back at the same level
    if (n >= 8 && n < 20) {
      for (i = 0; i < hop_s; i++) {
        in_energy += (double)in->data[i] * in->data[i];
        stead_energy += (double)stead->data[i] * stead->data[i];
      }
    }
  }
  assert(jumped);
  PRINT_MSG("rms of the steady part / rms of the input: %f\n",
            sqrt(stead_energy / in_energy));
  assert(fabs(sqrt(stead_energy / in_energy) - 1.) < .05);

  del_aubio_pvoc(pv);
  del_aubio_pvoc(pvt);
  del_aubio_pvoc(pvs);
  del_aubio_tss(tss);

  del_fvec(in);
  del_cvec(fftgrain);
  del_cvec(cstead);
  del_cvec(ctrans);
  del_fvec(stead);
  del_fvec(trans);

  aubio_cleanup();

  return 0;
}
