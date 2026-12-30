#include <aubio.h>
#include "utils_tests.h"

// A harmonic tone (6 harmonics, 5 ms attack, slow decay) for each MIDI note
// from 30 to 60, 0.6 s each with 0.1 s of silence after it. Every note must
// get one note-on with its own pitch, and every note-off must name the note
// that is sounding: notes at or below MIDI 45 were dropped, but their
// note-off was still sent.
static int test_low_notes(void) {
  const uint_t samplerate = 44100, buf_size = 1024, hop_size = 512;
  const uint_t first = 30, last = 60;
  const uint_t lead = samplerate / 5, note_len = 6 * samplerate / 10,
               gap = samplerate / 10, step = note_len + gap;
  const uint_t total = lead + (last - first + 1) * step;
  uint_t n, i, k, t, found[61] = {0};
  smpl_t sounding = 0;
  int err = 0;
  fvec_t *in = new_fvec(hop_size);
  fvec_t *out = new_fvec(3);
  aubio_notes_t *o = new_aubio_notes("default", buf_size, hop_size, samplerate);
  if (!in || !out || !o)
    return 1;
  for (n = 0; n + hop_size <= total; n += hop_size) {
    for (i = 0; i < hop_size; i++) {
      smpl_t s = 0.;
      t = n + i;
      if (t >= lead && (t - lead) % step < note_len) {
        uint_t note = first + (t - lead) / step;
        double f = 440. * pow(2., ((double)note - 69.) / 12.);
        double u = (double)((t - lead) % step) / samplerate;
        double env = (u < .005 ? u / .005 : 1.) * exp(-2. * u);
        for (k = 1; k <= 6; k++) {
          s += (smpl_t)(.3 * env * sin(2. * M_PI * k * f * u) / k);
        }
      }
      in->data[i] = s;
    }
    aubio_notes_do(o, in, out);
    // nor does anything end before the first note
    if (out->data[2] != 0) {
      if (out->data[2] != sounding) {
        PRINT_ERR("note-off %.0f at %.2fs, but the note sounding is %.0f\n",
                  out->data[2], (double)n / samplerate, sounding);
        err = 1;
      }
      sounding = 0;
    }
    if (out->data[0] > 0) {
      // the note playing in this block
      uint_t note = n >= lead ? first + (n - lead) / step : 0;
      sounding = out->data[0];
      if (note >= first && note <= last && out->data[0] == (smpl_t)note) {
        found[note]++;
      } else {
        PRINT_ERR("note-on %.0f at %.2fs, while playing %u\n", out->data[0],
                  (double)n / samplerate, note);
        err = 1;
      }
    }
  }
  for (k = first; k <= last; k++) {
    if (found[k] != 1) {
      PRINT_ERR("MIDI note %u: %u note-on(s), expected 1\n", k, found[k]);
      err = 1;
    }
  }
  del_aubio_notes(o);
  del_fvec(out);
  del_fvec(in);
  return err;
}

// a block of infinite samples has an infinite level: a note that starts on it
// is sent with the largest velocity. The level used to be converted to an int,
// which gave velocity 1 on x86-64
static int test_infinite_level(void) {
  const uint_t buf_size = 1024, hop_size = 256, samplerate = 44100;
  fvec_t *in = new_fvec(hop_size), *notes = new_fvec(3);
  uint_t at, h, i, sent = 0, n;
  if (!in || !notes)
    return 1;
  // the note is sent some hops after its onset: try each of them
  for (at = 10; at < 30; at++) {
    aubio_notes_t *o =
        new_aubio_notes("default", buf_size, hop_size, samplerate);
    if (!o)
      return 1;
    for (h = 0, n = 0; h <= at; h++) {
      for (i = 0; i < hop_size; i++, n++)
        in->data[i] =
            h < 10 ? 0
            : h == at
                ? INFINITY
                : (smpl_t)(.5 * sin(6.283185307179586 * 440. * n / samplerate));
      aubio_notes_do(o, in, notes);
    }
    if (notes->data[0] != 0) {
      sent++;
      if (notes->data[1] != 127) {
        PRINT_ERR("velocity %f at hop %d\n", (double)notes->data[1], at);
        return 1;
      }
    }
    del_aubio_notes(o);
  }
  del_fvec(in);
  del_fvec(notes);
  return !sent;
}

// hop n of ten harmonic tones, MIDI 60 to 69, 0.3 s each with 0.1 s of silence
// after it, at 44100 Hz. A faint noise floor, below the default silence
// threshold and above -200 dB, so that a lower threshold shows in the output
static void several_notes(fvec_t *in, uint_t n) {
  uint_t seed = n + 1;
  const uint_t samplerate = 44100;
  const uint_t note_len = 3 * samplerate / 10, step = 4 * samplerate / 10;
  uint_t i, k;
  for (i = 0; i < in->length; i++) {
    uint_t t = n * in->length + i;
    smpl_t s = 0.;
    if (t / step < 10 && t % step < note_len) {
      double f = 440. * pow(2., (60. + (t / step) - 69.) / 12.);
      double u = (double)(t % step) / samplerate;
      double env = (u < .005 ? u / .005 : 1.) * exp(-2. * u);
      for (k = 1; k <= 6; k++) {
        s += (smpl_t)(.3 * env * sin(2. * M_PI * k * f * u) / k);
      }
    }
    in->data[i] = s + (smpl_t)(3.e-5 * utils_lcg_noise(&seed));
  }
}

// a refused silence threshold leaves the object as it was: it reads the same
// and finds the same notes as one that never got the value
static int test_refused_silence(void) {
  const uint_t buf_size = 1024, hop_size = 512, samplerate = 44100;
  const smpl_t refused[] = {70., -201., NAN, INFINITY, -INFINITY};
  uint_t r, n, i;
  int err = 0;
  fvec_t *in = new_fvec(hop_size);
  fvec_t *out = new_fvec(3), *expected = new_fvec(3);
  if (!in || !out || !expected)
    return 1;
  for (r = 0; r < sizeof(refused) / sizeof(refused[0]); r++) {
    uint_t found = 0, differs = 0;
    aubio_notes_t *o =
        new_aubio_notes("default", buf_size, hop_size, samplerate);
    aubio_notes_t *ref =
        new_aubio_notes("default", buf_size, hop_size, samplerate);
    smpl_t silence;
    if (!o || !ref)
      return 1;
    silence = aubio_notes_get_silence(o);
    EXPECT_LOGGED(if (!aubio_notes_set_silence(o, refused[r])) return 1);
    if (aubio_notes_get_silence(o) != silence) {
      PRINT_ERR("silence %f changed the threshold\n", (double)refused[r]);
      err = 1;
    }
    for (n = 0; n < 4 * samplerate / hop_size; n++) {
      several_notes(in, n);
      aubio_notes_do(o, in, out);
      aubio_notes_do(ref, in, expected);
      for (i = 0; i < 3; i++)
        differs += out->data[i] != expected->data[i];
      found += expected->data[0] > 0;
    }
    if (differs || found <= 5) {
      PRINT_ERR("silence %f: %u outputs differ, %u notes expected\n",
                (double)refused[r], differs, found);
      err = 1;
    }
    del_aubio_notes(o);
    del_aubio_notes(ref);
  }
  del_fvec(expected);
  del_fvec(out);
  del_fvec(in);
  return err;
}

static int test_release_drop(void) {
  const smpl_t refused[] = {0., -1., NAN, INFINITY, -INFINITY};
  const smpl_t taken[] = {(smpl_t).001, 100.};
  uint_t r;
  int err = 0;
  aubio_notes_t *o = new_aubio_notes("default", 1024, 512, 44100);
  smpl_t release_drop;
  if (!o)
    return 1;
  release_drop = aubio_notes_get_release_drop(o);
  for (r = 0; r < sizeof(refused) / sizeof(refused[0]); r++) {
    uint_t status = 0;
    EXPECT_LOGGED(status = aubio_notes_set_release_drop(o, refused[r]));
    if (!status || aubio_notes_get_release_drop(o) != release_drop) {
      PRINT_ERR("release drop %f was not refused\n", (double)refused[r]);
      err = 1;
      aubio_notes_set_release_drop(o, release_drop);
    }
  }
  for (r = 0; r < sizeof(taken) / sizeof(taken[0]); r++) {
    if (aubio_notes_set_release_drop(o, taken[r]) ||
        aubio_notes_get_release_drop(o) != taken[r]) {
      PRINT_ERR("release drop %f was not taken\n", (double)taken[r]);
      err = 1;
    }
  }
  del_aubio_notes(o);
  return err;
}

static void keep_message(sint_t level, const char_t *message, void *data) {
  (void)level;
  snprintf((char *)data, 256, "%s", message);
}

// the onset object logs why it can't be created; notes must not then blame the
// method, which may well be a known one
static int test_creation_message(void) {
  char message[256] = "";
  aubio_notes_t *o;
  aubio_log_set_level_function(AUBIO_LOG_ERR, keep_message, message);
  o = new_aubio_notes("default", 1024, 0, 44100);
  aubio_log_reset();
  if (o || !strstr(message, "onset detection") ||
      !strstr(message, "hop size 0") || strstr(message, "unknown")) {
    PRINT_ERR("hop size 0 gave: %s\n", message);
    return 1;
  }
  return 0;
}

int main(void) {
  uint_t buf_size = 2048;
  uint_t hop_size = 512;
  uint_t samplerate = 44100;
  smpl_t silence, minioi_ms, release_drop;
  aubio_notes_t *o = new_aubio_notes("default", buf_size, hop_size, samplerate);
  silence = aubio_notes_get_silence(o);
  minioi_ms = aubio_notes_get_minioi_ms(o);
  release_drop = aubio_notes_get_release_drop(o);
  if (aubio_notes_set_silence(o, silence))
    return 1;
  if (aubio_notes_set_minioi_ms(o, minioi_ms))
    return 1;
  if (aubio_notes_set_release_drop(o, release_drop))
    return 1;
  del_aubio_notes(o);
  // the method is the onset detection function
  {
    const char_t *methods[] = {"hfc",      "energy", "specflux",
                               "complex",  "phase",  "wphase",
                               "specdiff", "kl",     "mkl"};
    uint_t m;
    for (m = 0; m < sizeof(methods) / sizeof(methods[0]); m++) {
      o = new_aubio_notes(methods[m], buf_size, hop_size, samplerate);
      if (!o) {
        PRINT_ERR("new_aubio_notes(\"%s\") failed\n", methods[m]);
        return 1;
      }
      del_aubio_notes(o);
    }
  }
  // test wrong arguments
  EXPECT_LOGGED(
      if (new_aubio_notes("unknown", buf_size, hop_size, samplerate)) return 1);
  EXPECT_LOGGED(
      if (new_aubio_notes(NULL, buf_size, hop_size, samplerate)) return 1);
  EXPECT_LOGGED(
      if (new_aubio_notes("default", 0, hop_size, samplerate)) return 1);
  EXPECT_LOGGED(
      if (new_aubio_notes("default", buf_size, 0, samplerate)) return 1);
  EXPECT_LOGGED(
      if (new_aubio_notes("default", buf_size, hop_size, 0)) return 1);
  // four times this doesn't fit 32 bits
  EXPECT_LOGGED(if (new_aubio_notes("default", (1u << 30) + 1024, hop_size,
                                    samplerate)) return 1);
  if (test_low_notes())
    return 1;
  if (test_infinite_level())
    return 1;
  // run all three, so that each one reports
  if (test_refused_silence() + test_release_drop() + test_creation_message())
    return 1;
  aubio_cleanup();
  return 0;
}
