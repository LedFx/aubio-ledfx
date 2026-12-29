#include "aubio.h"
#include "utils_tests.h"
#include "spectral/spectral_priv.h"

// aubio_pvoc_do_norm gives the norms aubio_pvoc_do gives, frame by frame, so
// every descriptor that never reads the phase gives the same output from
// either; onset and tempo choose between them with aubio_specdesc_reads_phase.

#define WIN_S 1024
#define HOP_S 256
#define N_FRAMES 64

static const char_t *norm_only[] = {
    "energy",   "hfc",     "specdiff",    "kl",       "mkl",   "specflux",
    "centroid", "spread",  "skewness",    "kurtosis", "slope", "decrease",
    "rolloff",  "default", "old_default", "superflux"};
static const char_t *with_phase[] = {"complex", "complexdomain", "phase",
                                     "wphase"};

#define N_ITEMS(a) (sizeof(a) / sizeof(a[0]))

// a decaying tone burst every 16 hops over a little noise, so the spectral
// descriptors see onsets and never a silent frame
static void fill_frame(fvec_t *in, uint_t frame, uint_t *seed) {
  uint_t i;
  for (i = 0; i < in->length; i++) {
    uint_t n = frame * in->length + i;
    uint_t since = n % (16 * HOP_S);
    *seed = *seed * 1103515245u + 12345u;
    in->data[i] =
        (smpl_t)(0.5 * sin(2. * M_PI * 440. * n / 44100.) *
                     exp(-(double)since / 2000.) +
                 0.01 * ((smpl_t)((*seed >> 16) & 0x7fff) / 32767. - 0.5));
  }
}

int main(void) {
  uint_t d, f, i, seed;
  fvec_t *in = new_fvec(HOP_S);
  cvec_t *full = new_cvec(WIN_S), *norm = new_cvec(WIN_S);
  fvec_t *out_full = new_fvec(1), *out_norm = new_fvec(1);

  for (d = 0; d < N_ITEMS(with_phase); d++) {
    aubio_specdesc_t *o = new_aubio_specdesc(with_phase[d], WIN_S);
    assert(o != NULL);
    assert(aubio_specdesc_reads_phase(o) == 1);
    del_aubio_specdesc(o);
  }

  for (d = 0; d < N_ITEMS(norm_only); d++) {
    aubio_pvoc_t *pv_full = new_aubio_pvoc(WIN_S, HOP_S);
    aubio_pvoc_t *pv_norm = new_aubio_pvoc(WIN_S, HOP_S);
    aubio_specdesc_t *sd_full = new_aubio_specdesc(norm_only[d], WIN_S);
    aubio_specdesc_t *sd_norm = new_aubio_specdesc(norm_only[d], WIN_S);
    assert(pv_full && pv_norm && sd_full && sd_norm);
    assert(aubio_specdesc_reads_phase(sd_full) == 0);

    seed = 1;
    for (f = 0; f < N_FRAMES; f++) {
      fill_frame(in, f, &seed);
      aubio_pvoc_do(pv_full, in, full);
      aubio_pvoc_do_norm(pv_norm, in, norm);
      for (i = 0; i < full->length; i++) {
        assert(norm->norm[i] == full->norm[i]);
      }
      aubio_specdesc_do(sd_full, full, out_full);
      aubio_specdesc_do(sd_norm, norm, out_norm);
      assert(out_norm->data[0] == out_full->data[0]);
    }

    del_aubio_specdesc(sd_full);
    del_aubio_specdesc(sd_norm);
    del_aubio_pvoc(pv_full);
    del_aubio_pvoc(pv_norm);
  }

  // the phase was never computed on the norm-only path
  for (i = 0; i < norm->length; i++) {
    assert(norm->phas[i] == 0.);
  }

  del_fvec(in);
  del_cvec(full);
  del_cvec(norm);
  del_fvec(out_full);
  del_fvec(out_norm);
  aubio_cleanup();
  return 0;
}
