/* Fuzzes the spectral descriptors and onset functions of
 * new_aubio_specdesc(). */

#include "fuzz.h"

#define MAX_SIZE 8192u
/* more than the 700 or so frames in which the running peak of phase and
 * specdiff falls by half */
#define MAX_BLOCKS 1024u
#define MAX_RATE_CHANGES 3

/* every name that new_aubio_specdesc() knows (src/spectral/specdesc.c), and none
 * at all, which it refuses */
static const char_t *const methods[] = {
    "energy",   "specdiff", "hfc",       "complexdomain",
    "complex",  "phase",    "wphase",    "mkl",
    "kl",       "specflux", "superflux", "centroid",
    "spread",   "skewness", "kurtosis",  "slope",
    "decrease", "rolloff",  "flatness",  "old_default",
    "default",  NULL};

int LLVMFuzzerInitialize(int *argc, char ***argv);
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

int LLVMFuzzerInitialize(int *argc, char ***argv) {
  (void)argc;
  (void)argv;
  fuzz_silence_log();
  return 0;
}

static void set_samplerate(aubio_specdesc_t *o, uint_t rate) {
  if (aubio_specdesc_set_samplerate(o, rate) == 0 &&
      aubio_specdesc_get_samplerate(o) != rate) {
    __builtin_trap();
  }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  fuzz_input_t in = {data, size, 0};
  const char_t *method =
      fuzz_choice(&in, methods, sizeof(methods) / sizeof(methods[0]));
  uint_t buf_size = fuzz_size(&in, MAX_SIZE);
  uint_t hop_size, n_blocks, max_blocks, n_changes, i, j;
  uint_t change_at[MAX_RATE_CHANGES], change_to[MAX_RATE_CHANGES];
  uint8_t flags, count;
  fuzz_signal_t signal;
  aubio_specdesc_t *o;
  aubio_pvoc_t *pv = NULL;
  fvec_t *block = NULL, *desc = NULL;
  cvec_t *spectrum = NULL;

  /* "negative" sizes are left out: this constructor allocates before anything
   * refuses them */
  if (buf_size > MAX_SIZE)
    return 0;

  o = new_aubio_specdesc(method, buf_size);
  if (!o)
    return 0;

  flags = fuzz_byte(&in);
  if (flags & 1)
    set_samplerate(o, fuzz_samplerate(&in));

  /* size 0 gives an object, but no spectrum of that size can be made */
  spectrum = new_cvec(buf_size);
  if (!spectrum)
    goto done;
  desc = new_fvec(1);

  /* a phase vocoder where it takes these sizes, else the spectra come straight
   * from the input, which also gives values that no transform would */
  if (!(flags & 2)) {
    hop_size = fuzz_size(&in, buf_size);
    pv = new_aubio_pvoc(buf_size, hop_size);
    if (pv)
      block = new_fvec(hop_size);
  }

  max_blocks = FUZZ_MAX_WORK / buf_size;
  if (max_blocks > MAX_BLOCKS)
    max_blocks = MAX_BLOCKS;
  /* mostly a few blocks, for the fuzzer to get through many inputs */
  count = fuzz_byte(&in);
  n_blocks = count < 224 ? 1 + count % 32u : 1 + fuzz_uint16(&in) % max_blocks;

  n_changes = (flags >> 2) % (MAX_RATE_CHANGES + 1);
  for (i = 0; i < n_changes; i++) {
    change_at[i] = fuzz_uint16(&in) % n_blocks;
    change_to[i] = fuzz_samplerate(&in);
  }

  fuzz_signal_init(&signal, &in);
  for (i = 0; i < n_blocks; i++) {
    for (j = 0; j < n_changes; j++) {
      if (change_at[j] == i)
        set_samplerate(o, change_to[j]);
    }
    if (pv) {
      fuzz_signal_fill(&signal, block->data, block->length);
      aubio_pvoc_do(pv, block, spectrum);
    } else {
      fuzz_signal_fill(&signal, spectrum->norm, spectrum->length);
      fuzz_signal_fill(&signal, spectrum->phas, spectrum->length);
    }
    aubio_specdesc_do(o, spectrum, desc);
  }

done:
  del_aubio_pvoc(pv);
  if (block)
    del_fvec(block);
  if (desc)
    del_fvec(desc);
  if (spectrum)
    del_cvec(spectrum);
  del_aubio_specdesc(o);
  return 0;
}
