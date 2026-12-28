#include <aubio.h>
#include "utils_tests.h"

// Every pitch method at the edges of its input: tones close to half the sample
// rate, and a constant signal.

#define WIN 2048
#define HOP 512
#define RATE 44100
// the window is full after WIN / HOP hops; one more, so that the frame before,
// which fcomb and mcomb take phase differences against, is full too
#define FULL (WIN / HOP)
// then three more windows: some results change from hop to hop
#define HOPS (4 * FULL + 4)

static const char_t *methods[] = { "schmitt", "fcomb", "mcomb", "yin",
  "yinfast", "yinfft", "specacf", "pyinfft" };

#define N_METHODS (sizeof (methods) / sizeof (methods[0]))

// the highest pitch pyinfft has a state for, MIDI note 108, with the rounding
// of its frequency table
#define PYIN_HIGHEST 4186.02

// the output of a tone, on one hop with the window full of it
static int
check_tone (const char_t * method, double freq, smpl_t found)
{
  if (!strcmp (method, "fcomb") || !strcmp (method, "mcomb")) {
    // the two read the spectrum, and refine the peak bin (21.5 Hz wide) by its
    // phase advance, which leaves under 1 Hz on a steady tone. mcomb picks a
    // peak only in a bin with a neighbor on both sides, which the last bin,
    // at half the sample rate, has not: it finds nothing there.
    double want = !strcmp (method, "mcomb") && freq == RATE / 2. ? 0. : freq;
    if (!(fabs (found - want) <= 1.)) {
      PRINT_ERR ("%s on %.1f Hz: found %f Hz, expected %.1f Hz\n", method,
          freq, found, want);
      return 1;
    }
  } else if (!strcmp (method, "pyinfft")) {
    // the tone is far above pyinfft's range: whatever it finds, 0 included
    // (unvoiced), is not above its highest note
    if (!(found >= 0. && found <= PYIN_HIGHEST)) {
      PRINT_ERR ("%s on %.1f Hz: found %f Hz, expected 0 to %.2f Hz\n",
          method, freq, found, PYIN_HIGHEST);
      return 1;
    }
  } else if (!strcmp (method, "schmitt")) {
    // schmitt counts whole samples between threshold crossings, which can't
    // resolve a period of little more than 2 samples (22005.9 Hz reads as
    // 6630 Hz): only the bounds hold
    if (!(found > 0. && found <= RATE / 2.)) {
      PRINT_ERR ("%s on %.1f Hz: found %f Hz, expected above 0 and at most "
          "%d Hz\n", method, freq, found, RATE / 2);
      return 1;
    }
  } else if (!strcmp (method, "specacf")) {
    // specacf is not held to a value on these tones, only to a positive one
    if (!(found > 0.)) {
      PRINT_ERR ("%s on %.1f Hz: found %f Hz, expected above 0\n", method, freq,
          found);
      return 1;
    }
  } else {
    // yin, yinfast and yinfft look for a period in samples. Periods
    // of 2 to 2.2 samples fall between the lags, so what they return is the
    // period or a whole multiple of it (a subharmonic, such as 2205 Hz for
    // 19845 Hz); which one depends on rounding. A parabola through three lags
    // places it, within a quarter of a sample (0.15 at most when written).
    // The result can be above half the sample rate (23210 Hz for 22050 Hz).
    double period = RATE / freq;
    double lag = found > 0. ? RATE / (double) found : 0.;
    double k = floor (lag / period + .5);
    if (!(k >= 1. && fabs (lag - k * period) <= .25)) {
      PRINT_ERR ("%s on %.1f Hz: found %f Hz, a period of %f samples, expected"
          " a multiple of %f\n", method, freq, found, lag, period);
      return 1;
    }
  }
  return 0;
}

// the output and confidence of a constant signal, on one hop with the window
// full of it
static int
check_constant (const char_t * method, double level, smpl_t found,
    smpl_t confidence)
{
  // A constant has no period, so which frequency a method reports is down to
  // rounding and only its bounds hold. The confidence has to say so: 0.01
  // leaves room for pyinfft, which keeps a small probability (1e-4) for a
  // pitch in any signal. schmitt, fcomb and mcomb have no confidence and
  // give 0.
  int has_confidence = strcmp (method, "schmitt") && strcmp (method, "fcomb")
    && strcmp (method, "mcomb");
  // 1 Hz above half the sample rate: fcomb's peak can be the last bin, and is
  // refined by its phase as in check_tone
  if (!(found >= 0. && found <= RATE / 2. + 1.)
      || !(has_confidence ? confidence < .01 : confidence == 0.)) {
    PRINT_ERR ("%s on a constant %g: found %f Hz, confidence %f, expected 0 to"
        " %d Hz and confidence %s\n", method, level, found, confidence,
        RATE / 2 + 1, has_confidence ? "under 0.01" : "0");
    return 1;
  }
  return 0;
}

// run one method over a tone of amplitude 0.5 at freq, or over a constant
// signal at level when freq is 0
static int
run (const char_t * method, double freq, double level)
{
  uint_t n, i, t = 0;
  int err = 0;
  smpl_t found = 0., confidence = 0.;
  // a sine that starts at 0 is sampled at its zeros at half the sample rate,
  // which is silence: start that one at its peak
  const double phase = freq == RATE / 2. ? M_PI / 2. : 0.;
  fvec_t *input = new_fvec (HOP);
  fvec_t *out = new_fvec (1);
  aubio_pitch_t *o = new_aubio_pitch (method, WIN, HOP, RATE);
  if (!input || !out || !o) {
    PRINT_ERR ("%s: could not create the objects\n", method);
    err = 1;
    goto done;
  }
  for (n = 0; n < HOPS && !err; n++) {
    for (i = 0; i < HOP; i++, t++) {
      input->data[i] = (smpl_t)(freq > 0.
          ? .5 * sin (2. * M_PI * freq * t / RATE + phase) : level);
    }
    aubio_pitch_do (o, input, out);
    found = out->data[0];
    confidence = aubio_pitch_get_confidence (o);
    // On every hop, the first ones with a part-filled window included.
    // pyinfft's confidence is a sum of probabilities, and may round to a few
    // units in the last place above 1
    if (!isfinite (found) || !(confidence >= 0. && confidence <= 1. + 1e-6)) {
      PRINT_ERR ("%s on %.1f Hz, level %g, hop %u: found %f Hz, confidence %f,"
          " expected finite and 0 to 1\n", method, freq, level, n, found,
          confidence);
      err = 1;
    } else if (n >= FULL) {
      err = freq > 0. ? check_tone (method, freq, found)
          : check_constant (method, level, found, confidence);
    }
  }
  PRINT_MSG ("%s on %.1f Hz, level %g: %f Hz, confidence %f\n", method, freq,
      level, found, confidence);
done:
  if (o) del_aubio_pitch (o);
  if (out) del_fvec (out);
  if (input) del_fvec (input);
  return err;
}

int main (void)
{
  const double tones[] = { .45 * RATE, .49 * RATE, .499 * RATE, .5 * RATE };
  const double levels[] = { .5, -1. };
  uint_t m, i;
  int err = 0;
  for (m = 0; m < N_METHODS; m++) {
    for (i = 0; i < sizeof (tones) / sizeof (tones[0]); i++) {
      err |= run (methods[m], tones[i], 0.);
    }
    for (i = 0; i < sizeof (levels) / sizeof (levels[0]); i++) {
      err |= run (methods[m], 0., levels[i]);
    }
  }
  aubio_cleanup ();
  return err;
}
