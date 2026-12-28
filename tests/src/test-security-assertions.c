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
