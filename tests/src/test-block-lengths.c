#define AUBIO_UNSTABLE 1
#include <aubio.h>
#include "spectral/spectral_priv.h"
#include "utils_tests.h"

/* A block or vector of the wrong length is refused: one error, the output is 0
 * or left as it was, and the object goes on like a twin that never got it. */

#define RATE 44100
#define WIN 1024
#define HOP 512
#define MARK ((smpl_t)12345.)

#define EXPECT_ONE_ERROR(stmt)                                                 \
  do {                                                                         \
    uint_t before_ = aubio_tests_logged;                                       \
    aubio_tests_capture_log();                                                 \
    stmt;                                                                      \
    aubio_log_reset();                                                         \
    if (aubio_tests_logged != before_ + 1) {                                   \
      PRINT_ERR("line %d: expected one error, got %u from: %s\n", __LINE__,    \
                aubio_tests_logged - before_, #stmt);                          \
      return 1;                                                                \
    }                                                                          \
  } while (0)

#define EXPECT_NO_ERROR(stmt)                                                  \
  do {                                                                         \
    uint_t before_ = aubio_tests_logged;                                       \
    aubio_tests_capture_log();                                                 \
    stmt;                                                                      \
    aubio_log_reset();                                                         \
    if (aubio_tests_logged != before_) {                                       \
      PRINT_ERR("line %d: unexpected error from: %s\n", __LINE__, #stmt);      \
      return 1;                                                                \
    }                                                                          \
  } while (0)

#define EXPECT(cond)                                                           \
  do {                                                                         \
    if (!(cond)) {                                                             \
      PRINT_ERR("line %d: not true: %s\n", __LINE__, #cond);                   \
      return 1;                                                                \
    }                                                                          \
  } while (0)

#define SAME(a, b) (memcmp(&(a), &(b), sizeof(a)) == 0)

/* A tone, with a burst of noise every half second (120 bpm) */
static void fill(fvec_t *in, uint_t hop) {
  uint_t i, seed;
  for (i = 0; i < in->length; i++) {
    uint_t n = hop * in->length + i, t = n % (RATE / 2);
    double x = 0.2 * sin(2. * M_PI * 440. * n / RATE);
    seed = n;
    if (t < 4000)
      x += 0.7 * exp(-(double)t / 800.) * utils_lcg_noise(&seed);
    in->data[i] = (smpl_t)x;
  }
}

static int all_equal(const smpl_t *x, uint_t length, smpl_t value) {
  uint_t i;
  for (i = 0; i < length; i++)
    if (x[i] != value)
      return 0;
  return 1;
}

static int same_data(const smpl_t *a, const smpl_t *b, uint_t length) {
  return memcmp(a, b, length * sizeof(smpl_t)) == 0;
}

/* a block shorter than the hop */
static int refused_onset(aubio_onset_t *o, uint_t length) {
  fvec_t *in = new_fvec(length), *out = new_fvec(1);
  EXPECT(in && out);
  fvec_set_all(in, (smpl_t)0.5);
  out->data[0] = MARK;
  EXPECT_ONE_ERROR(aubio_onset_do(o, in, out));
  EXPECT(out->data[0] == 0);
  del_fvec(in);
  del_fvec(out);
  return 0;
}

static int test_onset(const char_t *method) {
  aubio_onset_t *a = new_aubio_onset(method, WIN, HOP, RATE);
  aubio_onset_t *b = new_aubio_onset(method, WIN, HOP, RATE);
  fvec_t *in = new_fvec(HOP), *x = new_fvec(1), *y = new_fvec(1);
  uint_t n, after_onset = 0;
  EXPECT(a && b && in && x && y);
  for (n = 0; n < 400; n++) {
    smpl_t p, q;
    fill(in, n);
    aubio_onset_do(a, in, x);
    aubio_onset_do(b, in, y);
    EXPECT(SAME(x->data[0], y->data[0]));
    EXPECT(aubio_onset_get_last(a) == aubio_onset_get_last(b));
    p = aubio_onset_get_descriptor(a);
    q = aubio_onset_get_descriptor(b);
    EXPECT(SAME(p, q));
    p = aubio_onset_get_thresholded_descriptor(a);
    q = aubio_onset_get_thresholded_descriptor(b);
    EXPECT(SAME(p, q));
    if (x->data[0] != 0 || n % 37 == 5) {
      after_onset += x->data[0] != 0;
      EXPECT(!refused_onset(a, n % 2 ? HOP - 1 : 64));
      EXPECT(aubio_onset_get_last(a) == aubio_onset_get_last(b));
    }
  }
  EXPECT(after_onset > 0);
  del_aubio_onset(a);
  del_aubio_onset(b);
  del_fvec(in);
  del_fvec(x);
  del_fvec(y);
  return 0;
}

static int refused_tempo(aubio_tempo_t *o, uint_t length) {
  fvec_t *in = new_fvec(length), *out = new_fvec(1);
  EXPECT(in && out);
  fvec_set_all(in, (smpl_t)0.5);
  out->data[0] = MARK;
  EXPECT_ONE_ERROR(aubio_tempo_do(o, in, out));
  EXPECT(out->data[0] == 0);
  del_fvec(in);
  del_fvec(out);
  return 0;
}

static int test_tempo(const char_t *method) {
  aubio_tempo_t *a = new_aubio_tempo(method, WIN, HOP, RATE);
  aubio_tempo_t *b = new_aubio_tempo(method, WIN, HOP, RATE);
  fvec_t *in = new_fvec(HOP), *x = new_fvec(1), *y = new_fvec(1);
  uint_t n, after_beat = 0;
  EXPECT(a && b && in && x && y);
  for (n = 0; n < 1500; n++) {
    smpl_t p, q;
    fill(in, n);
    aubio_tempo_do(a, in, x);
    aubio_tempo_do(b, in, y);
    EXPECT(SAME(x->data[0], y->data[0]));
    EXPECT(aubio_tempo_was_tatum(a) == aubio_tempo_was_tatum(b));
    EXPECT(aubio_tempo_get_last(a) == aubio_tempo_get_last(b));
    p = aubio_tempo_get_bpm(a);
    q = aubio_tempo_get_bpm(b);
    EXPECT(SAME(p, q));
    p = aubio_tempo_get_confidence(a);
    q = aubio_tempo_get_confidence(b);
    EXPECT(SAME(p, q));
    p = aubio_tempo_get_activation(a);
    q = aubio_tempo_get_activation(b);
    EXPECT(SAME(p, q));
    if (x->data[0] != 0 || n % 97 == 5) {
      after_beat += x->data[0] != 0;
      EXPECT(!refused_tempo(a, n % 2 ? HOP - 1 : 64));
      EXPECT(aubio_tempo_get_last(a) == aubio_tempo_get_last(b));
    }
  }
  EXPECT(after_beat > 0);
  del_aubio_tempo(a);
  del_aubio_tempo(b);
  del_fvec(in);
  del_fvec(x);
  del_fvec(y);
  return 0;
}

static int refused_notes(aubio_notes_t *o, uint_t length, uint_t outputs) {
  fvec_t *in = new_fvec(length), *out = new_fvec(outputs);
  EXPECT(in && out);
  fvec_set_all(in, (smpl_t)0.5);
  fvec_set_all(out, MARK);
  EXPECT_ONE_ERROR(aubio_notes_do(o, in, out));
  EXPECT(all_equal(out->data, out->length, 0));
  del_fvec(in);
  del_fvec(out);
  return 0;
}

static int test_notes(void) {
  aubio_notes_t *a = new_aubio_notes("default", WIN, HOP, RATE);
  aubio_notes_t *b = new_aubio_notes("default", WIN, HOP, RATE);
  fvec_t *in = new_fvec(HOP), *x = new_fvec(3), *y = new_fvec(3);
  uint_t n, after_note = 0;
  EXPECT(a && b && in && x && y);
  for (n = 0; n < 400; n++) {
    fill(in, n);
    aubio_notes_do(a, in, x);
    aubio_notes_do(b, in, y);
    EXPECT(same_data(x->data, y->data, 3));
    if (!all_equal(x->data, 3, 0) || n % 37 == 5) {
      after_note += !all_equal(x->data, 3, 0);
      EXPECT(!refused_notes(a, HOP - 1, 3));
      /* the pitch window of notes is four times buf_size */
      EXPECT(!refused_notes(a, 4 * WIN + 1, 3));
      EXPECT(!refused_notes(a, HOP, 2));
      EXPECT(!refused_notes(a, HOP, 1));
    }
  }
  EXPECT(after_note > 0);
  del_aubio_notes(a);
  del_aubio_notes(b);
  del_fvec(in);
  del_fvec(x);
  del_fvec(y);
  return 0;
}

static int refused_pitch(aubio_pitch_t *o, uint_t length) {
  fvec_t *in = new_fvec(length), *out = new_fvec(1);
  EXPECT(in && out);
  fvec_set_all(in, (smpl_t)0.5);
  out->data[0] = MARK;
  EXPECT_ONE_ERROR(aubio_pitch_do(o, in, out));
  EXPECT(out->data[0] == 0);
  del_fvec(in);
  del_fvec(out);
  return 0;
}

static int test_pitch(const char_t *method) {
  const uint_t win = 2048;
  const int slides = strcmp(method, "mcomb") != 0;
  aubio_pitch_t *a = new_aubio_pitch(method, win, HOP, RATE);
  aubio_pitch_t *b = new_aubio_pitch(method, win, HOP, RATE);
  fvec_t *in = new_fvec(HOP), *x = new_fvec(1), *y = new_fvec(1);
  fvec_t *shorter = new_fvec(HOP / 4), *whole = new_fvec(win);
  uint_t n, found = 0;
  EXPECT(a && b && in && x && y && shorter && whole);
  for (n = 0; n < 100; n++) {
    fvec_t *block = in;
    smpl_t p, q;
    if (slides && n % 11 == 3)
      block = shorter;
    else if (slides && n % 11 == 7)
      block = whole;
    fill(block, n);
    EXPECT_NO_ERROR(aubio_pitch_do(a, block, x));
    EXPECT_NO_ERROR(aubio_pitch_do(b, block, y));
    EXPECT(SAME(x->data[0], y->data[0]));
    p = aubio_pitch_get_confidence(a);
    q = aubio_pitch_get_confidence(b);
    EXPECT(SAME(p, q));
    found += x->data[0] != 0;
    if (n % 7 == 2) {
      EXPECT(!refused_pitch(a, slides ? win + 1 : HOP - 1));
      EXPECT(!refused_pitch(a, slides ? 3 * win : 1));
      p = aubio_pitch_get_confidence(a);
      EXPECT(SAME(p, q));
    }
  }
  EXPECT(found > 0);
  del_aubio_pitch(a);
  del_aubio_pitch(b);
  del_fvec(in);
  del_fvec(x);
  del_fvec(y);
  del_fvec(shorter);
  del_fvec(whole);
  return 0;
}

/* the values after hop_s are not used, and not written */
static int test_pvoc_longer(void) {
  aubio_pvoc_t *a = new_aubio_pvoc(WIN, HOP), *b = new_aubio_pvoc(WIN, HOP);
  fvec_t *in = new_fvec(HOP), *longer = new_fvec(HOP + 100);
  fvec_t *out = new_fvec(HOP), *longer_out = new_fvec(HOP + 100);
  cvec_t *g = new_cvec(WIN), *h = new_cvec(WIN);
  uint_t n;
  EXPECT(a && b && in && longer && out && longer_out && g && h);
  for (n = 0; n < 8; n++) {
    fill(in, n);
    fvec_set_all(longer, MARK);
    memcpy(longer->data, in->data, HOP * sizeof(smpl_t));
    if (n % 2) {
      EXPECT_NO_ERROR(aubio_pvoc_do(a, longer, g));
      aubio_pvoc_do(b, in, h);
      EXPECT(same_data(g->phas, h->phas, g->length));
    } else {
      EXPECT_NO_ERROR(aubio_pvoc_do_norm(a, longer, g));
      aubio_pvoc_do_norm(b, in, h);
    }
    EXPECT(same_data(g->norm, h->norm, g->length));
    fvec_set_all(longer_out, MARK);
    EXPECT_NO_ERROR(aubio_pvoc_rdo(a, g, longer_out));
    aubio_pvoc_rdo(b, h, out);
    EXPECT(same_data(longer_out->data, out->data, HOP));
    EXPECT(all_equal(longer_out->data + HOP, 100, MARK));
  }
  del_aubio_pvoc(a);
  del_aubio_pvoc(b);
  del_fvec(in);
  del_fvec(longer);
  del_fvec(out);
  del_fvec(longer_out);
  del_cvec(g);
  del_cvec(h);
  return 0;
}

int main(void) {
  static const char_t *const pitches[] = {"yin",     "yinfast", "yinfft",
                                          "fcomb",   "mcomb",   "schmitt",
                                          "specacf", "pyinfft"};
  size_t i;
  int err = 0;

  err |= test_pvoc_longer();
  err |= test_onset("hfc");
  err |= test_onset("complex");
  err |= test_tempo("default");
  err |= test_tempo("beatnn");
  err |= test_notes();
  for (i = 0; i < sizeof(pitches) / sizeof(pitches[0]); i++)
    err |= test_pitch(pitches[i]);

  aubio_cleanup();
  return err;
}
