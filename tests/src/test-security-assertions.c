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
