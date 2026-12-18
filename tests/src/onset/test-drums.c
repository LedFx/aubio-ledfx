#include <aubio.h>
#include "utils_tests.h"

// 8 s at 30 kHz: a 60 Hz kick (fast decay) on every beat at 120 bpm, and a
// burst of noise above 8 kHz half way between, from 2 s on; silence before
static double last_noise = 0.;

static smpl_t
sample (uint_t n, uint_t sr, uint_t *seed)
{
  const double two_pi = 6.283185307179586;
  double t = (double)n / sr, beat = 0.5, tb, s = 0.;
  if (t < 2.) return 0.;
  tb = fmod (t - 2., beat);
  s += 0.8 * exp (-tb / 0.06) * sin (two_pi * 60. * tb);
  if (tb >= beat / 2 && tb < beat / 2 + 0.03) {
    double noise;
    *seed = *seed * 1103515245u + 12345u;
    noise = ((*seed >> 9) & 0xffff) / 32768. - 1.;
    // a crude high-pass: the difference of two samples
    s += 0.3 * (noise - last_noise) * exp (-(tb - beat / 2) / 0.01);
    last_noise = noise;
  }
  return (smpl_t)s;
}

int main (void)
{
  uint_t win = 1024, hop = 500, sr = 30000, n, i, seed = 1;
  uint_t hits[3] = { 0, 0, 0 }, early[3] = { 0, 0, 0 };
  int err = 0;
  fvec_t *in = new_fvec (hop), *out = new_fvec (6);
  cvec_t *spec = new_cvec (win);
  aubio_pvoc_t *pv = new_aubio_pvoc (win, hop);
  aubio_drums_t *o = new_aubio_drums (win, hop, sr);
  if (!in || !out || !spec || !pv || !o) return 1;
  for (n = 0; n + hop <= 8 * sr; n += hop) {
    for (i = 0; i < hop; i++) {
      smpl_t x = sample (n + i, sr, &seed);
      in->data[i] = x;
    }
    aubio_pvoc_do (pv, in, spec);
    aubio_drums_do (o, spec, out);
    for (i = 0; i < 3; i++) {
      if (out->data[i] > 0) {
        if (out->data[i] < 1) err = 1;   // a hit is at least 1
        if (n < 2 * sr) early[i]++;
        else hits[i]++;
      }
      if (out->data[3 + i] < 0) err = 1;
    }
  }
  // 12 kicks and 12 noise bursts after 2 s
  PRINT_MSG ("kick %d, snare %d, hat %d hits; %d %d %d in silence\n",
      hits[0], hits[1], hits[2], early[0], early[1], early[2]);
  if (early[0] || early[1] || early[2]) err = 1;
  if (hits[0] < 10 || hits[0] > 14) err = 1;
  if (hits[2] < 10 || hits[2] > 14) err = 1;

  if (aubio_drums_set_threshold (o, (smpl_t)0.1) == 0) err = 1;
  if (aubio_drums_set_threshold (o, 5.) == 0) err = 1;
  if (aubio_drums_set_threshold (o, 2.) != 0) err = 1;
  if (aubio_drums_get_threshold (o) != 2.) err = 1;
  aubio_drums_reset (o);

  // wrong sizes are refused
  {
    fvec_t *bad = new_fvec (3);
    aubio_drums_do (o, spec, bad);
    del_fvec (bad);
  }
  del_aubio_drums (o);
  if (new_aubio_drums (1, hop, sr) != NULL) err = 1;
  if (new_aubio_drums (win, 0, sr) != NULL) err = 1;
  if (new_aubio_drums (win, hop, 0) != NULL) err = 1;
  // a low rate: the hi-hat band is above Nyquist, still a valid object
  o = new_aubio_drums (win, hop, 8000);
  if (!o) err = 1;
  else {
    aubio_drums_do (o, spec, out);
    del_aubio_drums (o);
  }
  del_aubio_pvoc (pv);
  del_cvec (spec);
  del_fvec (in);
  del_fvec (out);
  aubio_cleanup ();
  return err;
}
