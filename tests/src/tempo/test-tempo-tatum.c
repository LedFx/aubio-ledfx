/* The tatums stop when the beats do, and start again with them */
#include <aubio.h>
#include "utils_tests.h"

#define SR 30000
#define HOP 500
#define WIN 4096

/* clicks every 60 / bpm seconds */
static void click_hop(fvec_t *in, uint_t n, double bpm) {
  uint_t i;
  for (i = 0; i < HOP; i++) {
    double t = fmod((double)(n + i) / SR, 60. / bpm);
    in->data[i] =
        (smpl_t)(0.6 * exp(-t / 0.004) * sin(6.283185307179586 * 1500. * t));
  }
}

/* 8 s of clicks at 120 bpm, 3 s of silence, and clicks at 140 bpm that start
   somewhere else in a beat. The tatums stop when the beats do, the last tatum
   stays, and after the silence a beat comes first. With a hold they go on for that
   long. NOISE is noise below the
   threshold. TONE is loud, the same in every hop, and lasts for 8 s: there is
   no beat once the clicks have left the 6 s that the phase is taken from */
enum { DIGITAL, NOISE, TONE };
static int test_tatum_silence(const char_t *method, uint_t fast,
                              smpl_t advance_s, uint_t sig, uint_t pause,
                              smpl_t hold) {
  const uint_t start = 8 * SR, end = (pause == TONE ? 16 : 11) * SR;
  uint_t n, i, seed = 1, before = 0, late = 0, beats = 0, after = 0, first = 0;
  uint_t last_beat = 0, held = 0;
  /* a period after the end of the last click, which began half a second before */
  const uint_t stop =
      start + 4 * HOP + (hold > 0 ? (uint_t)(hold * SR) - SR / 2 : 0);
  smpl_t last = 0;
  int err = 0;
  fvec_t *in = new_fvec(HOP), *out = new_fvec(1);
  aubio_tempo_t *o = new_aubio_tempo(method, WIN, HOP, SR);
  if (!in || !out || !o)
    return 1;
  if (aubio_tempo_set_fast_response(o, fast) ||
      aubio_tempo_set_phase_advance_s(o, advance_s) ||
      aubio_tempo_set_tatum_signature(o, sig) ||
      aubio_tempo_set_hold_s(o, hold) || aubio_tempo_set_silence(o, -60))
    err = 1;
  for (n = 0; n + HOP <= end + 7 * SR; n += HOP) {
    uint_t tatum;
    if (n < start) {
      click_hop(in, n, 120.);
    } else if (n >= end) {
      click_hop(in, n - end + 3000, 140.);
    } else {
      for (i = 0; i < HOP; i++) {
        const double x =
            pause == NOISE ? 1e-4 * utils_lcg_noise(&seed)
            : pause == TONE
                ? .1 * sin(6.283185307179586 * ((n + i) % 100) / 100.)
                : 0;
        in->data[i] = (smpl_t)x;
      }
    }
    aubio_tempo_do(o, in, out);
    if (out->data[0] != 0)
      last_beat = n;
    tatum = aubio_tempo_was_tatum(o);
    if (n < start) {
      before += n >= start - 2 * SR && tatum == 1;
    } else if (n < end) {
      if (tatum && pause != TONE && n > stop)
        late++;
      held += tatum == 1 && n > start + 4 * HOP;
      /* two periods after the last beat at the most */
      if (tatum && pause == TONE && n > last_beat + SR)
        late++;
      if (n + HOP == end)
        last = aubio_tempo_get_last_tatum(o);
    } else {
      if (beats == 0 && tatum == 1)
        first++;
      if (tatum == 0 && beats == 0 && aubio_tempo_get_last_tatum(o) != last)
        first++;
      beats += tatum == 2;
      after += n >= end + 4 * SR && tatum == 1;
    }
  }
  PRINT_MSG("%s, fast %d, advance %.1f s, signature %d, pause %d, hold %.1f s: "
            "%d tatums in "
            "2 s before it, %d in it, %d after it before a beat, %d beats, %d "
            "tatums in the last 3 s\n",
            method, fast, advance_s, sig, pause, hold, before, late, first,
            beats, after);
  if (before < 2 * (sig - 1) || late || first || beats < 6 ||
      after < 5 * (sig - 1))
    err = 1;
  /* two beats and more in 1.4 s */
  if (hold > 0 && pause != TONE && held < 2 * (sig - 1))
    err = 1;
  del_aubio_tempo(o);
  del_fvec(in);
  del_fvec(out);
  return err;
}

int main(void) {
  int err = 0;
  /* "default" has a tracker of its own, "beatnn" a detection function */
  err |= test_tatum_silence("default", 1, 0, 4, DIGITAL, 0);
  err |= test_tatum_silence("specflux", 1, 0, 4, DIGITAL, 0);
  err |= test_tatum_silence("beatnn", 1, 0, 4, NOISE, 0);
  err |= test_tatum_silence("complex", 0, (smpl_t).1, 3, NOISE, 0);
  err |= test_tatum_silence("default", 1, 0, 4, TONE, 2);
  err |= test_tatum_silence("default", 1, 0, 4, DIGITAL, 2);
  err |= test_tatum_silence("specflux", 1, (smpl_t).1, 4, DIGITAL, 2);
  err |= test_tatum_silence("beatnn", 1, 0, 3, NOISE, 2);
  aubio_cleanup();
  return err;
}
