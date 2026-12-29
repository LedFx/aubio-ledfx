/* What the libFuzzer harnesses share: a reader that turns the fuzzer's bytes
 * into arguments and audio. */

#ifndef AUBIO_FUZZ_H
#define AUBIO_FUZZ_H

#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <aubio.h>

/* What one input may cost, in blocks times the buffer size. Each harness adds
 * what else its blocks cost. It keeps an input well under a second with the
 * sanitizers, whatever the sizes are, so that the fuzzer can try many. */
#define FUZZ_MAX_WORK (1u << 20)

typedef struct {
  const uint8_t *data;
  size_t size;
  size_t pos;
} fuzz_input_t;

/* gives 0 once nothing is left */
static inline uint8_t fuzz_byte(fuzz_input_t *in) {
  return in->pos < in->size ? in->data[in->pos++] : 0;
}

static inline uint16_t fuzz_uint16(fuzz_input_t *in) {
  uint16_t low = fuzz_byte(in);
  return (uint16_t)(low | (fuzz_byte(in) << 8));
}

static inline uint32_t fuzz_uint32(fuzz_input_t *in) {
  uint32_t low = fuzz_uint16(in);
  return low | ((uint32_t)fuzz_uint16(in) << 16);
}

/* raw bits, so that NaN, infinities and denormals come through */
static inline float fuzz_float(fuzz_input_t *in) {
  uint32_t bits = fuzz_uint32(in);
  float x;
  memcpy(&x, &bits, sizeof(x));
  return x;
}

/* one of the n names, or a name that nothing knows */
static inline const char_t *fuzz_choice(fuzz_input_t *in,
                                        const char_t *const *names, uint_t n) {
  uint_t i = fuzz_byte(in) % (n + 1);
  return i < n ? names[i] : "unknown";
}

/* A buffer or hop size: mostly a power of two up to max, else any number from
 * 0 to max, else one with the top bit set, which is negative as sint_t and which
 * most constructors refuse. Huge valid sizes are left out: they would only
 * measure malloc. */
static inline uint_t fuzz_size(fuzz_input_t *in, uint_t max) {
  uint8_t way = fuzz_byte(in);
  if (way < 176) {
    uint_t n = 0;
    while ((2u << n) <= max)
      n++;
    return 1u << (fuzz_byte(in) % (n + 1));
  }
  if (way < 232)
    return fuzz_uint32(in) % (max + 1);
  return (way & 1) ? 0x80000000u : 0xffffffffu;
}

/* mostly a usual rate, else a very low one, where the analyses run out of
 * room, or any number, 0 and "negative" ones included */
static inline uint_t fuzz_samplerate(fuzz_input_t *in) {
  static const uint_t usual[] = {8000,  11025, 16000, 22050, 30000,  32000,
                                 44100, 48000, 88200, 96000, 176400, 192000};
  uint8_t way = fuzz_byte(in);
  if (way < 224)
    return usual[way % (sizeof(usual) / sizeof(usual[0]))];
  if (way < 240)
    return 1 + fuzz_uint16(in) % 1000u;
  return fuzz_uint32(in);
}

/* an argument of a setter: mostly a plausible value, else any float */
static inline smpl_t fuzz_param(fuzz_input_t *in) {
  static const float usual[] = {0.f, 1.f,  -1.f,  0.001f, 0.3f,  0.5f,
                                2.f, 10.f, 100.f, 1000.f, -40.f, -90.f};
  uint8_t way = fuzz_byte(in);
  if (way < 192)
    return (smpl_t)usual[way % (sizeof(usual) / sizeof(usual[0]))];
  return (smpl_t)fuzz_float(in);
}

/* a count of samples: mostly a small one, else any number */
static inline uint_t fuzz_count(fuzz_input_t *in) {
  uint8_t way = fuzz_byte(in);
  return way < 192 ? fuzz_uint16(in) : fuzz_uint32(in);
}

/* One setter to call between two blocks: before which block, which one, and
 * its arguments. They are read ahead of the signal, which takes all of the
 * input that is left. */
typedef struct {
  uint_t block;
  uint8_t which;
  smpl_t value;
  smpl_t other;
  uint_t count;
} fuzz_call_t;

static inline void fuzz_calls_read(fuzz_input_t *in, fuzz_call_t *calls,
                                   uint_t n_calls, uint_t n_blocks) {
  uint_t i;
  for (i = 0; i < n_calls; i++) {
    uint16_t block = fuzz_uint16(in);
    /* one in four before the first block, which a long run would else
     * hardly ever hit, and some setters only work there */
    calls[i].block = block % 4 ? (block / 4u) % n_blocks : 0;
    calls[i].which = fuzz_byte(in);
    calls[i].value = fuzz_param(in);
    calls[i].other = fuzz_param(in);
    calls[i].count = fuzz_count(in);
  }
}

typedef struct {
  fuzz_input_t *in;
  size_t start; /* where the samples begin in the input */
  uint8_t way;
  uint32_t noise;
  float phase;
  float step; /* of the tone, in radians a sample */
} fuzz_signal_t;

/* the signal is made of everything that is left of the input */
static inline void fuzz_signal_init(fuzz_signal_t *s, fuzz_input_t *in) {
  s->in = in;
  s->way = fuzz_byte(in) % 4;
  /* One tone for the whole input, for pitch detection to find: from half the
   * sample rate down over twelve octaves, with as many values in each. */
  s->step = 3.14159265f * powf(2.f, -12.f * (float)fuzz_uint16(in) / 65535);
  s->start = in->pos;
  s->noise = 1;
  s->phase = 0;
}

/* Used up input starts over, so that a short input still gives a long, periodic
 * signal: a tempo tracker needs seconds of it. */
static inline void fuzz_signal_rewind(fuzz_signal_t *s) {
  if (s->in->pos >= s->in->size)
    s->in->pos = s->start;
}

/* the next block of the signal */
static inline void fuzz_signal_fill(fuzz_signal_t *s, smpl_t *data,
                                    uint_t length) {
  static const float special[] = {0.f,           1.f,       -1.f,    NAN,
                                  INFINITY,      -INFINITY, FLT_MAX, FLT_MIN,
                                  FLT_MIN / 4.f, 1e-20f,    1e20f};
  fuzz_input_t *in = s->in;
  uint_t i;
  if (s->start >= in->size) {
    for (i = 0; i < length; i++)
      data[i] = 0;
    return;
  }
  if (s->way == 2) {
    /* one byte for the whole block: a tone or noise, and how loud it is.
     * Loud and quiet blocks give rhythm. */
    uint8_t b;
    smpl_t level;
    fuzz_signal_rewind(s);
    b = fuzz_byte(in);
    level = (smpl_t)(b >> 1) / 127;
    for (i = 0; i < length; i++) {
      if (b & 1) {
        s->noise = s->noise * 1664525u + 1013904223u;
        data[i] = level * ((smpl_t)(s->noise >> 16) / 32768 - 1);
      } else {
        data[i] = level * (smpl_t)sinf(s->phase);
      }
      s->phase += s->step;
      if (s->phase > 6.2831853f)
        s->phase -= 6.2831853f;
    }
    return;
  }
  for (i = 0; i < length; i++) {
    fuzz_signal_rewind(s);
    if (s->way == 0) {
      data[i] = (smpl_t)fuzz_float(in);
    } else if (s->way == 1) {
      data[i] = (smpl_t)(int16_t)fuzz_uint16(in) / 32768;
    } else {
      data[i] = (smpl_t)
          special[fuzz_byte(in) % (sizeof(special) / sizeof(special[0]))];
    }
  }
}

static inline void fuzz_log_nothing(sint_t level, const char_t *message,
                                    void *data) {
  (void)level;
  (void)message;
  (void)data;
}

/* refusals are logged, and a fuzzer meets thousands of them a second */
static inline void fuzz_silence_log(void) {
  aubio_log_set_function(fuzz_log_nothing, NULL);
}

#endif /* AUBIO_FUZZ_H */
