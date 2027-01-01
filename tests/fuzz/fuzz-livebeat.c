/* Fuzzes new_aubio_livebeat() with damaged models, and what it makes of sound.
 *
 * A whole model has 4 MB, far more than an input of the fuzzer. So there is a
 * made-up one, and the input says which of its bytes are changed. */

#include <stdlib.h>

#include "fuzz.h"
#include "../src/tempo/livebeat_model.h"

#define MAX_HOP 8192u
#define MAX_CHANGES 32u
/* seconds of sound times 50 frames, each of which costs about a millisecond */
#define MAX_FRAMES 64u

static uint8_t *whole;

int LLVMFuzzerInitialize(int *argc, char ***argv);
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

int LLVMFuzzerInitialize(int *argc, char ***argv) {
  (void)argc;
  (void)argv;
  fuzz_silence_log();
  whole = make_livebeat_model();
  if (!whole)
    abort();
  return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  fuzz_input_t in = {data, size, 0};
  uint_t hop_size = fuzz_size(&in, MAX_HOP);
  uint_t samplerate = fuzz_samplerate(&in);
  uint_t n_changes = fuzz_byte(&in) % (MAX_CHANGES + 1);
  uint_t length = MODEL_SIZE, i, n_blocks;
  uint32_t network = 0;
  uint8_t way = fuzz_byte(&in);
  fuzz_signal_t signal;
  aubio_livebeat_t *o;
  uint8_t *model;
  fvec_t *block;

  if (way < 16) { /* cut off */
    length = fuzz_uint32(&in) % MODEL_SIZE;
  } else if (way < 48) { /* cut off, or longer, and its head says so */
    network = fuzz_uint32(&in) % (way < 32 ? 64 : MODEL_NETWORK + 4096);
    length = MODEL_HEAD + MODEL_PLAIN * 4 + 2 * network;
  }
  /* of its own size, for the sanitizer to see a read past the end */
  model = (uint8_t *)calloc(length ? length : 1, 1);
  if (!model)
    return 0;
  memcpy(model, whole, length < MODEL_SIZE ? length : MODEL_SIZE);
  if (network)
    memcpy(model + 12, &network, 4);
  for (i = 0; i < n_changes && length; i++) {
    /* the head, the values before the network, or anywhere */
    uint8_t where = fuzz_byte(&in);
    uint_t span = where < 32    ? MODEL_HEAD
                  : where < 128 ? MODEL_HEAD + MODEL_PLAIN * 4
                                : MODEL_SIZE;
    uint_t at = fuzz_uint32(&in) % span;
    uint8_t value = fuzz_byte(&in);
    if (at < length)
      model[at] = value;
  }
  o = new_aubio_livebeat(model, length, hop_size, samplerate);
  free(model); /* it keeps nothing of it */
  if (!o)
    return 0;

  aubio_livebeat_set_hold_s(o, fuzz_param(&in));
  n_blocks = (uint_t)((double)MAX_FRAMES * samplerate / 50 / hop_size);
  if (n_blocks > 4096)
    n_blocks = 4096;
  /* most take a few, to try many. None if one is too much sound already */
  if ((samplerate < 1000 || way < 128) && n_blocks > 8)
    n_blocks = 1 + n_blocks % 8;
  block = new_fvec(hop_size);
  fuzz_signal_init(&signal, &in);
  for (i = 0; i < n_blocks; i++) {
    fuzz_signal_fill(&signal, block->data, block->length);
    aubio_livebeat_do(o, block);
    aubio_livebeat_get_count(o);
    aubio_livebeat_get_last(o);
    aubio_livebeat_get_last_s(o);
    aubio_livebeat_get_last_ms(o);
    aubio_livebeat_is_holding(o);
    aubio_livebeat_get_position(o);
    aubio_livebeat_get_period_s(o);
    aubio_livebeat_get_bpm(o);
    aubio_livebeat_get_confidence(o);
    aubio_livebeat_get_activation(o);
    if (i == n_blocks / 2 && way & 1)
      aubio_livebeat_reset(o);
  }
  del_fvec(block);
  del_aubio_livebeat(o);
  return 0;
}
