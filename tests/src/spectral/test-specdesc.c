#include <aubio.h>
#include "utils_tests.h"

static int test_level_independent (const char_t *method, smpl_t power);
static int test_superflux (void);

int main (void)
{
  uint_t win_s = 1024; // window size
  cvec_t *in = new_cvec (win_s); // input buffer
  fvec_t *out = new_fvec (1); // output spectral descriptor

  aubio_specdesc_t *o;
  int err = 0;

  o = new_aubio_specdesc ("energy", win_s);
  aubio_specdesc_do (o, in, out);
  del_aubio_specdesc (o);

  o = new_aubio_specdesc ("energy", win_s);
  aubio_specdesc_do (o, in, out);
  del_aubio_specdesc (o);

  o = new_aubio_specdesc ("hfc", win_s);
  aubio_specdesc_do (o, in, out);
  del_aubio_specdesc (o);

  o = new_aubio_specdesc ("complex", win_s);
  aubio_specdesc_do (o, in, out);
  del_aubio_specdesc (o);

  o = new_aubio_specdesc ("phase", win_s);
  aubio_specdesc_do (o, in, out);
  del_aubio_specdesc (o);

  o = new_aubio_specdesc ("kl", win_s);
  aubio_specdesc_do (o, in, out);
  del_aubio_specdesc (o);

  o = new_aubio_specdesc ("mkl", win_s);
  aubio_specdesc_do (o, in, out);
  del_aubio_specdesc (o);

  // rolloff is the index of the bin that reaches 95% of the energy, so it
  // ranges over [0, length - 1] and never reads past the last bin.
  o = new_aubio_specdesc ("rolloff", win_s);
  cvec_zeros(in);
  in->norm[0] = 1.0; // all energy in the first bin
  aubio_specdesc_do (o, in, out);
  if (out->data[0] != 0) {
    fprintf(stderr, "rolloff, energy in first bin: %f != 0\n", out->data[0]);
    return 1;
  }
  cvec_zeros(in);
  in->norm[in->length - 1] = 1.0; // all energy in the last bin
  aubio_specdesc_do (o, in, out);
  if (out->data[0] != (smpl_t)(in->length - 1)) {
    fprintf(stderr, "rolloff, energy in last bin: %f != %d\n", out->data[0], in->length - 1);
    return 1;
  }
  del_aubio_specdesc (o);

  del_cvec (in);
  del_fvec (out);

  // phase is the same at any level; wphase and specdiff scale with it
  err |= test_level_independent ("phase", 0.);
  err |= test_level_independent ("wphase", 1.);
  err |= test_level_independent ("specdiff", 1.);
  // superflux is in dB
  err |= test_level_independent ("superflux", 0.);
  err |= test_superflux ();

  aubio_cleanup ();

  return err;
}

// phase, wphase and specdiff left out the bins under an absolute magnitude
// of 0.1, so the same signal 40 dB quieter gave another descriptor. Run the
// signal at full scale and at -40 dB: each frame must give the same value,
// times gain^power.
static int test_level_independent (const char_t *method, smpl_t power)
{
  const uint_t win_s = 1024, hop_s = 256, n_frames = 200;
  const smpl_t gain = (smpl_t)0.01;
  uint_t f, i, seed = 1;
  double diff = 0., total = 0.;
  aubio_pvoc_t *pv[2] = { new_aubio_pvoc (win_s, hop_s),
    new_aubio_pvoc (win_s, hop_s) };
  aubio_specdesc_t *sd[2] = { new_aubio_specdesc (method, win_s),
    new_aubio_specdesc (method, win_s) };
  fvec_t *in[2] = { new_fvec (hop_s), new_fvec (hop_s) };
  cvec_t *grain = new_cvec (win_s);
  fvec_t *out[2] = { new_fvec (1), new_fvec (1) };
  for (f = 0; f < n_frames; f++) {
    // a decaying chord every 20 hops over noise at -50 dB
    for (i = 0; i < hop_s; i++) {
      uint_t n = f * hop_s + i;
      double since = (double)(n % (20 * hop_s));
      seed = seed * 1103515245u + 12345u;
      in[0]->data[i] = (smpl_t)((0.3 * sin (2. * M_PI * 440. * n / 44100.)
          + 0.2 * sin (2. * M_PI * 1250. * n / 44100.)) * exp (-since / 3000.)
          + 3e-3 * ((double)((seed >> 16) & 0x7fff) / 32767. - 0.5));
      in[1]->data[i] = gain * in[0]->data[i];
    }
    for (i = 0; i < 2; i++) {
      aubio_pvoc_do (pv[i], in[i], grain);
      aubio_specdesc_do (sd[i], grain, out[i]);
    }
    diff += fabs (out[1]->data[0] - pow (gain, power) * out[0]->data[0]);
    total += fabs (pow (gain, power) * out[0]->data[0]);
  }
  PRINT_MSG ("%s at -40 dB: %.2g%% off\n", method, 100. * diff / total);
  for (i = 0; i < 2; i++) {
    del_aubio_pvoc (pv[i]);
    del_aubio_specdesc (sd[i]);
    del_fvec (in[i]);
    del_fvec (out[i]);
  }
  del_cvec (grain);
  if (!(total > 0.) || diff > 1e-2 * total) {
    PRINT_ERR ("%s changes with the input level: %.2g%% off\n",
        method, 100. * diff / total);
    return 1;
  }
  return 0;
}

// superflux: 0 on a steady tone, and on a tone with vibrato of up to a mel
// band, which the maximum filter takes out; above 0 when a note starts
static int test_superflux (void)
{
  const uint_t win_s = 2048, hop_s = 512, samplerate = 44100;
  const uint_t onset_frame = 40, n_frames = 60;
  uint_t f, i, err = 0;
  smpl_t steady = 0., at_onset = 0.;
  aubio_pvoc_t *pv = new_aubio_pvoc (win_s, hop_s);
  aubio_specdesc_t *sd = new_aubio_specdesc ("superflux", win_s);
  fvec_t *in = new_fvec (hop_s), *out = new_fvec (1);
  cvec_t *grain = new_cvec (win_s);
  if (!pv || !sd || !in || !out || !grain) return 1;
  if (aubio_specdesc_get_samplerate (sd) != 44100) return 1;
  EXPECT_LOGGED (if (!aubio_specdesc_set_samplerate (sd, 0)) return 1);
  if (aubio_specdesc_set_samplerate (sd, samplerate)) return 1;
  for (f = 0; f < n_frames; f++) {
    for (i = 0; i < hop_s; i++) {
      double t = (double)(f * hop_s + i) / samplerate;
      // 440 Hz with a 6 Hz vibrato of 30 cents, then a note at 1500 Hz
      double phase = 2. * M_PI * 440. * t
        - 440. * 0.0175 / 6. * cos (2. * M_PI * 6. * t);
      in->data[i] = (smpl_t)(0.3 * sin (phase));
      if (f >= onset_frame) {
        in->data[i] += (smpl_t)(0.3 * sin (2. * M_PI * 1500. * t));
      }
    }
    aubio_pvoc_do (pv, in, grain);
    aubio_specdesc_do (sd, grain, out);
    if (f >= 8 && f < onset_frame && out->data[0] > steady) {
      steady = out->data[0];
    }
    if (f >= onset_frame && f < onset_frame + 4 && out->data[0] > at_onset) {
      at_onset = out->data[0];
    }
  }
  PRINT_MSG ("superflux: at most %.3f dB before the note, %.3f dB at it\n",
      steady, at_onset);
  if (steady > 0.1 * at_onset || at_onset < 0.1) {
    PRINT_ERR ("superflux: %.3f before the note, %.3f at it\n", steady,
        at_onset);
    err = 1;
  }
  del_aubio_pvoc (pv);
  del_aubio_specdesc (sd);
  del_fvec (in);
  del_fvec (out);
  del_cvec (grain);
  return err;
}
