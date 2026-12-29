/* Fuzzes onset detection, new_aubio_onset(). */

#include "fuzz.h"

#define MAX_SIZE 8192u
/* more than the second of hops after which the low-latency picker forgets
 * louder music, at usual sizes */
#define MAX_BLOCKS 1024u
/* The peak picker holds up to a second of hops, so its memory and time grow
 * with samplerate / hop_size. This is above any usual rate with a hop of 1. */
#define MAX_HOP_RATE (1u << 18)
#define MAX_CALLS 16

/* every name in src/onset/onset.c, and none at all, which it refuses */
static const char_t *const methods[] = {
    "default",     "hfc", "energy", "complexdomain", "complex",  "phase",
    "wphase",      "mkl", "kl",     "specflux",      "specdiff", "superflux",
    "old_default", NULL};
#define N_METHODS (sizeof(methods) / sizeof(methods[0]))

int LLVMFuzzerInitialize(int *argc, char ***argv);
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

int LLVMFuzzerInitialize(int *argc, char ***argv) {
  (void)argc;
  (void)argv;
  fuzz_silence_log();
  return 0;
}

static void call_setter(aubio_onset_t *o, const fuzz_call_t *call) {
  switch (call->which % 13) {
  case 0:
    aubio_onset_set_awhitening(o, call->count % 3);
    break;
  case 1:
    aubio_onset_set_compression(o, call->value);
    break;
  case 2:
    aubio_onset_set_silence(o, call->value);
    break;
  case 3:
    aubio_onset_set_threshold(o, call->value);
    break;
  case 4:
    aubio_onset_set_minioi(o, call->count);
    break;
  case 5:
    aubio_onset_set_minioi_s(o, call->value);
    break;
  case 6:
    aubio_onset_set_minioi_ms(o, call->value);
    break;
  case 7:
    aubio_onset_set_delay(o, call->count);
    break;
  case 8:
    aubio_onset_set_delay_s(o, call->value);
    break;
  case 9:
    aubio_onset_set_delay_ms(o, call->value);
    break;
  case 10:
    aubio_onset_set_low_latency(o, call->count % 3);
    break;
  case 11:
    aubio_onset_set_default_parameters(
        o, call->count % (N_METHODS + 1) < N_METHODS
               ? methods[call->count % (N_METHODS + 1)]
               : "unknown");
    break;
  default:
    aubio_onset_reset(o);
    break;
  }
}

static void call_getters(aubio_onset_t *o) {
  aubio_onset_get_last(o);
  aubio_onset_get_last_s(o);
  aubio_onset_get_last_ms(o);
  aubio_onset_get_awhitening(o);
  aubio_onset_get_compression(o);
  aubio_onset_get_silence(o);
  aubio_onset_get_descriptor(o);
  aubio_onset_get_thresholded_descriptor(o);
  aubio_onset_get_threshold(o);
  aubio_onset_get_minioi(o);
  aubio_onset_get_minioi_s(o);
  aubio_onset_get_minioi_ms(o);
  aubio_onset_get_delay(o);
  aubio_onset_get_delay_s(o);
  aubio_onset_get_delay_ms(o);
  aubio_onset_get_low_latency(o);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  fuzz_input_t in = {data, size, 0};
  const char_t *method = fuzz_choice(&in, methods, N_METHODS);
  uint_t buf_size = fuzz_size(&in, MAX_SIZE);
  uint_t hop_size = fuzz_size(&in, MAX_SIZE);
  uint_t samplerate = fuzz_samplerate(&in);
  uint_t hop_rate = 0, n_blocks, max_blocks, n_calls, i, j;
  fuzz_call_t calls[MAX_CALLS];
  uint8_t count;
  fuzz_signal_t signal;
  aubio_onset_t *o;
  fvec_t *block, *onset;

  /* a size or rate that is 0 or "negative" is refused before any of this */
  if ((sint_t)hop_size > 0 && (sint_t)samplerate > 0) {
    hop_rate = samplerate / hop_size;
  }
  if (hop_rate > MAX_HOP_RATE)
    return 0;

  o = new_aubio_onset(method, buf_size, hop_size, samplerate);
  if (!o)
    return 0;

  block = new_fvec(hop_size);
  onset = new_fvec(1);

  max_blocks = FUZZ_MAX_WORK / (buf_size + hop_rate);
  if (max_blocks > MAX_BLOCKS)
    max_blocks = MAX_BLOCKS;
  /* mostly a few blocks, for the fuzzer to get through many inputs */
  count = fuzz_byte(&in);
  n_blocks = count < 192 ? 1 + count % 32u : 1 + fuzz_uint16(&in) % max_blocks;
  if (n_blocks > max_blocks)
    n_blocks = max_blocks;

  n_calls = fuzz_byte(&in) % (MAX_CALLS + 1);
  fuzz_calls_read(&in, calls, n_calls, n_blocks);

  fuzz_signal_init(&signal, &in);
  for (i = 0; i < n_blocks; i++) {
    for (j = 0; j < n_calls; j++) {
      if (calls[j].block == i)
        call_setter(o, &calls[j]);
    }
    fuzz_signal_fill(&signal, block->data, block->length);
    aubio_onset_do(o, block, onset);
  }
  call_getters(o);

  del_fvec(onset);
  del_fvec(block);
  del_aubio_onset(o);
  return 0;
}
