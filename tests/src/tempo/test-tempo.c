#include <aubio.h>
#include "utils_tests.h"

int test_wrong_params(void);
int test_hop_larger_than_win_message(void);
int test_small_step(uint_t win_size, uint_t hop_size, uint_t samplerate);

int main (int argc, char **argv)
{
  uint_t err = 0;
  if (argc < 2) {
    PRINT_MSG("no arguments given, running the built-in tests\n");
    err = test_wrong_params();
    PRINT_MSG("usage: %s <source_path> [samplerate] [win_size] [hop_size]\n",
        argv[0]);
    return err;
  }
  uint_t samplerate = 0;
  if ( argc >= 3 ) samplerate = atoi(argv[2]);
  uint_t win_size = 1024; // window size
  if ( argc >= 4 ) win_size = atoi(argv[3]);
  uint_t hop_size = win_size / 4;
  if ( argc >= 5 ) hop_size = atoi(argv[4]);
  uint_t n_frames = 0, read = 0;

  char_t *source_path = argv[1];
  aubio_source_t * source = new_aubio_source(source_path, samplerate,
      hop_size);
  if (!source) { err = 1; goto beach; }

  if (samplerate == 0 ) samplerate = aubio_source_get_samplerate(source);

  // create some vectors
  fvec_t * in = new_fvec (hop_size); // input audio buffer
  fvec_t * out = new_fvec (1); // output position

  // create tempo object
  aubio_tempo_t * o = new_aubio_tempo("default", win_size, hop_size,
      samplerate);

  if (!o) { err = 1; goto beach_tempo; }

  do {
    // put some fresh data in input vector
    aubio_source_do(source, in, &read);
    // execute tempo
    aubio_tempo_do(o,in,out);
    // do something with the beats
    if (out->data[0] != 0) {
      PRINT_MSG("beat at %.3fms, %.3fs, frame %d, %.2f bpm "
          "with confidence %.2f\n",
          aubio_tempo_get_last_ms(o), aubio_tempo_get_last_s(o),
          aubio_tempo_get_last(o), aubio_tempo_get_bpm(o),
          aubio_tempo_get_confidence(o));
    }
    n_frames += read;
  } while ( read == hop_size );

  PRINT_MSG("read %.2fs, %d frames at %dHz (%d blocks) from %s\n",
      n_frames * 1. / samplerate,
      n_frames, samplerate,
      n_frames / hop_size, source_path);

  // clean up memory
  del_aubio_tempo(o);
beach_tempo:
  del_fvec(in);
  del_fvec(out);
  del_aubio_source(source);
beach:
  aubio_cleanup();

  return err;
}

int test_wrong_params(void)
{
  uint_t win_size = 1024;
  uint_t hop_size = 256;
  uint_t samplerate = 44100;
  aubio_tempo_t *t;
  fvec_t* in, *out;
  uint_t i;

  // test wrong method fails
  EXPECT_LOGGED(if (new_aubio_tempo("undefined", win_size, hop_size, samplerate)) return 1);

  // test hop > win fails
  EXPECT_LOGGED(if (new_aubio_tempo("default", hop_size, win_size, samplerate)) return 1);
  if (test_hop_larger_than_win_message()) return 1;

  // test null hop_size fails
  EXPECT_LOGGED(if (new_aubio_tempo("default", win_size, 0, samplerate)) return 1);

  // test 1 buf_size fails
  EXPECT_LOGGED(if (new_aubio_tempo("default", 1, 1, samplerate)) return 1);

  // test null samplerate fails
  EXPECT_LOGGED(if (new_aubio_tempo("default", win_size, hop_size, 0)) return 1);

  // test short sizes workaround
  t = new_aubio_tempo("default", 2048, 2048, 500);
  if (!t) return 1;

  del_aubio_tempo(t);

  // a hop of a quarter of the samplerate or more leaves a step of 3
  // detection frames: more beats fall in one step than o->out holds
  if (test_small_step(4096, 4096, 8000)) return 1;
  if (test_small_step(1024, 512, 1000)) return 1;

  t = new_aubio_tempo("default", win_size, hop_size, samplerate);
  if (!t) return 1;

  in = new_fvec(hop_size);
  out = new_fvec(1);

  // up to step = (next_power_of_two(5.8 * samplerate / hop_size ) / 4 )
  for (i = 0; i < 256 + 1; i++)
  {
    aubio_tempo_do(t,in,out);
    PRINT_MSG("beat at %.3fms, %.3fs, frame %d, %.2f bpm "
        "with confidence %.2f, was tatum %d\n",
        aubio_tempo_get_last_ms(t), aubio_tempo_get_last_s(t),
        aubio_tempo_get_last(t), aubio_tempo_get_bpm(t),
        aubio_tempo_get_confidence(t), aubio_tempo_was_tatum(t));
  }

  del_aubio_tempo(t);
  del_fvec(in);
  del_fvec(out);

  return run_on_default_source(main);
}

static char_t tempo_last_error[256];

static void
tempo_keep_error (sint_t level, const char_t *message, void *data)
{
  (void)level; (void)data;
  strncpy (tempo_last_error, message, sizeof (tempo_last_error) - 1);
  tempo_last_error[sizeof (tempo_last_error) - 1] = '\0';
}

// the error named the window size as the hop size and the other way round
int test_hop_larger_than_win_message(void)
{
  aubio_tempo_t *t;
  tempo_last_error[0] = '\0';
  aubio_log_set_level_function (AUBIO_LOG_ERR, tempo_keep_error, NULL);
  t = new_aubio_tempo("default", 256, 1024, 44100);
  aubio_log_reset ();
  if (t) {
    del_aubio_tempo(t);
    return 1;
  }
  if (!strstr (tempo_last_error,
        "hop size (1024) is larger than window size (256)")) {
    PRINT_ERR("unexpected error message: %s", tempo_last_error);
    return 1;
  }
  return 0;
}

// clicks four times a second over a tone, 200 hops: the beat tracker wrote
// more beats than its step-long output holds, and aubio_tempo_do read them
// back (heap-buffer-overflow under AddressSanitizer)
int test_small_step(uint_t win_size, uint_t hop_size, uint_t samplerate)
{
  uint_t i, j, n = 0, beats = 0;
  uint_t click = samplerate / 4;
  aubio_tempo_t *t = new_aubio_tempo("default", win_size, hop_size,
      samplerate);
  fvec_t *in = new_fvec(hop_size);
  fvec_t *out = new_fvec(1);
  if (!t || !in || !out) return 1;
  for (i = 0; i < 200; i++) {
    for (j = 0; j < hop_size; j++, n++) {
      in->data[j] = (smpl_t)(0.3 * sin(2. * M_PI * 220. * n / samplerate));
      if (n % click == 0) in->data[j] += (smpl_t)0.9;
    }
    aubio_tempo_do(t, in, out);
    if (out->data[0] != 0) beats++;
  }
  PRINT_MSG("tempo(%d, %d, %d): %d beats, %.2f bpm\n", win_size, hop_size,
      samplerate, beats, aubio_tempo_get_bpm(t));
  del_aubio_tempo(t);
  del_fvec(in);
  del_fvec(out);
  return 0;
}
