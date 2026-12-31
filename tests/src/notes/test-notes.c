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

// a block with a value that no sound has is silence, as it is for the onset and
// the pitch: the notes are those of the same tune with zeros in its place. After
// a NaN at the start of a note, no drop of the level ended that note any more,
// and an infinity gave a velocity of 127
static int test_broken_block(uint_t in_hops) {
  const smpl_t bad[] = {(smpl_t)NAN, (smpl_t)INFINITY, -(smpl_t)INFINITY,
                        (smpl_t)1e30};
  const uint_t hop_size = 512, samplerate = 44100, drop = 50, hops = 64;
  uint_t b, at, n, i, dropped = 0;
  int err = 0;
  // a longer block is taken as well: then only its end is broken
  fvec_t *in = new_fvec(in_hops * hop_size);
  fvec_t *out = new_fvec(3), *expected = new_fvec(3);
  aubio_notes_t *o = new_aubio_notes("default", 1024, hop_size, samplerate);
  aubio_notes_t *ref = new_aubio_notes("default", 1024, hop_size, samplerate);
  if (!in || !out || !expected || !o || !ref)
    return 1;
  for (b = 0; b < sizeof(bad) / sizeof(bad[0]); b++) {
    // a tone from hop 5 on, 20 dB fainter from hop drop on
    for (at = 4; at < 24; at++) {
      aubio_notes_reset(o);
      aubio_notes_reset(ref);
      for (n = 0; n < hops; n++) {
        const double level = n < 5 ? 0 : n < drop ? .3 : .03;
        for (i = 0; i < in->length; i++)
          in->data[i] = (smpl_t)(level * sin(2. * M_PI * 440. *
                                             (n * hop_size + i) / samplerate));
        if (n == at)
          in->data[(in_hops - 1) * hop_size + 7 * at] = bad[b];
        aubio_notes_do(o, in, out);
        if (n == at)
          fvec_zeros(in);
        aubio_notes_do(ref, in, expected);
        dropped += n >= drop && out->data[2] != 0;
        for (i = 0; i < 3; i++) {
          if (out->data[i] != expected->data[i]) {
            PRINT_ERR("%f in block %u: output %u of block %u is %f, %f with "
                      "zeros\n",
                      (double)bad[b], at, i, n, (double)out->data[i],
                      (double)expected->data[i]);
            err = 1;
          }
        }
      }
    }
  }
  if (!dropped) {
    PRINT_ERR("the drop ended no note\n");
    err = 1;
  }
  del_aubio_notes(ref);
  del_aubio_notes(o);
  del_fvec(expected);
  del_fvec(out);
  del_fvec(in);
  return err;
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

// a tune without gaps, stopped at many places, loud and faint, at once and with
// a fade of 20 ms: the note that is on ends with the first hop of silence, once,
// and nothing starts after it, not even the note of a sound too short for one.
// Silence itself used to end a note only where the stop was taken for the start
// of one
static int test_stops(void) {
  const uint_t buf_size = 1024, hop_size = 512, samplerate = 44100;
  const uint_t note_len = samplerate / 4;
  const uint_t fades[] = {50, samplerate / 50};
  const smpl_t levels[] = {(smpl_t).3, (smpl_t).01, (smpl_t).001};
  // the noise stays below the default silence threshold, -70 dB
  const smpl_t floors[] = {0., (smpl_t)1.e-5};
  uint_t stop, l, c, n, i, k, ended = 0, too_short = 0;
  int err = 0;
  fvec_t *in = new_fvec(hop_size), *out = new_fvec(3);
  aubio_notes_t *o = new_aubio_notes("default", buf_size, hop_size, samplerate);
  if (!in || !out || !o)
    return 1;
  for (l = 0; l < sizeof(levels) / sizeof(levels[0]); l++) {
    for (c = 0; c < 4; c++) {
      const smpl_t noise = floors[c % 2];
      const uint_t fade = fades[c / 2];
      // the hop in which the sound ends, after 3 of silence
      for (stop = 4; stop < 60; stop += stop < 14 ? 1 : 5) {
        const uint_t end = (stop + 1) * hop_size - hop_size / 3;
        uint_t seed = 1, started = 0;
        smpl_t sounding = 0;
        aubio_notes_reset(o);
        for (n = 0; n < stop + 20; n++) {
          for (i = 0; i < hop_size; i++) {
            const uint_t t = n * hop_size + i;
            smpl_t s = 0;
            if (n >= 3 && t < end) {
              const uint_t at = t - 3 * hop_size;
              const double hz = 440. * pow(2., (at / note_len * 2.) / 12.);
              const double env = t + fade < end ? 1. : (double)(end - t) / fade;
              for (k = 1; k <= 4; k++)
                s += (smpl_t)(env * sin(2. * M_PI * k * hz * at / samplerate) /
                              k);
            }
            in->data[i] =
                levels[l] * s + noise * (smpl_t)utils_lcg_noise(&seed);
          }
          aubio_notes_do(o, in, out);
          if (out->data[2] != 0) {
            if (out->data[2] != sounding) {
              PRINT_ERR("stop %u, level %f: note-off %.0f while %.0f is on\n",
                        stop, (double)levels[l], (double)out->data[2],
                        (double)sounding);
              err = 1;
            }
            sounding = 0;
            ended += n > stop;
          }
          if (out->data[0] != 0) {
            sounding = out->data[0];
            started++;
          }
          if (n > stop && (sounding != 0 || out->data[0] != 0)) {
            PRINT_ERR("stop %u, level %f, floor %g: note %.0f is on %u hops "
                      "after the end\n",
                      stop, (double)levels[l], (double)noise, (double)sounding,
                      n - stop);
            err = 1;
            break;
          }
        }
        too_short += !started;
      }
    }
  }
  // both kinds were there
  if (!ended || !too_short) {
    PRINT_ERR("%u notes ended in silence, %u sounds had none\n", ended,
              too_short);
    err = 1;
  }
  del_aubio_notes(o);
  del_fvec(out);
  del_fvec(in);
  return err;
}

// a sound of a few hops, one or two of silence, and the sound again: a note needs
// 3 hops of the sound. After 2 or 3 hops the note of the first start was still
// to come, and the silence ended the wait for it: then the second start has to be
// detected too, which takes longer
static int test_start_cut(void) {
  const uint_t hop_size = 512, samplerate = 44100;
  uint_t len, gap, n, i, notes_after = 0;
  int err = 0;
  fvec_t *in = new_fvec(hop_size), *out = new_fvec(3);
  aubio_notes_t *o = new_aubio_notes("default", 1024, hop_size, samplerate);
  if (!in || !out || !o)
    return 1;
  for (len = 2; len < 12; len++) {
    for (gap = 1; gap < 3; gap++) {
      const uint_t stop = 3 + len, back = stop + gap;
      aubio_notes_reset(o);
      for (n = 0; n < back + 12; n++) {
        for (i = 0; i < hop_size; i++)
          in->data[i] =
              n < 3 || (n >= stop && n < back)
                  ? 0
                  : (smpl_t)(.3 * sin(2. * M_PI * 440. * (n * hop_size + i) /
                                      samplerate));
        aubio_notes_do(o, in, out);
        if (out->data[0] != 0 && n >= stop) {
          notes_after++;
          if (n < back + (len < 4 ? 3 : 2)) {
            PRINT_ERR("%u hops of sound, %u of silence: a note %u hops after "
                      "the sound came back\n",
                      len, gap, n - back);
            err = 1;
          }
        }
      }
    }
  }
  if (!notes_after) {
    PRINT_ERR("no note after the silence\n");
    err = 1;
  }
  del_aubio_notes(o);
  del_fvec(out);
  del_fvec(in);
  return err;
}

// the start and the end of each note that notes gives for these tones of 0.8 s,
// one after the other without a gap or a change of level or phase, must be
// theirs, and each must start within 0.12 s, or 0.2 s for the way back over a
// step, which could be a vibrato. A median of 6 hops took the second
// of 440 and 660 Hz for 220 Hz
static int test_change_of_pitch(void) {
  const uint_t tunes[][3] = {
      {69, 76, 69}, {60, 62, 64}, {57, 69, 57}, {72, 71, 72}};
  const uint_t settings[][3] = {
      {44100, 2048, 512}, {44100, 1024, 256}, {30000, 1024, 500}};
  uint_t s, k, n, i;
  int err = 0;
  for (s = 0; s < sizeof(settings) / sizeof(settings[0]); s++) {
    const uint_t samplerate = settings[s][0], hop_size = settings[s][2];
    const uint_t len = 8 * samplerate / 10;
    fvec_t *in = new_fvec(hop_size), *out = new_fvec(3);
    aubio_notes_t *o =
        new_aubio_notes("default", settings[s][1], hop_size, samplerate);
    if (!in || !out || !o)
      return 1;
    for (k = 0; k < sizeof(tunes) / sizeof(tunes[0]); k++) {
      double phase = 0;
      uint_t found = 0, late;
      smpl_t sounding = 0;
      aubio_notes_reset(o);
      for (n = 0; n + hop_size <= 3 * len; n += hop_size) {
        for (i = 0; i < hop_size; i++) {
          const double midi = tunes[k][(n + i) / len];
          phase += 2. * M_PI * 440. * pow(2., (midi - 69.) / 12.) / samplerate;
          in->data[i] = (smpl_t)(.5 * sin(phase));
        }
        aubio_notes_do(o, in, out);
        if (out->data[2] != sounding &&
            (out->data[0] != 0 || out->data[2] != 0)) {
          PRINT_ERR("tune %u at %u Hz: %.0f ends, not %.0f\n", k, samplerate,
                    (double)out->data[2], (double)sounding);
          err = 1;
        }
        if (out->data[0] == 0) {
          // each tone lasts until the next one: no note ends alone
          if (out->data[2] != 0) {
            PRINT_ERR(
                "tune %u at %u Hz: %.0f ends %.3f s in, with no note after "
                "it\n",
                k, samplerate, (double)out->data[2],
                (double)(n + hop_size) / samplerate);
            err = 1;
          }
          continue;
        }
        sounding = out->data[0];
        late = found == 2 && tunes[k][2] == tunes[k][0] &&
               tunes[k][0] < tunes[k][1] + 3 && tunes[k][1] < tunes[k][0] + 3;
        if (found >= 3 || sounding != (smpl_t)tunes[k][found] ||
            n + hop_size > found * len + (late ? 20 : 12) * samplerate / 100) {
          PRINT_ERR("tune %u at %u Hz: note %u is %.0f, %.3f s in\n", k,
                    samplerate, found, (double)sounding,
                    (double)(n + hop_size) / samplerate);
          err = 1;
        }
        found++;
      }
      if (found != 3) {
        PRINT_ERR("tune %u at %u Hz: %u notes, not 3\n", k, samplerate, found);
        err = 1;
      }
    }
    del_aubio_notes(o);
    del_fvec(out);
    del_fvec(in);
  }
  return err;
}

// a sung tone of 3 s, with a vibrato of 5 a second, is one note, and one or two
// more if it goes far enough: not one for each time it goes back and forth
static int test_vibrato(void) {
  const uint_t samplerate = 30000, buf_size = 1024, hop_size = 500;
  const double widths[] = {.3, .5, .75, 1.}; // semitones up and down
  const double centers[] = {60., 60.5};
  uint_t w, c, i, k, n;
  int err = 0;
  for (w = 0; w < 4; w++) {
    for (c = 0; c < 2; c++) {
      fvec_t *in = new_fvec(hop_size), *out = new_fvec(3);
      aubio_notes_t *o =
          new_aubio_notes("default", buf_size, hop_size, samplerate);
      double phase = 0;
      uint_t found = 0;
      if (!in || !out || !o)
        return 1;
      for (n = 0; n + hop_size <= 3 * samplerate; n += hop_size) {
        for (i = 0; i < hop_size; i++) {
          const double t = (double)(n + i) / samplerate;
          const double midi = centers[c] + widths[w] * sin(2. * M_PI * 5. * t);
          double x = 0;
          phase += 2. * M_PI * 440. * pow(2., (midi - 69.) / 12.) / samplerate;
          for (k = 1; k < 7; k++)
            x += .3 * sin(k * phase) / k;
          in->data[i] = (smpl_t)x;
        }
        aubio_notes_do(o, in, out);
        found += out->data[0] != 0;
      }
      if (found < 1 || found > 3) {
        PRINT_ERR("vibrato of %.2f around %.1f: %u notes\n", widths[w],
                  centers[c], found);
        err = 1;
      }
      del_aubio_notes(o);
      del_fvec(out);
      del_fvec(in);
    }
  }
  return err;
}

static void keep_message(sint_t level, const char_t *message, void *data) {
  (void)level;
  snprintf((char *)data, 256, "%s", message);
}

// the onset object logs why it can't be created, and notes nothing after it
static int test_creation_message(void) {
  char message[256] = "";
  aubio_notes_t *o;
  aubio_log_set_level_function(AUBIO_LOG_ERR, keep_message, message);
  o = new_aubio_notes("default", 1024, 0, 44100);
  aubio_log_reset();
  if (o || !strstr(message, "onset: got hop_size 0")) {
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
  // eight times this doesn't fit 32 bits
  EXPECT_LOGGED(if (new_aubio_notes("default", (1u << 30) + 1024, hop_size,
                                    samplerate)) return 1);
  if (test_low_notes())
    return 1;
  // run them all, so that each one reports
  if (test_stops() + test_start_cut() + test_broken_block(1) +
      test_broken_block(2) + test_refused_silence() + test_release_drop() +
      test_change_of_pitch() + test_vibrato() + test_creation_message())
    return 1;
  aubio_cleanup();
  return 0;
}
