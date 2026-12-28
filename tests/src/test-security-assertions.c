/* Each case makes one wrong call that an assertion of the library must stop.
 * Built only with -Dassertions=true or a debug build type (tests/meson.build).
 *
 * Usage: test-security-assertions <case>
 *
 * A case passes only if its own assertion message, with its numbers and from
 * its source file, was logged before the abort. SIGABRT alone proves nothing:
 * AddressSanitizer with abort_on_error=1, malloc and the fortified string
 * functions end in it too, and so does the assertion of a deeper function.
 */

#define AUBIO_UNSTABLE 1
#include <aubio.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Sizes of the objects below; a spectrum of WIN has WIN / 2 + 1 bins. */
#define WIN 1024
#define HOP 512

static const char *expected;
static const char *source;
static volatile sig_atomic_t logged = 0;

static void check_log(sint_t level, const char_t *message, void *data)
{
  (void)level;
  (void)data;
  if (strstr(message, expected) && strstr(message, source)) logged = 1;
  fputs(message, stderr);
}

static void on_abort(int sig)
{
  (void)sig;
  _Exit(logged ? 0 : 1);
}

/* A case returns only if nothing stopped it, or if its setup failed. */

/* The process ends with the case, so what these make is never freed. */

static fvec_t *vec(uint_t length)
{
  fvec_t *v = new_fvec(length);
  if (!v) exit(1);
  return v;
}

/* The spectrum of a window of `win` samples. */
static cvec_t *grain(uint_t win)
{
  cvec_t *c = new_cvec(win);
  if (!c) exit(1);
  return c;
}

/* The two sizes of the matrix differ so that a check against the wrong one
 * lets the call through. */
static fmat_t *mat(void)
{
  fmat_t *m = new_fmat(2, 10);
  if (!m) exit(1);
  return m;
}

static aubio_fft_t *fft(void)
{
  aubio_fft_t *s = new_aubio_fft(WIN);
  if (!s) exit(1);
  return s;
}

static void case_bounds(void)
{
  fvec_t *v = vec(10);
  fvec_get_sample(v, v->length);
}

static void case_null(void)
{
  fvec_get_sample(NULL, 0);
}

static void case_length(void)
{
  aubio_pvoc_t *pv = new_aubio_pvoc(WIN, HOP);
  if (pv) aubio_pvoc_do(pv, vec(HOP / 2), grain(WIN));
}

static void case_fvec_set(void)
{
  fvec_t *v = vec(10);
  fvec_set_sample(v, 1., v->length);
}

static void case_cvec_norm_set(void)
{
  cvec_t *spec = grain(10);
  cvec_norm_set_sample(spec, 1., spec->length);
}

static void case_cvec_phas_set(void)
{
  cvec_t *spec = grain(10);
  cvec_phas_set_sample(spec, 1., spec->length);
}

static void case_cvec_norm_get(void)
{
  cvec_t *spec = grain(10);
  cvec_norm_get_sample(spec, spec->length);
}

static void case_cvec_phas_get(void)
{
  cvec_t *spec = grain(10);
  cvec_phas_get_sample(spec, spec->length);
}

static void case_fmat_set_channel(void)
{
  fmat_t *m = mat();
  fmat_set_sample(m, 1., m->height, 0);
}

static void case_fmat_set_position(void)
{
  fmat_t *m = mat();
  fmat_set_sample(m, 1., 0, m->length);
}

static void case_fmat_get_channel(void)
{
  fmat_t *m = mat();
  fmat_get_sample(m, m->height, 0);
}

static void case_fmat_get_position(void)
{
  fmat_t *m = mat();
  fmat_get_sample(m, 0, m->length);
}

static void case_fmat_channel(void)
{
  fmat_t *m = mat();
  fvec_t channel;
  fmat_get_channel(m, m->height, &channel);
}

static void case_fmat_channel_data(void)
{
  fmat_t *m = mat();
  fmat_get_channel_data(m, m->height);
}

static void case_lvec_set(void)
{
  lvec_t *v = new_lvec(10);
  if (v) lvec_set_sample(v, 1., v->length);
}

static void case_lvec_get(void)
{
  lvec_t *v = new_lvec(10);
  if (v) lvec_get_sample(v, v->length);
}

static void case_peakpick_first(void)
{
  fvec_peakpick(vec(10), 0);
}

static void case_peakpick_last(void)
{
  fvec_t *v = vec(10);
  fvec_peakpick(v, v->length - 1);
}

static void case_fft_input(void)
{
  aubio_fft_do_complex(fft(), vec(WIN - 1), vec(WIN));
}

static void case_fft_compspec(void)
{
  aubio_fft_do_complex(fft(), vec(WIN), vec(WIN - 1));
}

static void case_fft_rdo_compspec(void)
{
  aubio_fft_rdo_complex(fft(), vec(WIN - 1), vec(WIN));
}

static void case_fft_rdo_output(void)
{
  aubio_fft_rdo_complex(fft(), vec(WIN), vec(WIN - 1));
}

/* WIN - 2 makes a spectrum one bin short of WIN's */

static void case_fft_phas(void)
{
  aubio_fft_get_phas(vec(WIN), grain(WIN - 2));
}

static void case_fft_norm(void)
{
  aubio_fft_get_norm(vec(WIN), grain(WIN - 2));
}

static void case_fft_imag(void)
{
  aubio_fft_get_imag(grain(WIN - 2), vec(WIN));
}

static void case_fft_real(void)
{
  aubio_fft_get_real(grain(WIN - 2), vec(WIN));
}

static void case_pvoc_rdo(void)
{
  aubio_pvoc_t *pv = new_aubio_pvoc(WIN, HOP);
  if (!pv) return;
  aubio_pvoc_rdo(pv, grain(WIN), vec(HOP - 1));
}

/* These descriptors keep a value per bin from one call to the next, so every
 * spectrum needs the number of bins they were made for. */
static void specdesc(const char *method)
{
  aubio_specdesc_t *o = new_aubio_specdesc(method, WIN);
  if (!o) return;
  aubio_specdesc_do(o, grain(WIN + 2), vec(1));
}

static void case_complex(void) { specdesc("complex"); }
static void case_phase(void) { specdesc("phase"); }
static void case_wphase(void) { specdesc("wphase"); }
static void case_specdiff(void) { specdesc("specdiff"); }
static void case_kl(void) { specdesc("kl"); }
static void case_mkl(void) { specdesc("mkl"); }
static void case_specflux(void) { specdesc("specflux"); }
static void case_superflux(void) { specdesc("superflux"); }

/* The sizes are those of the windows the three spectra come from. */
static void tss(uint_t input, uint_t trans, uint_t stead)
{
  aubio_tss_t *o = new_aubio_tss(WIN, HOP);
  if (!o) return;
  aubio_tss_do(o, grain(input), grain(trans), grain(stead));
}

static void case_tss_input(void) { tss(WIN + 2, WIN, WIN); }
static void case_tss_trans(void) { tss(WIN, WIN - 2, WIN); }
static void case_tss_stead(void) { tss(WIN, WIN, WIN - 2); }

static void case_filtfilt(void)
{
  aubio_filter_t *f = new_aubio_filter(3);
  if (!f) return;
  aubio_filter_do_filtfilt(f, vec(HOP), vec(HOP - 1));
}

static void case_beattracking(void)
{
  aubio_beattracking_t *bt = new_aubio_beattracking(WIN, HOP, 44100);
  if (!bt) return;
  aubio_beattracking_do(bt, vec(WIN - 1), vec(WIN / 4));
}

static void case_notes(void)
{
  aubio_notes_t *o = new_aubio_notes("default", WIN, HOP, 44100);
  if (!o) return;
  aubio_notes_do(o, vec(HOP), vec(2));
}

/* A block longer than the buffer, which the hop is slid into */
static void case_pitch_slideblock(void)
{
  aubio_pitch_t *o = new_aubio_pitch("yin", WIN, HOP, 44100);
  if (!o) return;
  aubio_pitch_do(o, vec(WIN + 1), vec(1));
}

static void case_pitchfcomb(void)
{
  aubio_pitchfcomb_t *o = new_aubio_pitchfcomb(WIN, HOP);
  if (!o) return;
  aubio_pitchfcomb_do(o, vec(WIN + 1), vec(1));
}

static void case_pitchmcomb(void)
{
  aubio_pitchmcomb_t *o = new_aubio_pitchmcomb(WIN, HOP);
  if (!o) return;
  aubio_pitchmcomb_do(o, grain(WIN - 2), vec(1));
}

static void case_pitchschmitt(void)
{
  aubio_pitchschmitt_t *o = new_aubio_pitchschmitt(WIN);
  if (!o) return;
  aubio_pitchschmitt_do(o, vec(WIN + 1), vec(1));
}

static void case_pitchspecacf(void)
{
  aubio_pitchspecacf_t *o = new_aubio_pitchspecacf(WIN);
  if (!o) return;
  aubio_pitchspecacf_do(o, vec(WIN + 1), vec(1));
}

static void case_pitchyin(void)
{
  aubio_pitchyin_t *o = new_aubio_pitchyin(WIN);
  if (!o) return;
  aubio_pitchyin_do(o, vec(WIN - 1), vec(1));
}

static void case_vecmul_output(void)
{
  fmat_vecmul(mat(), vec(10), vec(1));
}

static void case_vecmul_scale(void)
{
  fmat_vecmul(mat(), vec(9), vec(2));
}

static void case_moving_thres(void)
{
  fvec_moving_thres(vec(10), vec(2), 1, 1, 5);
}

static void case_autocorr(void)
{
  aubio_autocorr(vec(10), vec(9));
}

static const struct {
  const char *name;
  void (*run)(void);
  const char *message;
  const char *file;
} cases[] = {
  { "bounds", case_bounds,
    "bounds check failed: index 10 >= length 10 at ", "fvec.c:" },
  { "null", case_null,
    "null pointer check failed at ", "fvec.c:" },
  { "length", case_length,
    "length check failed: got 256, expected 512 at ", "phasevoc.c:" },
  { "fvec-set", case_fvec_set,
    "bounds check failed: index 10 >= length 10 at ", "fvec.c:" },
  { "cvec-norm-set", case_cvec_norm_set,
    "bounds check failed: index 6 >= length 6 at ", "cvec.c:" },
  { "cvec-phas-set", case_cvec_phas_set,
    "bounds check failed: index 6 >= length 6 at ", "cvec.c:" },
  { "cvec-norm-get", case_cvec_norm_get,
    "bounds check failed: index 6 >= length 6 at ", "cvec.c:" },
  { "cvec-phas-get", case_cvec_phas_get,
    "bounds check failed: index 6 >= length 6 at ", "cvec.c:" },
  { "fmat-set-channel", case_fmat_set_channel,
    "bounds check failed: index 2 >= length 2 at ", "fmat.c:" },
  { "fmat-set-position", case_fmat_set_position,
    "bounds check failed: index 10 >= length 10 at ", "fmat.c:" },
  { "fmat-get-channel", case_fmat_get_channel,
    "bounds check failed: index 2 >= length 2 at ", "fmat.c:" },
  { "fmat-get-position", case_fmat_get_position,
    "bounds check failed: index 10 >= length 10 at ", "fmat.c:" },
  { "fmat-channel", case_fmat_channel,
    "bounds check failed: index 2 >= length 2 at ", "fmat.c:" },
  { "fmat-channel-data", case_fmat_channel_data,
    "bounds check failed: index 2 >= length 2 at ", "fmat.c:" },
  { "lvec-set", case_lvec_set,
    "bounds check failed: index 10 >= length 10 at ", "lvec.c:" },
  { "lvec-get", case_lvec_get,
    "bounds check failed: index 10 >= length 10 at ", "lvec.c:" },
  { "peakpick-first", case_peakpick_first,
    "assertion failed: pos > 0 at ", "mathutils.c:" },
  { "peakpick-last", case_peakpick_last,
    "bounds check failed: index 9 >= length 9 at ", "mathutils.c:" },
  { "fft-input", case_fft_input,
    "length check failed: got 1023, expected 1024 at ", "fft.c:" },
  { "fft-compspec", case_fft_compspec,
    "length check failed: got 1023, expected 1024 at ", "fft.c:" },
  { "fft-rdo-compspec", case_fft_rdo_compspec,
    "length check failed: got 1023, expected 1024 at ", "fft.c:" },
  { "fft-rdo-output", case_fft_rdo_output,
    "length check failed: got 1023, expected 1024 at ", "fft.c:" },
  { "fft-phas", case_fft_phas,
    "length check failed: got 512, expected 513 at ", "fft.c:" },
  { "fft-norm", case_fft_norm,
    "length check failed: got 512, expected 513 at ", "fft.c:" },
  { "fft-imag", case_fft_imag,
    "length check failed: got 512, expected 513 at ", "fft.c:" },
  { "fft-real", case_fft_real,
    "length check failed: got 512, expected 513 at ", "fft.c:" },
  { "pvoc-rdo", case_pvoc_rdo,
    "length check failed: got 511, expected 512 at ", "phasevoc.c:" },
  { "complex", case_complex,
    "length check failed: got 514, expected 513 at ", "specdesc.c:" },
  { "phase", case_phase,
    "length check failed: got 514, expected 513 at ", "specdesc.c:" },
  { "wphase", case_wphase,
    "length check failed: got 514, expected 513 at ", "specdesc.c:" },
  { "specdiff", case_specdiff,
    "length check failed: got 514, expected 513 at ", "specdesc.c:" },
  { "kl", case_kl,
    "length check failed: got 514, expected 513 at ", "specdesc.c:" },
  { "mkl", case_mkl,
    "length check failed: got 514, expected 513 at ", "specdesc.c:" },
  { "specflux", case_specflux,
    "length check failed: got 514, expected 513 at ", "specdesc.c:" },
  { "superflux", case_superflux,
    "length check failed: got 514, expected 513 at ", "specdesc.c:" },
  { "tss-input", case_tss_input,
    "length check failed: got 514, expected 513 at ", "tss.c:" },
  { "tss-trans", case_tss_trans,
    "length check failed: got 512, expected 513 at ", "tss.c:" },
  { "tss-stead", case_tss_stead,
    "length check failed: got 512, expected 513 at ", "tss.c:" },
  { "filtfilt", case_filtfilt,
    "assertion failed: tmp->length >= in->length at ", "filter.c:" },
  { "beattracking", case_beattracking,
    "length check failed: got 1023, expected 1024 at ", "beattracking.c:" },
  { "notes", case_notes,
    "length check failed: got 2, expected 3 at ", "notes.c:" },
  { "pitch-slideblock", case_pitch_slideblock,
    "assertion failed: ibuf->length <= p->buf->length at ", "pitch.c:" },
  { "pitchfcomb", case_pitchfcomb,
    "assertion failed: input->length <= p->fftSize at ", "pitchfcomb.c:" },
  { "pitchmcomb", case_pitchmcomb,
    "length check failed: got 512, expected 513 at ", "pitchmcomb.c:" },
  { "pitchschmitt", case_pitchschmitt,
    "assertion failed: input->length <= p->blockSize at ", "pitchschmitt.c:" },
  { "pitchspecacf", case_pitchspecacf,
    "length check failed: got 1025, expected 1024 at ", "pitchspecacf.c:" },
  { "pitchyin", case_pitchyin,
    "assertion failed: input->length / 2 == o->yin->length at ", "pitchyin.c:" },
  { "vecmul-output", case_vecmul_output,
    "length check failed: got 1, expected 2 at ", "fmat.c:" },
  { "vecmul-scale", case_vecmul_scale,
    "length check failed: got 9, expected 10 at ", "fmat.c:" },
  { "moving-thres", case_moving_thres,
    "length check failed: got 2, expected 3 at ", "mathutils.c:" },
  { "autocorr", case_autocorr,
    "assertion failed: output->length >= input->length at ", "mathutils.c:" },
};

int main(int argc, char **argv)
{
  size_t i;

  if (argc != 2) {
    fprintf(stderr, "usage: %s <case>\n", argv[0]);
    return 1;
  }
  for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
    if (strcmp(argv[1], cases[i].name) == 0) {
      expected = cases[i].message;
      source = cases[i].file;
      aubio_log_set_level_function(AUBIO_LOG_ERR, check_log, NULL);
      signal(SIGABRT, on_abort);
      cases[i].run();
      return 1;
    }
  }
  fprintf(stderr, "unknown case: %s\n", argv[1]);
  return 1;
}
