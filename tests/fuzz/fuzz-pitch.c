/* Fuzzes pitch detection, new_aubio_pitch(). */

#include "fuzz.h"

#define MAX_SIZE 8192u
#define MAX_BLOCKS 1024u
/* what a block costs whatever the sizes are, in the samples of fuzz.h */
#define HOP_WORK 256u
/* "pyinfft" also follows the pitch through 1682 states from block to block,
 * which costs more than its analysis of the window */
#define PYIN_HOP_WORK 16384u
/* "yin" compares every sample of half the window with that of every lag, so its
 * time grows with the square of the buffer size, unless it finds a period
 * early. This is what one input may spend on that: two blocks of the largest
 * size, and more of the smaller ones. */
#define MAX_SQUARE_WORK (1u << 25)
#define MAX_CALLS 16

/* every name in src/pitch/pitch.c, and none at all, which it refuses */
static const char_t *const methods[] = {
    "default", "yin",     "mcomb",   "schmitt", "fcomb",
    "yinfft",  "yinfast", "specacf", "pyinfft", NULL};
/* every name that aubio_pitch_set_unit() knows, and none at all */
static const char_t *const units[] = {"freq",    "hertz", "Hertz", "Hz",
                                      "f0",      "midi",  "cent",  "bin",
                                      "default", NULL};

int LLVMFuzzerInitialize(int *argc, char ***argv);
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

int LLVMFuzzerInitialize(int *argc, char ***argv) {
  (void)argc;
  (void)argv;
  fuzz_silence_log();
  return 0;
}

static void call_setter(aubio_pitch_t *o, const fuzz_call_t *call) {
  uint_t i = call->count % (sizeof(units) / sizeof(units[0]) + 1);
  switch (call->which % 3) {
  case 0:
    aubio_pitch_set_unit(o, i < sizeof(units) / sizeof(units[0]) ? units[i]
                                                                 : "unknown");
    break;
  case 1:
    aubio_pitch_set_tolerance(o, call->value);
    break;
  default:
    aubio_pitch_set_silence(o, call->value);
    break;
  }
}

static void call_getters(aubio_pitch_t *o) {
  aubio_pitch_get_tolerance(o);
  aubio_pitch_get_silence(o);
  aubio_pitch_get_confidence(o);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  fuzz_input_t in = {data, size, 0};
  const char_t *method =
      fuzz_choice(&in, methods, sizeof(methods) / sizeof(methods[0]));
  uint_t buf_size = fuzz_size(&in, MAX_SIZE);
  uint_t hop_size = fuzz_size(&in, MAX_SIZE);
  uint_t samplerate = fuzz_samplerate(&in);
  uint_t n_blocks, max_blocks, n_calls, i, j;
  fuzz_call_t calls[MAX_CALLS];
  uint8_t count;
  fuzz_signal_t signal;
  aubio_pitch_t *o;
  fvec_t *block, *pitch;

  o = new_aubio_pitch(method, buf_size, hop_size, samplerate);
  if (!o)
    return 0;

  block = new_fvec(hop_size);
  pitch = new_fvec(1);

  max_blocks =
      FUZZ_MAX_WORK /
      (buf_size + (strcmp(method, "pyinfft") ? HOP_WORK : PYIN_HOP_WORK));
  if (!strcmp(method, "yin")) {
    uint_t half = buf_size / 2;
    if (half && max_blocks > MAX_SQUARE_WORK / (half * half)) {
      max_blocks = MAX_SQUARE_WORK / (half * half);
    }
  }
  if (max_blocks < 1)
    max_blocks = 1;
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
    aubio_pitch_do(o, block, pitch);
    call_getters(o);
  }

  del_fvec(pitch);
  del_fvec(block);
  del_aubio_pitch(o);
  return 0;
}
