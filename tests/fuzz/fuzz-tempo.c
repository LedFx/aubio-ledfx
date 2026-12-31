/* Fuzzes tempo detection, new_aubio_tempo(). */

#include <limits.h>

#include "fuzz.h"

#define MAX_SIZE 8192u
/* three quarters of a minute at 44100 / 512 */
#define MAX_BLOCKS 4096u
/* what a hop costs whatever the sizes are, in the samples of fuzz.h */
#define HOP_WORK 256u
/* The tempo object holds 6 s of hops, and the beat tracker correlates a
 * window of that length with itself, so memory and time grow with
 * samplerate / hop_size. */
#define MAX_HOP_RATE 1000u
/* "beatnn" has a window and a mel filterbank of 48 rows whose length grows
 * with the sample rate, whatever the hop size: 3 MB of filterbank here, and
 * 25 MB at the highest rate that the ratio above still allows. */
#define MAX_NN_SAMPLERATE 768000u
/* what one input in sixteen may cost, up to about a second with the
 * sanitizers: see where it is used */
#define LONG_WORK (8 * FUZZ_MAX_WORK)
#define MAX_CALLS 16

/* "default", "beatnn", every other name that new_aubio_specdesc() knows, and
 * none at all, which is refused */
static const char_t *const methods[] = {
    "default",   "beatnn",        "energy",   "specdiff",
    "hfc",       "complexdomain", "complex",  "phase",
    "wphase",    "mkl",           "kl",       "specflux",
    "superflux", "centroid",      "spread",   "skewness",
    "kurtosis",  "slope",         "decrease", "rolloff",
    "flatness",  "old_default",   NULL};

int LLVMFuzzerInitialize(int *argc, char ***argv);
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

int LLVMFuzzerInitialize(int *argc, char ***argv) {
  (void)argc;
  (void)argv;
  fuzz_silence_log();
  return 0;
}

static void call_setter(aubio_tempo_t *o, const fuzz_call_t *call) {
  switch (call->which % 12) {
  case 0:
    aubio_tempo_set_silence(o, call->value);
    break;
  case 1:
    aubio_tempo_set_threshold(o, call->value);
    break;
  case 2:
    aubio_tempo_set_phase_advance_s(o, call->value);
    break;
  case 3:
    aubio_tempo_set_phase_advance_ms(o, call->value);
    break;
  case 4:
    aubio_tempo_set_bar_length(o, call->count % 20);
    break;
  case 5:
    /* a tempo in bpm, or any value */
    aubio_tempo_set_prior(
        o, call->count & 1 ? (smpl_t)(call->count % 512) : call->value,
        call->other);
    break;
  case 6:
    aubio_tempo_set_fast_response(o, call->count % 3);
    break;
  case 7:
    aubio_tempo_set_tatum_signature(o, call->count % 70);
    break;
  case 8:
    aubio_tempo_set_delay(o, (sint_t)call->count);
    break;
  case 9:
    aubio_tempo_set_delay_s(o, call->value);
    break;
  case 10:
    /* a time that is taken, or any value */
    aubio_tempo_set_hold_s(o, call->count & 1 ? (smpl_t)(call->count % 11)
                                              : call->value);
    break;
  default:
    aubio_tempo_set_delay_ms(o, call->value);
    break;
  }
}

static void call_getters(aubio_tempo_t *o) {
  aubio_tempo_get_activation(o);
  aubio_tempo_get_downbeat_activation(o);
  aubio_tempo_get_last(o);
  aubio_tempo_get_last_s(o);
  aubio_tempo_get_last_ms(o);
  aubio_tempo_get_silence(o);
  aubio_tempo_get_hold_s(o);
  aubio_tempo_is_holding(o);
  aubio_tempo_get_threshold(o);
  aubio_tempo_get_period(o);
  aubio_tempo_get_period_s(o);
  aubio_tempo_get_bpm(o);
  aubio_tempo_get_phase(o);
  aubio_tempo_get_pulse(o);
  aubio_tempo_get_phase_advance_s(o);
  aubio_tempo_get_phase_advance_ms(o);
  aubio_tempo_get_bar_beat(o);
  aubio_tempo_get_bar_position(o);
  aubio_tempo_get_bar_confidence(o);
  aubio_tempo_get_bar_length(o);
  aubio_tempo_get_confidence(o);
  aubio_tempo_get_prior(o);
  aubio_tempo_get_prior_width(o);
  aubio_tempo_get_fast_response(o);
  aubio_tempo_get_delay(o);
  aubio_tempo_get_delay_s(o);
  aubio_tempo_get_delay_ms(o);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  fuzz_input_t in = {data, size, 0};
  const char_t *method =
      fuzz_choice(&in, methods, sizeof(methods) / sizeof(methods[0]));
  uint_t buf_size = fuzz_size(&in, MAX_SIZE);
  uint_t hop_size = fuzz_size(&in, MAX_SIZE);
  uint_t samplerate = fuzz_samplerate(&in);
  uint_t nn = method && strcmp(method, "beatnn") == 0;
  uint_t hop_rate = 0, work, n_blocks, max_blocks, n_calls, i, j;
  uint_t period = 0, next_period = 0, to_click = 0;
  fuzz_call_t calls[MAX_CALLS];
  uint8_t count;
  fuzz_signal_t signal;
  aubio_tempo_t *o;
  fvec_t *block, *beat;

  /* a size or rate that is 0 or "negative" is refused before any of this */
  if ((sint_t)hop_size > 0 && (sint_t)samplerate > 0) {
    /* the constructor refuses a ratio above INT_MAX / 6: keep those */
    if (6. * samplerate / hop_size <= INT_MAX) {
      hop_rate = samplerate / hop_size;
      if (hop_rate > MAX_HOP_RATE)
        return 0;
      if (nn && samplerate > MAX_NN_SAMPLERATE)
        return 0;
    }
  }

  o = new_aubio_tempo(method, buf_size, hop_size, samplerate);
  if (!o)
    return 0;

  block = new_fvec(hop_size);
  beat = new_fvec(1);

  /* The work of one hop, as measured: the transform of the window, and what
   * grows with the ratio, the pass over 6 s of hops that finds the beat phase
   * and the beat tracker. "beatnn" adds its network and a window of its own,
   * about a thirtieth of a second long. */
  work = HOP_WORK + buf_size + 3 * hop_rate;
  if (nn)
    work += 4096 + samplerate / 8;
  /* The beat tracker runs once a second or so of samples, which is up to a
   * thousand hops, and needs several runs to settle on a tempo and to see it
   * change. So a few inputs may cost more than the others, which is enough for
   * that but at the highest ratios with a large window or "beatnn". Some take
   * as many hops as their work allows, and most take a few, for the fuzzer to
   * try many. */
  count = fuzz_byte(&in);
  max_blocks = (count < 240 ? FUZZ_MAX_WORK : LONG_WORK) / work;
  if (max_blocks < 1)
    max_blocks = 1;
  if (max_blocks > MAX_BLOCKS)
    max_blocks = MAX_BLOCKS;
  if (count < 160) {
    n_blocks = 1 + count % 32u;
  } else if (count < 224) {
    n_blocks = 1 + fuzz_uint16(&in) % max_blocks;
  } else {
    n_blocks = max_blocks;
  }
  if (n_blocks > max_blocks)
    n_blocks = max_blocks;

  n_calls = fuzz_byte(&in) % (MAX_CALLS + 1);
  fuzz_calls_read(&in, calls, n_calls, n_blocks);

  /* Half of the time the signal is a click track whose period changes half
   * way: random bytes seldom give a steady pulse, let alone two. */
  if (fuzz_byte(&in) & 1) {
    period = 1 + fuzz_byte(&in) % 128u;
    next_period = 1 + fuzz_byte(&in) % 128u;
  }

  fuzz_signal_init(&signal, &in);
  for (i = 0; i < n_blocks; i++) {
    for (j = 0; j < n_calls; j++) {
      if (calls[j].block == i)
        call_setter(o, &calls[j]);
    }
    if (period) {
      for (j = 0; j < block->length; j++)
        block->data[j] = 0;
      if (i == n_blocks / 2)
        period = next_period;
      if (to_click == 0) {
        /* the input's own signal, one hop of it at each click */
        fuzz_signal_fill(&signal, block->data, block->length);
        to_click = period;
      }
      to_click--;
    } else {
      fuzz_signal_fill(&signal, block->data, block->length);
    }
    aubio_tempo_do(o, block, beat);
    aubio_tempo_was_tatum(o);
    aubio_tempo_get_last_tatum(o);
  }
  call_getters(o);

  del_fvec(beat);
  del_fvec(block);
  del_aubio_tempo(o);
  return 0;
}
