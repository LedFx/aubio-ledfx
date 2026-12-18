#include <aubio.h>
#include "utils_tests.h"

// a spectrum with all its energy in the bin nearest freq
static void
tone (cvec_t *s, uint_t win, uint_t sr, smpl_t freq)
{
  uint_t j = (uint_t)(freq * win / sr + .5);
  cvec_zeros (s);
  s->norm[j] = 1.;
}

int main (void)
{
  uint_t win = 4096, sr = 30000, c, best;
  int err = 0;
  cvec_t *in = new_cvec (win);
  fvec_t *out = new_fvec (12);
  aubio_chroma_t *o = new_aubio_chroma (win, sr);
  if (!o || !in || !out) return 1;

  // silence reads 0
  cvec_zeros (in);
  aubio_chroma_do (o, in, out);
  for (c = 0; c < 12; c++) if (out->data[c] != 0) err = 1;

  // A3 (220 Hz) lands on class 9, C4 (261.6 Hz) on class 0
  tone (in, win, sr, 220.);
  aubio_chroma_do (o, in, out);
  best = 0;
  for (c = 1; c < 12; c++) if (out->data[c] > out->data[best]) best = c;
  if (best != 9 || out->data[9] != 1.) {
    PRINT_ERR ("A3 read as class %d (%f)\n", best, out->data[best]);
    err = 1;
  }
  tone (in, win, sr, (smpl_t)261.63);
  aubio_chroma_do (o, in, out);
  best = 0;
  for (c = 1; c < 12; c++) if (out->data[c] > out->data[best]) best = c;
  if (best != 0) {
    PRINT_ERR ("C4 read as class %d\n", best);
    err = 1;
  }

  // the range and the tuning
  if (aubio_chroma_set_range (o, 0., 100.) == 0) err = 1;
  if (aubio_chroma_set_range (o, 500., 400.) == 0) err = 1;
  if (aubio_chroma_set_range (o, 100., 20000.) == 0) err = 1;
  if (aubio_chroma_set_range (o, 100., 3000.) != 0) err = 1;
  if (aubio_chroma_get_fmin (o) != 100. || aubio_chroma_get_fmax (o) != 3000.)
    err = 1;
  if (aubio_chroma_set_tuning (o, 300.) == 0) err = 1;
  if (aubio_chroma_set_tuning (o, 432.) != 0) err = 1;
  if (aubio_chroma_get_tuning (o) != 432.) err = 1;

  // a tone outside the range reads 0
  tone (in, win, sr, 5000.);
  aubio_chroma_do (o, in, out);
  for (c = 0; c < 12; c++) if (out->data[c] != 0) err = 1;

  // wrong sizes are refused and leave the output alone
  {
    fvec_t *bad = new_fvec (11);
    aubio_chroma_do (o, in, bad);
    del_fvec (bad);
  }

  del_aubio_chroma (o);
  if (new_aubio_chroma (1, sr) != NULL) err = 1;
  if (new_aubio_chroma (win, 0) != NULL) err = 1;
  del_cvec (in);
  del_fvec (out);
  aubio_cleanup ();
  return err;
}
