#define AUBIO_UNSTABLE 1

// this file uses the unstable aubio api, please use aubio_pitch instead
// see src/pitch/pitch.h and tests/src/pitch/test-pitch.c

#include <aubio.h>
#include "utils_tests.h"

// LedFx's settings
#define SR 30000
#define BUF 4096
#define HOP 500

// fill the newest hop of a sliding buffer with a sine at freq (0: silence)
static void slide(fvec_t *buf, smpl_t freq, uint_t *pos) {
  uint_t i;
  for (i = 0; i < buf->length - HOP; i++) {
    buf->data[i] = buf->data[i + HOP];
  }
  for (i = buf->length - HOP; i < buf->length; i++) {
    buf->data[i] = (smpl_t)(.5 * sin(2. * M_PI * freq * (*pos) / SR));
    (*pos)++;
  }
}

static int cents_off(smpl_t found, smpl_t freq) {
  // the output is rounded to 10 cents, and yinfft reads low sines sharp
  return found <= 0 || fabs(1200. * log2(found / freq)) > 25.;
}

// play freq for frames hops; return the number of outputs more than 25 cents
// from want (want = 0: the number of non-zero outputs) in the last half, and
// the lowest and highest confidence there
static uint_t play(aubio_pitchpyinfft_t *p, fvec_t *buf, fvec_t *out,
                   uint_t *pos, smpl_t freq, smpl_t want, uint_t frames,
                   smpl_t *cmin, smpl_t *cmax) {
  uint_t f, bad = 0;
  *cmin = 1.;
  *cmax = 0.;
  for (f = 0; f < frames; f++) {
    smpl_t c;
    slide(buf, freq, pos);
    aubio_pitchpyinfft_do(p, buf, out);
    if (f < frames / 2)
      continue;
    c = aubio_pitchpyinfft_get_confidence(p);
    if (c < *cmin)
      *cmin = c;
    if (c > *cmax)
      *cmax = c;
    if (want > 0 ? cents_off(out->data[0], want) : out->data[0] != 0.)
      bad++;
  }
  return bad;
}

// low sines in a short window: they were given 80 to 130 cents too high.
// Rounding to 10 cents leaves 5
static int check_low_notes(void) {
  static const double notes[] = {82.4, 98., 110.};
  fvec_t *in = new_fvec(2048), *out = new_fvec(1);
  uint_t t, i, frame;
  int failed = 0;
  if (!in || !out)
    return 1;
  for (t = 0; t < sizeof(notes) / sizeof(notes[0]); t++) {
    aubio_pitchpyinfft_t *p = new_aubio_pitchpyinfft(44100, 2048, 512);
    double cents;
    if (!p)
      return 1;
    for (frame = 0; frame < 20; frame++) {
      for (i = 0; i < in->length; i++) {
        in->data[i] = (smpl_t)(.3 * sin(2. * M_PI * notes[t] *
                                        (frame * 512 + i) / 44100.));
      }
      aubio_pitchpyinfft_do(p, in, out);
    }
    cents = 1200. * log2(out->data[0] / notes[t]);
    PRINT_MSG("%.1f Hz: %f Hz, %.1f cents off\n", notes[t], out->data[0],
              cents);
    if (!(fabs(cents) < 10.))
      failed = 1;
    del_aubio_pitchpyinfft(p);
  }
  del_fvec(in);
  del_fvec(out);
  return failed;
}

int main(void) {
  const uint_t lags[] = {0, 6};
  const smpl_t tones[] = {110., 220., 440., 1760., 3520.};
  fvec_t *buf = new_fvec(BUF), *out = new_fvec(1);
  aubio_pitchpyinfft_t *p;
  uint_t l, t, pos = 0, bad;
  smpl_t cmin, cmax;
  int failed = 0;

  // a hop of 124 days: how far the pitch can move in it does not fit a uint_t
  // before it is limited, which a sanitizer (float-cast-overflow) reports
  p = new_aubio_pitchpyinfft(100, BUF, 1u << 30);
  if (!p)
    return 1;
  del_aubio_pitchpyinfft(p);

  for (l = 0; l < sizeof(lags) / sizeof(lags[0]); l++) {
    p = new_aubio_pitchpyinfft(SR, BUF, HOP);
    if (!p)
      return 1;
    if (aubio_pitchpyinfft_get_lag(p) != 0)
      failed = 1;
    if (aubio_pitchpyinfft_set_lag(p, lags[l]) != 0)
      return 1;
    if (aubio_pitchpyinfft_get_lag(p) != lags[l])
      failed = 1;
    // nothing before the first frame lag hops ago
    fvec_zeros(buf);
    for (t = 0; t < lags[l]; t++) {
      slide(buf, 0., &pos);
      aubio_pitchpyinfft_do(p, buf, out);
      if (out->data[0] != 0. || aubio_pitchpyinfft_get_confidence(p) != 0.)
        failed = 1;
    }
    for (t = 0; t < sizeof(tones) / sizeof(tones[0]); t++) {
      // a steady tone, then silence
      bad = play(p, buf, out, &pos, tones[t], tones[t], 30, &cmin, &cmax);
      PRINT_MSG("lag %u, %.0f Hz: %u of 15 frames off, confidence %.3f-%.3f\n",
                lags[l], tones[t], bad, cmin, cmax);
      if (bad > 0 || cmin < .9)
        failed = 1;
      bad = play(p, buf, out, &pos, 0., 0., 30, &cmin, &cmax);
      PRINT_MSG(
          "lag %u, silence: %u of 15 frames voiced, confidence %.3f-%.3f\n",
          lags[l], bad, cmin, cmax);
      if (bad > 0 || cmax > .1)
        failed = 1;
    }
    // leaps wider than the band a frame can move (3.5 semitones) go through
    // the unvoiced states: down two octaves within a window, up two octaves
    // once the trough of the old period has lost to the new one
    play(p, buf, out, &pos, 880., 880., 20, &cmin, &cmax);
    bad = play(p, buf, out, &pos, 220., 220., 30, &cmin, &cmax);
    PRINT_MSG("lag %u, 880 to 220 Hz: %u of 15 frames off\n", lags[l], bad);
    if (bad > 0)
      failed = 1;
    bad = play(p, buf, out, &pos, 880., 880., 60, &cmin, &cmax);
    PRINT_MSG("lag %u, 220 to 880 Hz: %u of 30 frames off\n", lags[l], bad);
    if (bad > 0)
      failed = 1;
    del_aubio_pitchpyinfft(p);
  }

  // parameters
  if (new_aubio_pitchpyinfft(0, BUF, HOP))
    failed = 1;
  if (new_aubio_pitchpyinfft(SR, 0, HOP))
    failed = 1;
  if (new_aubio_pitchpyinfft(SR, BUF, 0))
    failed = 1;
  // odd sizes have no Nyquist bin (fftw3f builds accept them)
  if (new_aubio_pitchpyinfft(SR, 4095, HOP))
    failed = 1;
  // too short to hold two periods of C8
  if (new_aubio_pitchpyinfft(44100, 16, 16))
    failed = 1;
  p = new_aubio_pitchpyinfft(44100, 32, 16);
  if (!p)
    return 1;
  if (aubio_pitchpyinfft_set_lag(p, 65) == 0)
    failed = 1;
  if (aubio_pitchpyinfft_get_lag(p) != 0)
    failed = 1;
  fvec_zeros(buf);
  {
    fvec_t *small = new_fvec(32);
    for (t = 0; t < 4; t++)
      aubio_pitchpyinfft_do(p, small, out);
    del_fvec(small);
  }
  del_aubio_pitchpyinfft(p);
  // a hop far longer than the band, and samplerates above the weighting table
  {
    const uint_t rates[] = {8000, 44100, 96000, 192000};
    for (t = 0; t < sizeof(rates) / sizeof(rates[0]); t++) {
      p = new_aubio_pitchpyinfft(rates[t], 2048, 2048);
      if (!p)
        return 1;
      fvec_zeros(buf);
      aubio_pitchpyinfft_do(p, buf, out);
      del_aubio_pitchpyinfft(p);
    }
  }

  failed |= check_low_notes();

  del_fvec(buf);
  del_fvec(out);
  aubio_cleanup();
  return failed;
}
