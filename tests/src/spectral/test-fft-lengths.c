#include <string.h>
#define AUBIO_UNSTABLE 1
#include "aubio.h"
#include "spectral/spectral_priv.h"
#include "utils_tests.h"

/* Each function of aubio_fft with a vector of a length it can't take: it must
   log one error and leave its outputs as they were. With longer vectors, where
   it takes them, the results are those of exact ones, bit for bit, and what
   lies after the window is not used. */

#define MARK ((smpl_t)42)

static uint_t errors = 0, messages = 0;

static void count_log(sint_t level, const char_t *message, void *data) {
  (void)message;
  (void)data;
  messages++;
  if (level == AUBIO_LOG_ERR)
    errors++;
}

/* n values of a signal, then marks */
static fvec_t *signal_vec(uint_t length, uint_t n) {
  uint_t i;
  fvec_t *v = new_fvec(length);
  if (!v)
    exit(1);
  for (i = 0; i < length; i++)
    v->data[i] = i < n ? (smpl_t)(sin(0.7 * i) - 0.3 * cos(2.1 * i)) : MARK;
  return v;
}

static fvec_t *marked_vec(uint_t length) { return signal_vec(length, 0); }

static void mark(cvec_t *c) {
  cvec_norm_set_all(c, MARK);
  cvec_phas_set_all(c, MARK);
}

/* the spectrum of a window of win samples, filled with marks */
static cvec_t *marked_grain(uint_t win) {
  cvec_t *c = new_cvec(win);
  if (!c)
    exit(1);
  mark(c);
  return c;
}

/* 1 if the first n values differ, or if one after them was written */
static int differs(const fvec_t *exact, const fvec_t *other) {
  uint_t i;
  if (memcmp(exact->data, other->data, exact->length * sizeof(smpl_t)))
    return 1;
  for (i = exact->length; i < other->length; i++)
    if (other->data[i] != MARK)
      return 1;
  return 0;
}

static int grain_differs(const cvec_t *a, const cvec_t *b) {
  return memcmp(a->norm, b->norm, a->length * sizeof(smpl_t)) ||
         memcmp(a->phas, b->phas, a->length * sizeof(smpl_t));
}

/* the same norms, and phases that were left alone */
static int norm_differs(const cvec_t *exact, const cvec_t *other) {
  uint_t i;
  for (i = 0; i < other->length; i++)
    if (other->phas[i] != MARK)
      return 1;
  return memcmp(exact->norm, other->norm, exact->length * sizeof(smpl_t));
}

static int fvec_written(const fvec_t *v) {
  uint_t i;
  for (i = 0; i < v->length; i++)
    if (v->data[i] != MARK)
      return 1;
  return 0;
}

static int cvec_written(const cvec_t *c) {
  uint_t i;
  for (i = 0; i < c->length; i++)
    if (c->norm[i] != MARK || c->phas[i] != MARK)
      return 1;
  return 0;
}

#define REFUSED(call, written)                                                 \
  do {                                                                         \
    errors = messages = 0;                                                     \
    call;                                                                      \
    if (errors != 1 || messages != 1 || (written)) {                           \
      PRINT_ERR("size %d: %s: %d errors, %d messages, output %s\n", n, #call,  \
                errors, messages, (written) ? "written" : "left");             \
      failed = 1;                                                              \
    }                                                                          \
  } while (0)

static int check_refused(uint_t n) {
  int failed = 0;
  aubio_fft_t *fft = new_aubio_fft(n);
  fvec_t *in = signal_vec(n, n), *shortin = signal_vec(n - 1, n);
  fvec_t *out = marked_vec(n), *shortout = marked_vec(n - 1);
  cvec_t *grain = marked_grain(n), *shortgrain = marked_grain(n - 2),
         *longgrain = marked_grain(n + 2);
  if (!fft)
    exit(1);

  REFUSED(aubio_fft_do_complex(fft, shortin, out), fvec_written(out));
  REFUSED(aubio_fft_do_complex(fft, in, shortout), fvec_written(shortout));
  REFUSED(aubio_fft_rdo_complex(fft, shortin, out), fvec_written(out));
  REFUSED(aubio_fft_rdo_complex(fft, in, shortout), fvec_written(shortout));

  REFUSED(aubio_fft_do(fft, shortin, grain), cvec_written(grain));
  REFUSED(aubio_fft_do(fft, in, shortgrain), cvec_written(shortgrain));
  REFUSED(aubio_fft_do(fft, in, longgrain), cvec_written(longgrain));
  REFUSED(aubio_fft_do_norm(fft, shortin, grain), cvec_written(grain));
  REFUSED(aubio_fft_do_norm(fft, in, shortgrain), cvec_written(shortgrain));
  REFUSED(aubio_fft_do_norm(fft, in, longgrain), cvec_written(longgrain));
  REFUSED(aubio_fft_rdo(fft, shortgrain, out), fvec_written(out));
  REFUSED(aubio_fft_rdo(fft, grain, shortout), fvec_written(shortout));

  REFUSED(aubio_fft_get_spectrum(in, shortgrain), cvec_written(shortgrain));
  REFUSED(aubio_fft_get_spectrum(in, longgrain), cvec_written(longgrain));
  REFUSED(aubio_fft_get_phas(in, shortgrain), cvec_written(shortgrain));
  REFUSED(aubio_fft_get_phas(in, longgrain), cvec_written(longgrain));
  REFUSED(aubio_fft_get_norm(in, shortgrain), cvec_written(shortgrain));
  REFUSED(aubio_fft_get_norm(in, longgrain), cvec_written(longgrain));
  REFUSED(aubio_fft_get_realimag(shortgrain, out), fvec_written(out));
  REFUSED(aubio_fft_get_imag(shortgrain, out), fvec_written(out));
  REFUSED(aubio_fft_get_real(shortgrain, out), fvec_written(out));

  del_aubio_fft(fft);
  del_fvec(in);
  del_fvec(shortin);
  del_fvec(out);
  del_fvec(shortout);
  del_cvec(grain);
  del_cvec(shortgrain);
  del_cvec(longgrain);
  return failed;
}

#define SAME(call, result_differs)                                             \
  do {                                                                         \
    errors = messages = 0;                                                     \
    call;                                                                      \
    if (messages != 0 || (result_differs)) {                                   \
      PRINT_ERR("size %d: %s: %d messages, or another result\n", n, #call,     \
                messages);                                                     \
      failed = 1;                                                              \
    }                                                                          \
  } while (0)

typedef void (*to_fvec_t)(const cvec_t *, fvec_t *);

static int check_longer(uint_t n) {
  int failed = 0;
  uint_t i;
  aubio_fft_t *fft = new_aubio_fft(n);
  fvec_t *in = signal_vec(n, n), *longin = signal_vec(2 * n, n);
  fvec_t *comp = marked_vec(n), *longcomp = marked_vec(2 * n);
  fvec_t *back = marked_vec(n), *longback = marked_vec(2 * n);
  cvec_t *grain = marked_grain(n), *other = marked_grain(n),
         *longgrain = marked_grain(2 * n);
  const to_fvec_t to_fvec[] = {aubio_fft_get_realimag, aubio_fft_get_imag,
                               aubio_fft_get_real};
  if (!fft)
    exit(1);

  SAME(aubio_fft_do_complex(fft, in, comp), 0);
  SAME(aubio_fft_do_complex(fft, longin, longcomp), differs(comp, longcomp));
  SAME(aubio_fft_rdo_complex(fft, comp, back), 0);
  SAME(aubio_fft_rdo_complex(fft, longcomp, longback), differs(back, longback));

  SAME(aubio_fft_do(fft, in, grain), 0);
  SAME(aubio_fft_do(fft, longin, other), grain_differs(grain, other));
  mark(other);
  SAME(aubio_fft_get_spectrum(comp, other), grain_differs(grain, other));
  mark(other);
  SAME(aubio_fft_get_phas(comp, other), 0);
  SAME(aubio_fft_get_norm(comp, other), grain_differs(grain, other));
  mark(other);
  SAME(aubio_fft_do_norm(fft, longin, other), norm_differs(grain, other));

  /* a spectrum with more bins than the vector takes */
  memcpy(longgrain->norm, grain->norm, grain->length * sizeof(smpl_t));
  memcpy(longgrain->phas, grain->phas, grain->length * sizeof(smpl_t));
  for (i = 0; i < sizeof(to_fvec) / sizeof(to_fvec[0]); i++) {
    fvec_set_all(back, MARK);
    fvec_set_all(comp, MARK);
    SAME(to_fvec[i](grain, back), 0);
    SAME(to_fvec[i](longgrain, comp), differs(back, comp));
  }
  SAME(aubio_fft_rdo(fft, grain, back), 0);
  fvec_set_all(longback, MARK);
  SAME(aubio_fft_rdo(fft, longgrain, longback), differs(back, longback));

  del_aubio_fft(fft);
  del_fvec(in);
  del_fvec(longin);
  del_fvec(comp);
  del_fvec(longcomp);
  del_fvec(back);
  del_fvec(longback);
  del_cvec(grain);
  del_cvec(other);
  del_cvec(longgrain);
  return failed;
}

/* one value has one bin, which is real */
static int check_one_value(void) {
  const uint_t n = 1;
  int failed = 0;
  fvec_t *comp = marked_vec(1);
  cvec_t *grain = marked_grain(1);
  comp->data[0] = -2;
  SAME(aubio_fft_get_spectrum(comp, grain),
       grain->norm[0] != 2 || grain->phas[0] != (smpl_t)M_PI);
  del_fvec(comp);
  del_cvec(grain);
  return failed;
}

int main(void) {
  /* ooura and pffft take powers of two, Accelerate 16 and up; FFTW takes odd
     sizes too */
  const uint_t sizes[] = {16, 32, 1024,
#ifdef HAVE_FFTW3
                          17, 31
#endif
  };
  uint_t i;
  int failed = 0;
  aubio_log_set_function(count_log, NULL);
  failed |= check_one_value();
  for (i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
    failed |= check_refused(sizes[i]);
    failed |= check_longer(sizes[i]);
  }
  aubio_log_reset();
  return failed;
}
