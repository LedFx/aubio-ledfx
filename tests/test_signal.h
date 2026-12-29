// The signal the analysis tests run over, in place of a sound file: aubio-ledfx
// has no file input since 1.0. It is what tests/create_tests_source.py used to
// write for them: one second of a 441 Hz sine at 0.7 of full scale, at
// 44100 Hz, given hop by hop as aubio_source_do gave it, the last hop
// zero-padded. Include it after aubio.h.

#include <math.h>

#ifndef M_PI
#define M_PI (3.14159265358979323846)
#endif

#define TEST_SIGNAL_SAMPLERATE 44100
#define TEST_SIGNAL_FRAMES 44100
#define TEST_SIGNAL_FREQ 441.

void test_signal_do(fvec_t *out, uint_t *pos, uint_t *read);

// the next out->length samples from *pos; *read is how many of them are
// signal, and *pos moves on by as many
void test_signal_do(fvec_t *out, uint_t *pos, uint_t *read) {
  uint_t i;
  *read = 0;
  for (i = 0; i < out->length; i++) {
    uint_t n = *pos + i;
    if (n < TEST_SIGNAL_FRAMES) {
      out->data[i] = (smpl_t)(0.7 * sin(2. * M_PI * TEST_SIGNAL_FREQ * n /
                                        TEST_SIGNAL_SAMPLERATE));
      (*read)++;
    } else {
      out->data[i] = 0.;
    }
  }
  *pos += *read;
}
