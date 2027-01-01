/*
  Copyright (C) 2026 aubio-ledfx contributors

  This file is part of aubio.

  aubio is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  aubio is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with aubio.  If not, see <http://www.gnu.org/licenses/>.

*/

/** \file

  Private: what tempo/livebeat.c needs of the network, compiled once for each
  instruction set.

*/

#ifndef AUBIO_LIVEBEAT_PRIV_H
#define AUBIO_LIVEBEAT_PRIV_H

#include <stddef.h>
#include <stdint.h>

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** the network for one instruction set */
typedef struct {
  const char *simd;
  /** a network with a copy of these n weights. NULL without having read any if
      used, how many a model of this version holds, isn't n */
  void *(*make)(const float *weights, size_t n, size_t *used);
  /** a frame: 128 mel values in, the logits of a beat and of a downbeat out */
  void (*step)(void *net, const float *mel, float *out);
  void (*reset)(void *net);
  void (*del)(void *net);
  /** n, a multiple of 16 */
  float (*dot)(const float *a, const float *b, ptrdiff_t n);
} aubio_livebeat_net_t;

/** what every processor of this kind runs: SSE2, NEON or plain C */
extern const aubio_livebeat_net_t aubio_livebeat_net_base;
extern const aubio_livebeat_net_t aubio_livebeat_net_avx2;
extern const aubio_livebeat_net_t aubio_livebeat_net_avx512;

struct _aubio_livebeat_t;

/** new_aubio_livebeat() for the tests, with one instruction set by its name:
    NULL if this processor or build doesn't have it */
struct _aubio_livebeat_t *new_aubio_livebeat_simd(const void *model,
                                                  uint_t size, uint_t hop_size,
                                                  uint_t samplerate,
                                                  const char *simd);

/** the instructions that it runs on: "avx512", "avx2", "sse2", "neon64" ... */
const char *aubio_livebeat_get_simd(const struct _aubio_livebeat_t *o);

/** the network's last output for a beat, before it is brought to 0 to 1 */
float aubio_livebeat_get_logit(const struct _aubio_livebeat_t *o);

/** how many frames the network has heard */
uint64_t aubio_livebeat_get_nframes(const struct _aubio_livebeat_t *o);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_LIVEBEAT_PRIV_H */
