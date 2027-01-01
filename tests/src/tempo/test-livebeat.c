#include "aubio.h"
#include "utils_tests.h"
#include "tempo/livebeat_priv.h"
#include "livebeat_model.h"
#include "livebeat_reference.h"

/* The model isn't in this repository: this one has its shape, and noise for
   weights. With it each instruction set has to give what the Python original
   gives, and beats at its times. */
#define HOP 500
#define HOPS 390
#define MOST_FRAMES 324 /* past the 256 that the network looks back */
#define LENGTH(x) ((uint_t)(sizeof(x) / sizeof(x[0])))

typedef struct {
  uint_t samplerate;
  const float *outputs;
  uint_t frames;
  const double *beats;
  uint_t n_beats;
} reference_t;

static const reference_t references[] = {
    {30000, outputs_30000, LENGTH(outputs_30000), beats_30000,
     LENGTH(beats_30000)},
    {44100, outputs_44100, LENGTH(outputs_44100), beats_44100,
     LENGTH(beats_44100)}};

static uint_t failed = 0;

/* a sample of the k-th block of 500: a burst of noise every half second at
   30 kHz, and faint noise between */
static float model_sound(uint32_t k, uint32_t *seed) {
  float x = (float)(model_noise(seed) >> 8) / 16777216.f - .5f;
  return x * (k % 30 < 3 ? 1.f : .0625f);
}

/* compares the outputs, frame by frame, and the beats. Returns how far the
   outputs are from those of the original, at most */
static float run(aubio_livebeat_t *o, const reference_t *r, float *out) {
  fvec_t *in = new_fvec(HOP);
  uint32_t seed = 7;
  uint_t i, k, beats = 0;
  uint64_t frames = 0;
  float most = 0.f;
  assert(in && r->frames <= MOST_FRAMES);
  for (k = 0; k < HOPS; k++) {
    for (i = 0; i < HOP; i++)
      in->data[i] = (smpl_t)model_sound(k, &seed);
    aubio_livebeat_do(o, in);
    if (aubio_livebeat_get_nframes(o) == frames)
      continue;
    assert(aubio_livebeat_get_nframes(o) == frames + 1); /* one at most */
    if (frames < r->frames) {
      float d;
      out[frames] = aubio_livebeat_get_logit(o);
      assert(isfinite(out[frames]));
      d = fabsf(out[frames] - r->outputs[frames]);
      most = d > most ? d : most;
      if (aubio_livebeat_get_count(o) != beats) {
        double at = (double)aubio_livebeat_get_last_s(o);
        if (beats >= r->n_beats || fabs(at - r->beats[beats]) > 1e-4) {
          PRINT_ERR("beat %d is at %f s\n", beats, at);
          failed++;
        }
        beats++;
        assert(aubio_livebeat_get_count(o) == beats);
      }
    }
    frames++;
  }
  assert(frames >= r->frames);
  if (beats != r->n_beats) {
    PRINT_ERR("%d beats, not %d\n", beats, r->n_beats);
    failed++;
  }
  del_fvec(in);
  return most;
}

/* a block that is too short changes nothing: of two that hear the same, one is
   given such blocks between */
static void short_blocks(const uint8_t *m) {
  aubio_livebeat_t *a = new_aubio_livebeat(m, MODEL_SIZE, HOP, 30000);
  aubio_livebeat_t *b = new_aubio_livebeat(m, MODEL_SIZE, HOP, 30000);
  fvec_t *in = new_fvec(HOP), *little = new_fvec(HOP - 1);
  uint32_t seed = 7;
  uint_t i, k;
  assert(a && b && in && little);
  for (k = 0; k < 150; k++) {
    for (i = 0; i < HOP; i++)
      in->data[i] = (smpl_t)model_sound(k, &seed);
    aubio_livebeat_do(a, in);
    aubio_livebeat_do(b, in);
    aubio_tests_capture_log();
    aubio_livebeat_do(b, little);
    aubio_log_reset();
    assert(aubio_livebeat_get_nframes(a) == aubio_livebeat_get_nframes(b));
    assert(aubio_livebeat_get_count(a) == aubio_livebeat_get_count(b));
    assert(aubio_livebeat_get_position(a) == aubio_livebeat_get_position(b));
    assert(aubio_livebeat_get_logit(a) == aubio_livebeat_get_logit(b));
  }
  assert(aubio_livebeat_get_count(a) > 2);
  del_fvec(little);
  del_fvec(in);
  del_aubio_livebeat(b);
  del_aubio_livebeat(a);
}

/* a network that is smaller or larger than the real one, in a file that fits
   it: it has to be refused before it is read */
static void wrong_size(const uint8_t *m, uint32_t network) {
  uint32_t size = MODEL_SIZE - 2 * MODEL_NETWORK + 2 * network;
  uint8_t *other = (uint8_t *)calloc(size, 1);
  assert(other);
  memcpy(other, m, size < MODEL_SIZE ? size : MODEL_SIZE);
  memcpy(other + 12, &network, 4);
  assert(!new_aubio_livebeat(other, size, HOP, 30000));
  free(other);
}

int main(void) {
  static float first[MOST_FRAMES], out[MOST_FRAMES];
  const char *names[] = {"sse2", "avx2", "avx512", "neon64", "neon32", "plain"};
  uint_t i, k, ran = 0;
  uint8_t *m = make_livebeat_model();
  aubio_livebeat_t *o;
  assert(m);
  for (i = 0; i < LENGTH(names); i++) {
    float most = 0.f;
    for (k = 0; k < LENGTH(references); k++) {
      const reference_t *r = references + k;
      float d;
      o = new_aubio_livebeat_simd(m, MODEL_SIZE, HOP, r->samplerate, names[i]);
      if (!o) { /* not on this processor: then at neither rate */
        assert(k == 0);
        break;
      }
      d = run(o, r, out);
      most = d > most ? d : most;
      del_aubio_livebeat(o);
    }
    if (k == 0)
      continue;
    ran++;
    /* CI looks for these lines */
    PRINT_MSG("livebeat ran on %s: at most %f from the original\n", names[i],
              (double)most);
    if (most > 5e-5f)
      failed++;
  }
  assert(ran);
  o = new_aubio_livebeat(m, MODEL_SIZE, HOP, 30000);
  assert(o);
  PRINT_MSG("this processor uses %s\n", aubio_livebeat_get_simd(o));
  /* after a reset, the same again to the bit */
  run(o, references, first);
  aubio_livebeat_reset(o);
  run(o, references, out);
  assert(memcmp(first, out, sizeof(first)) == 0);
  del_aubio_livebeat(o);
  short_blocks(m);

  /* what isn't a model */
  aubio_tests_capture_log();
  assert(!new_aubio_livebeat(m, MODEL_SIZE - 1, HOP, 30000));
  assert(!new_aubio_livebeat(m, 10, HOP, 30000));
  assert(!new_aubio_livebeat(NULL, MODEL_SIZE, HOP, 30000));
  assert(!new_aubio_livebeat(m, MODEL_SIZE, 0, 30000));
  assert(!new_aubio_livebeat(m, MODEL_SIZE, HOP, 0));
  wrong_size(m, 16);
  wrong_size(m, MODEL_NETWORK - 16);
  wrong_size(m, MODEL_NETWORK + 16);
  m[MODEL_BIAS + 1] |= 0x7c; /* a weight that is infinite */
  assert(!new_aubio_livebeat(m, MODEL_SIZE, HOP, 30000));
  m[MODEL_BIAS + 1] = 0x2c;
  m[MODEL_HEAD + MODEL_WINDOW * 4 + 3] = 0x7f; /* a band past the spectrum */
  assert(!new_aubio_livebeat(m, MODEL_SIZE, HOP, 30000));
  m[0] = 'x';
  assert(!new_aubio_livebeat(m, MODEL_SIZE, HOP, 30000));
  aubio_log_reset();
  free(m);
  return failed != 0;
}
