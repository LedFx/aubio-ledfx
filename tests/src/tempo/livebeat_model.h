/* A model for aubio_livebeat_t in the shape of the real one, whose weights
 * aren't in this repository, with noise for weights.
 * scripts/livebeat/reference.py makes the same, for livebeat_reference.h. */

#ifndef LIVEBEAT_MODEL_H
#define LIVEBEAT_MODEL_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* 0.8125 as a half float: some of the outputs are beats with it */
#define MODEL_BIAS_HALF 0x3a80u

#define MODEL_WINDOW 1024
#define MODEL_BANDS 128
#define MODEL_BINS 4 /* of each band */
#define MODEL_NETWORK 2099648
#define MODEL_HEAD 64
#define MODEL_PLAIN                                                            \
  (MODEL_WINDOW + 2 * MODEL_BANDS + MODEL_BANDS * MODEL_BINS + 16)
#define MODEL_SIZE (MODEL_HEAD + MODEL_PLAIN * 4 + MODEL_NETWORK * 2)
/* where the bias of the beat's output is */
#define MODEL_BIAS (MODEL_SIZE - 2 * 32)

static uint32_t model_noise(uint32_t *seed) {
  *seed = *seed * 1664525u + 1013904223u;
  return *seed;
}

static uint8_t *make_livebeat_model(void) {
  uint32_t head[3] = {1, MODEL_NETWORK, MODEL_BANDS * MODEL_BINS}, seed = 1;
  float plain[MODEL_PLAIN];
  uint8_t *m = (uint8_t *)calloc(MODEL_SIZE, 1);
  uint32_t i;
  if (!m)
    return NULL;
  memcpy(m, "LIVEBEAT", 8);
  memcpy(m + 8, head, sizeof(head));
  for (i = 0; i < MODEL_WINDOW; i++) { /* a triangle, exact in any libm */
    uint32_t k = i < MODEL_WINDOW / 2 ? i : MODEL_WINDOW - i;
    plain[i] = (float)k / (MODEL_WINDOW / 2);
  }
  for (i = 0; i < MODEL_BANDS; i++) {
    plain[MODEL_WINDOW + i] = (float)(i * MODEL_BINS);
    plain[MODEL_WINDOW + MODEL_BANDS + i] = MODEL_BINS;
  }
  for (i = 0; i < MODEL_BANDS * MODEL_BINS; i++)
    plain[MODEL_WINDOW + 2 * MODEL_BANDS + i] = .0078125f;
  for (i = 0; i < 16; i++) /* the frequencies of the rotations */
    plain[MODEL_PLAIN - 16 + i] = 1.f / (float)(1 << i);
  memcpy(m + MODEL_HEAD, plain, sizeof(plain));
  for (i = 0; i < MODEL_NETWORK; i++) {
    /* half floats of 0.06 to 0.25, of either sign */
    uint32_t half = 0x2c00u + (model_noise(&seed) >> 16 & 0x87ffu);
    m[MODEL_HEAD + sizeof(plain) + 2 * i] = (uint8_t)(half & 255);
    m[MODEL_HEAD + sizeof(plain) + 2 * i + 1] = (uint8_t)(half >> 8);
  }
  m[MODEL_BIAS] = MODEL_BIAS_HALF & 255;
  m[MODEL_BIAS + 1] = MODEL_BIAS_HALF >> 8;
  return m;
}

#endif /* LIVEBEAT_MODEL_H */
