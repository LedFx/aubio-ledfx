/* aubio_chroma_t: a magnitude spectrum folded onto the 12 pitch classes */
#include <aubio.h>
#include "utils_tests.h"

#define WIN 4096
#define SR 30000

// a spectrum with all its energy in the bin nearest freq
static void tone(cvec_t *s, smpl_t freq) {
  uint_t j = (uint_t)(freq * WIN / SR + .5);
  cvec_zeros(s);
  s->norm[j] = 1.;
}

static uint_t argmax(const fvec_t *v) {
  uint_t c, best = 0;
  for (c = 1; c < v->length; c++)
    if (v->data[c] > v->data[best])
      best = c;
  return best;
}

// the same weights in double: each bin from fmin to fmax adds its power to
// its two nearest pitch classes, then the 12 sums over the largest
static void reference(const cvec_t *s, double fmin, double fmax, double a4,
                      double *out) {
  double df = (double)SR / WIN, peak = 0.;
  uint_t j, c;
  for (c = 0; c < 12; c++)
    out[c] = 0.;
  for (j = 1; j < s->length; j++) {
    double f = j * df, p = (double)s->norm[j] * s->norm[j], x, w;
    int k;
    if (f < fmin || f > fmax)
      continue;
    x = 57. + 12. * log2(f / a4);
    k = (int)floor(x);
    w = 1. - (x - k);
    out[((k % 12) + 12) % 12] += w * p;
    out[(((k + 1) % 12) + 12) % 12] += (1. - w) * p;
  }
  for (c = 0; c < 12; c++)
    if (out[c] > peak)
      peak = out[c];
  for (c = 0; c < 12; c++)
    out[c] = peak > 0 ? out[c] / peak : 0.;
}

static int check_reference(aubio_chroma_t *o, cvec_t *in, fvec_t *out,
                           double fmin, double fmax, double a4) {
  double ref[12], worst = 0.;
  uint_t j, c, frame;
  for (frame = 0; frame < 20; frame++) {
    for (j = 0; j < in->length; j++) {
      double r = (double)rand() / RAND_MAX;
      in->norm[j] = (smpl_t)(r * r * r);
    }
    aubio_chroma_do(o, in, out);
    reference(in, fmin, fmax, a4, ref);
    for (c = 0; c < 12; c++) {
      double e = fabs(out->data[c] - ref[c]);
      if (e > worst)
        worst = e;
    }
  }
  PRINT_MSG("chroma %.0f-%.0f Hz, A4 %.1f Hz: worst error %g\n", fmin, fmax, a4,
            worst);
  return worst > 1e-4;
}

int main(void) {
  uint_t c;
  int midi, err = 0;
  cvec_t *in = new_cvec(WIN);
  fvec_t *out = new_fvec(12);
  aubio_chroma_t *o = new_aubio_chroma(WIN, SR);
  if (!o || !in || !out)
    return 1;

  // the defaults
  if (aubio_chroma_get_fmin(o) != 80. || aubio_chroma_get_fmax(o) != 1000. ||
      aubio_chroma_get_tuning(o) != 440.) {
    PRINT_ERR("unexpected defaults\n");
    err = 1;
  }

  // silence reads 0
  cvec_zeros(in);
  aubio_chroma_do(o, in, out);
  for (c = 0; c < 12; c++)
    if (out->data[c] != 0)
      err = 1;

  // every note from C3 to B5 lands on its pitch class, which reads 1
  for (midi = 48; midi < 84; midi++) {
    tone(in, (smpl_t)(440. * pow(2., (midi - 69) / 12.)));
    aubio_chroma_do(o, in, out);
    if (argmax(out) != (uint_t)(midi % 12) || out->data[argmax(out)] != 1.) {
      PRINT_ERR("midi %d read as class %d\n", midi, argmax(out));
      err = 1;
    }
  }

  // the weights, against the double-precision formula
  srand(1);
  err |= check_reference(o, in, out, 80., 1000., 440.);

  // the range and the tuning
  EXPECT_LOGGED(if (!aubio_chroma_set_range(o, 0., 100.)) return 1);
  EXPECT_LOGGED(if (!aubio_chroma_set_range(o, 500., 400.)) return 1);
  EXPECT_LOGGED(if (!aubio_chroma_set_range(o, 100., 20000.)) return 1);
  EXPECT_LOGGED(if (!aubio_chroma_set_tuning(o, 300.)) return 1);
  EXPECT_LOGGED(if (!aubio_chroma_set_tuning(o, 500.)) return 1);
  // a refused value keeps the old one
  if (aubio_chroma_get_fmin(o) != 80. || aubio_chroma_get_tuning(o) != 440.)
    err = 1;
  if (aubio_chroma_set_range(o, 100., 3000.) != 0)
    err = 1;
  if (aubio_chroma_get_fmin(o) != 100. || aubio_chroma_get_fmax(o) != 3000.)
    err = 1;
  if (aubio_chroma_set_tuning(o, 432.) != 0)
    err = 1;
  if (aubio_chroma_get_tuning(o) != 432.)
    err = 1;
  err |= check_reference(o, in, out, 100., 3000., 432.);

  // a tuning a semitone low reads a 440 Hz tone as A#
  if (aubio_chroma_set_tuning(o, (smpl_t)415.30) != 0)
    err = 1;
  tone(in, 440.);
  aubio_chroma_do(o, in, out);
  if (argmax(out) != 10) {
    PRINT_ERR("440 Hz with A4 = 415.3 Hz read as class %d\n", argmax(out));
    err = 1;
  }

  // a large finite magnitude does not overflow, and NaN and infinite bins
  // are left out
  if (aubio_chroma_set_tuning(o, 440.) != 0)
    err = 1;
  tone(in, 440.);
  in->norm[(uint_t)(261.63 * WIN / SR + .5)] = (smpl_t)1e-3;
  for (c = 0; c < in->length; c++)
    in->norm[c] *= (smpl_t)2e19;
  in->norm[(uint_t)(330. * WIN / SR + .5)] = (smpl_t)INFINITY;
  in->norm[(uint_t)(392. * WIN / SR + .5)] = (smpl_t)NAN;
  aubio_chroma_do(o, in, out);
  for (c = 0; c < 12; c++) {
    if (!(out->data[c] >= 0 && out->data[c] <= 1)) {
      PRINT_ERR("class %d read %f with large magnitudes\n", c, out->data[c]);
      err = 1;
    }
  }
  if (argmax(out) != 9 || out->data[0] <= 0) {
    PRINT_ERR("large magnitudes: A read as class %d, C %f\n", argmax(out),
              out->data[0]);
    err = 1;
  }
  // only non-finite energy reads 0
  cvec_zeros(in);
  in->norm[(uint_t)(440. * WIN / SR + .5)] = (smpl_t)INFINITY;
  aubio_chroma_do(o, in, out);
  for (c = 0; c < 12; c++)
    if (out->data[c] != 0)
      err = 1;

  // a tone outside the range reads 0
  tone(in, 5000.);
  aubio_chroma_do(o, in, out);
  for (c = 0; c < 12; c++)
    if (out->data[c] != 0)
      err = 1;

  // wrong sizes are refused
  {
    fvec_t *bad = new_fvec(11);
    cvec_t *badin = new_cvec(1024);
    EXPECT_LOGGED(aubio_chroma_do(o, in, bad));
    EXPECT_LOGGED(aubio_chroma_do(o, badin, out));
    del_fvec(bad);
    del_cvec(badin);
  }

  del_aubio_chroma(o);
  EXPECT_LOGGED(if (new_aubio_chroma(1, SR)) return 1);
  EXPECT_LOGGED(if (new_aubio_chroma(WIN, 0)) return 1);
  del_cvec(in);
  del_fvec(out);
  aubio_cleanup();
  return err;
}
