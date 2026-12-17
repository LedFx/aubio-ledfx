#define AUBIO_UNSTABLE 1
#include <aubio.h>
#include "utils_tests.h"

#define aubio_source_custom "wavread"

#ifdef HAVE_WAVREAD
#define HAVE_AUBIO_SOURCE_CUSTOM
#define aubio_source_custom_t aubio_source_wavread_t
#define new_aubio_source_custom new_aubio_source_wavread
#define del_aubio_source_custom del_aubio_source_wavread
#define aubio_source_custom_get_samplerate aubio_source_wavread_get_samplerate
#define aubio_source_custom_get_duration aubio_source_wavread_get_duration
#define aubio_source_custom_do aubio_source_wavread_do
#define aubio_source_custom_do_multi aubio_source_wavread_do_multi
#define aubio_source_custom_seek aubio_source_wavread_seek
#define aubio_source_custom_close aubio_source_wavread_close
#define aubio_source_custom_get_channels aubio_source_wavread_get_channels
#define aubio_source_custom_get_samplerate aubio_source_wavread_get_samplerate
#endif /* HAVE_WAVREAD */

#include "base-source_custom.h"

// this file uses the unstable aubio api, please use aubio_source instead
// see src/io/source.h and tests/src/source/test-source.c

#ifdef HAVE_WAVREAD
// 8-bit WAV samples are unsigned, with 128 as zero: they read as (b - 128) / 128
static int test_8bit (void)
{
  const unsigned char samples[8] = {0, 1, 64, 127, 128, 129, 192, 255};
  const smpl_t expected[8] = {-1., -0.9921875, -0.5, -0.0078125,
    0., 0.0078125, 0.5, 0.9921875};
  // a 44-byte header for 8 mono samples, 8 bits, 8000Hz
  const unsigned char header[44] = {
    'R', 'I', 'F', 'F', 36 + 8, 0, 0, 0, 'W', 'A', 'V', 'E',
    'f', 'm', 't', ' ', 16, 0, 0, 0,
    1, 0,             // PCM
    1, 0,             // 1 channel
    0x40, 0x1f, 0, 0, // 8000Hz
    0x40, 0x1f, 0, 0, // 8000 bytes per second
    1, 0,             // block align
    8, 0,             // 8 bits per sample
    'd', 'a', 't', 'a', 8, 0, 0, 0,
  };
  char path[PATH_MAX] = "tmp_aubio_XXXXXX";
  int fd = create_temp_sink(path);
  int err = 1;
  uint_t i, read = 0;
  FILE *f;
  aubio_source_wavread_t *s = NULL;
  fvec_t *vec = new_fvec(8);
  if (!fd || !vec) goto beach;
  f = fopen(path, "wb");
  if (!f) goto beach;
  if (fwrite(header, 1, sizeof(header), f) != sizeof(header)
      || fwrite(samples, 1, sizeof(samples), f) != sizeof(samples)) {
    fclose(f);
    goto beach;
  }
  fclose(f);
  s = new_aubio_source_wavread(path, 0, 8);
  if (!s) goto beach;
  aubio_source_wavread_do(s, vec, &read);
  if (read != 8) {
    PRINT_ERR("read %d samples from an 8-bit wav, expected 8\n", read);
    goto beach;
  }
  err = 0;
  for (i = 0; i < 8; i++) {
    if (fabs(vec->data[i] - expected[i]) > 1.e-6) {
      PRINT_ERR("8-bit sample %d read as %f, expected %f\n", samples[i],
          vec->data[i], expected[i]);
      err = 1;
    }
  }
beach:
  if (s) del_aubio_source_wavread(s);
  if (vec) del_fvec(vec);
  if (fd) close_temp_sink(path, fd);
  return err;
}
#endif /* HAVE_WAVREAD */

int main (int argc, char **argv)
{
  int err = base_main(argc, argv);
#ifdef HAVE_WAVREAD
  if (argc < 2 && test_8bit()) err = 1;
#endif /* HAVE_WAVREAD */
  return err;
}
