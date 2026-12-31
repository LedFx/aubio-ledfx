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
      /* the pitch window of notes is at most four times buf_size */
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

static int refused_specdesc(aubio_specdesc_t *o, uint_t win) {
  cvec_t *grain = new_cvec(win);
  fvec_t *out = new_fvec(1);
  EXPECT(grain && out);
  cvec_norm_set_all(grain, 1.);
  out->data[0] = MARK;
  EXPECT_ONE_ERROR(aubio_specdesc_do(o, grain, out));
  EXPECT(out->data[0] == 0);
  del_cvec(grain);
  del_fvec(out);
  return 0;
}

static int test_specdesc(const char_t *method, int has_memory) {
  aubio_specdesc_t *a = new_aubio_specdesc(method, WIN);
  aubio_specdesc_t *b = new_aubio_specdesc(method, WIN);
  aubio_pvoc_t *pv = new_aubio_pvoc(WIN, HOP);
  cvec_t *grain = new_cvec(WIN), *more = new_cvec(WIN + 4);
  fvec_t *in = new_fvec(HOP), *x = new_fvec(1), *y = new_fvec(1);
  uint_t n, found = 0;
  EXPECT(a && b && pv && grain && more && in && x && y);
  cvec_norm_set_all(more, 1.);
  for (n = 0; n < 100; n++) {
    fill(in, n);
    aubio_pvoc_do(pv, in, grain);
    aubio_specdesc_do(a, grain, x);
    aubio_specdesc_do(b, grain, y);
    EXPECT(SAME(x->data[0], y->data[0]));
    found += x->data[0] != 0;
    if (n % 7 != 2)
      continue;
    if (has_memory) {
      EXPECT(!refused_specdesc(a, WIN + 2));
      EXPECT(!refused_specdesc(a, 2 * WIN));
    } else {
      /* any number of bins */
      EXPECT_NO_ERROR(aubio_specdesc_do(a, more, x));
      EXPECT_NO_ERROR(aubio_specdesc_do(b, more, y));
      EXPECT(SAME(x->data[0], y->data[0]));
    }
  }
  EXPECT(found > 0);
  del_aubio_specdesc(a);
  del_aubio_specdesc(b);
  del_aubio_pvoc(pv);
  del_cvec(grain);
  del_cvec(more);
  del_fvec(in);
  del_fvec(x);
  del_fvec(y);
  return 0;
}

static int refused_tss(aubio_tss_t *o, uint_t input, uint_t trans,
                       uint_t stead) {
  cvec_t *in = new_cvec(input), *t = new_cvec(trans), *s = new_cvec(stead);
  EXPECT(in && t && s);
  cvec_norm_set_all(in, 1.);
  cvec_norm_set_all(t, MARK);
  cvec_phas_set_all(t, MARK);
  cvec_norm_set_all(s, MARK);
  cvec_phas_set_all(s, MARK);
  EXPECT_ONE_ERROR(aubio_tss_do(o, in, t, s));
  EXPECT(all_equal(t->norm, t->length, MARK));
  EXPECT(all_equal(t->phas, t->length, MARK));
  EXPECT(all_equal(s->norm, s->length, MARK));
  EXPECT(all_equal(s->phas, s->length, MARK));
  del_cvec(in);
  del_cvec(t);
  del_cvec(s);
  return 0;
}

static int test_tss(void) {
  aubio_tss_t *a = new_aubio_tss(WIN, HOP), *b = new_aubio_tss(WIN, HOP);
  aubio_pvoc_t *pv = new_aubio_pvoc(WIN, HOP);
  cvec_t *grain = new_cvec(WIN);
  cvec_t *t = new_cvec(WIN), *s = new_cvec(WIN);
  cvec_t *u = new_cvec(WIN), *v = new_cvec(WIN);
  fvec_t *in = new_fvec(HOP);
  uint_t n;
  EXPECT(a && b && pv && grain && t && s && u && v && in);
  for (n = 0; n < 50; n++) {
    fill(in, n);
    aubio_pvoc_do(pv, in, grain);
    aubio_tss_do(a, grain, t, s);
    aubio_tss_do(b, grain, u, v);
    EXPECT(same_data(t->norm, u->norm, t->length));
    EXPECT(same_data(t->phas, u->phas, t->length));
    EXPECT(same_data(s->norm, v->norm, s->length));
    EXPECT(same_data(s->phas, v->phas, s->length));
    if (n % 7 == 2) {
      EXPECT(!refused_tss(a, WIN + 2, WIN + 2, WIN + 2));
      EXPECT(!refused_tss(a, WIN, WIN - 2, WIN));
      EXPECT(!refused_tss(a, WIN, WIN, WIN - 2));
    }
  }
  del_aubio_tss(a);
  del_aubio_tss(b);
  del_aubio_pvoc(pv);
  del_cvec(grain);
  del_cvec(t);
  del_cvec(s);
  del_cvec(u);
  del_cvec(v);
  del_fvec(in);
  return 0;
}

static int test_vecmul(void) {
  fmat_t *m = new_fmat(20, 30);
  fvec_t *scale = new_fvec(30), *out = new_fvec(20), *ref = new_fvec(20);
  fvec_t *short_scale = new_fvec(29), *short_out = new_fvec(19);
  uint_t i, j;
  EXPECT(m && scale && out && ref && short_scale && short_out);
  for (i = 0; i < m->height; i++)
    for (j = 0; j < m->length; j++)
      m->data[i][j] = (smpl_t)(i + j);
  fvec_set_all(scale, (smpl_t)0.5);
  fmat_vecmul(m, scale, ref);
  fvec_set_all(out, MARK);
  EXPECT_ONE_ERROR(fmat_vecmul(m, short_scale, out));
  EXPECT(all_equal(out->data, out->length, MARK));
  fvec_set_all(short_out, MARK);
  EXPECT_ONE_ERROR(fmat_vecmul(m, scale, short_out));
  EXPECT(all_equal(short_out->data, short_out->length, MARK));
  fmat_vecmul(m, scale, out);
  EXPECT(same_data(out->data, ref->data, out->length));
  del_fmat(m);
  del_fvec(scale);
  del_fvec(out);
  del_fvec(ref);
  del_fvec(short_scale);
  del_fvec(short_out);
  return 0;
}

/* a tmp shorter than the input is refused, a longer one is as good as one of
   its length */
static int test_filtfilt(void) {
  aubio_filter_t *a = new_aubio_filter_a_weighting(RATE);
  aubio_filter_t *b = new_aubio_filter_a_weighting(RATE);
  fvec_t *in = new_fvec(HOP), *same = new_fvec(HOP), *x = new_fvec(HOP);
  fvec_t *tmp = new_fvec(HOP), *longer = new_fvec(HOP + 100);
  fvec_t *shorter = new_fvec(HOP - 1), *one = new_fvec(1);
  EXPECT(a && b && in && same && x && tmp && longer && shorter && one);
  /* leave something in the memory of both filters */
  fill(in, 0);
  aubio_filter_do(a, in);
  fill(in, 0);
  aubio_filter_do(b, in);
  fill(in, 1);
  fill(same, 1);
  fvec_set_all(shorter, MARK);
  fvec_set_all(one, MARK);
  EXPECT_ONE_ERROR(aubio_filter_do_filtfilt(a, in, shorter));
  EXPECT_ONE_ERROR(aubio_filter_do_filtfilt(a, in, one));
  EXPECT(same_data(in->data, same->data, HOP));
  EXPECT(all_equal(shorter->data, shorter->length, MARK));
  EXPECT(one->data[0] == MARK);
  /* the memory is as it was: the next block gives the same */
  fill(x, 2);
  aubio_filter_do(a, x);
  fill(tmp, 2);
  aubio_filter_do(b, tmp);
  EXPECT(same_data(x->data, tmp->data, HOP));
  EXPECT_NO_ERROR(aubio_filter_do_filtfilt(a, in, longer));
  EXPECT_NO_ERROR(aubio_filter_do_filtfilt(b, same, tmp));
  EXPECT(same_data(in->data, same->data, HOP));
  del_aubio_filter(a);
  del_aubio_filter(b);
  del_fvec(in);
  del_fvec(same);
  del_fvec(x);
  del_fvec(tmp);
  del_fvec(longer);
  del_fvec(shorter);
  del_fvec(one);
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
  static const char_t *const remember[] = {"complex",  "phase",    "wphase",
                                           "specdiff", "kl",       "mkl",
                                           "specflux", "superflux"};
  static const char_t *const others[] = {
      "energy",   "hfc",   "centroid", "spread",  "skewness",
      "kurtosis", "slope", "decrease", "rolloff", "flatness"};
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
  for (i = 0; i < sizeof(remember) / sizeof(remember[0]); i++)
    err |= test_specdesc(remember[i], 1);
  for (i = 0; i < sizeof(others) / sizeof(others[0]); i++)
    err |= test_specdesc(others[i], 0);
  err |= test_tss();
  err |= test_vecmul();
  err |= test_filtfilt();

  aubio_cleanup();
  return err;
}
