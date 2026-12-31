#define AUBIO_UNSTABLE 1
#include <aubio.h>
#include "onset/peakpicker_priv.h"
#include "spectral/spectral_priv.h"
#include "tempo/tempo_priv.h"
#include "utils_tests.h"

/* After reset, an object gives bit for bit what a new one with the same
 * settings gives: every output and getter, right after it and on each hop from
 * then on. Before it, the object has heard another sound, for a time that ends
 * anywhere, and at times samples that aren't numbers.
 *
 * Under Valgrind this has to stay well below the limit of a test: seconds of
 * sound only where the state needs them, and the methods that share their code
 * with another one get a few hops. */

#define RATE 44100
#define WIN 1024
#define HOP 512
#define SECONDS(s) ((s) * RATE / HOP)
#define LONG SECONDS(12) /* the longest run */
#define MAX_OUT 3500     /* half of it for the output, then the getters */

static fvec_t *in;     /* a hop */
static fvec_t *frame;  /* a window */
static cvec_t *grain;  /* a spectrum */
static fvec_t *either; /* a window, or a hop: first the hop */

#define MIN_OF(a, b) ((a) < (b) ? (a) : (b))

/* the sounds: drums at a tempo over a tone */
enum {
  /* before the reset */
  LOUD,
  BROKEN, /* the same, with samples that no sound has */
  /* after it, 26 dB lower */
  AT_ONCE,
  LATER, /* first noise below the silence threshold, then nothing */
  POP,   /* a pop, then quieter still: a peak picker forgets the pop */
};
static fvec_t *sounds[POP + 1];

static fvec_t *new_sound(uint_t sound) {
  const uint_t before = sound == LOUD || sound == BROKEN;
  const uint_t beat = (uint_t)(RATE * 60. / (before ? 97. : 126.));
  const double f = before ? 311.13 : 220.;
  uint_t n;
  /* the longest that check_ below runs with it */
  const uint_t hops = sound == LOUD  ? SECONDS(9)
                      : sound == POP ? LONG
                                     : SECONDS(1);
  fvec_t *s = new_fvec((hops + 1) * HOP + WIN);
  for (n = 0; s && n < s->length; n++) {
    uint_t t = n % beat, hop = n / HOP, seed = n + 77 * sound;
    double noise = utils_lcg_noise(&seed);
    double x = .2 * sin(2. * M_PI * f * n / RATE) +
               (n / beat % 4 ? .5 : .8) * exp(-(double)t / 1500.) * noise;
    /* pauses, for the silence gates */
    if (hop % 700 > 600 || (sound == LATER && hop < 12))
      x = 0;
    if (sound == LATER && hop < 8)
      x = 4e-4 * noise;
    if (sound == POP)
      x = hop == 1 ? noise : .03 * x;
    if (before)
      x *= 20;
    if (sound == BROKEN && n % HOP == 100 && hop % 50 == 10)
      x = NAN;
    if (sound == BROKEN && n % HOP == 100 && hop % 50 == 15)
      x = 1e30;
    s->data[n] = (smpl_t)x;
  }
  return s;
}

static void next_input(uint_t sound, uint_t hop) {
  uint_t i;
  for (i = 0; i < WIN; i++)
    frame->data[i] = sounds[sound]->data[hop * HOP + i];
  for (i = 0; i < HOP; i++)
    in->data[i] = frame->data[i];
  either = hop % 2 ? frame : in;
  for (i = 0; i < grain->length; i++) {
    grain->norm[i] = (smpl_t)fabs((double)frame->data[i]) * 10;
    grain->phas[i] = frame->data[i + 1];
  }
  /* a spectrum without peaks */
  if (sound == LATER && hop < 2)
    cvec_zeros(grain);
}

#define OUT(n) (view.data = out, view.length = (n), &view)
#define GET(value) out[length++] = (smpl_t)(value)

#define CHECK(name, type, create, settings, step, getters, reset, delete)      \
  CHECK_THEN(name, type, create, settings, (void)0, step, getters, reset,      \
             delete)

/* with something set after the reset, before the first input */
#define CHECK_THEN(name, type, create, settings, after, step, getters, reset,  \
                   delete)                                                     \
  static void step_##name(type *o, smpl_t *out, uint_t length) {               \
    fvec_t view = {length, out};                                               \
    (void)view;                                                                \
    if (length) {                                                              \
      step;                                                                    \
    }                                                                          \
    getters;                                                                   \
    (void)length;                                                              \
  }                                                                            \
  static uint_t check_##name(const char_t *method, uint_t hops) {              \
    static smpl_t x[MAX_OUT], y[MAX_OUT];                                      \
    static const struct {                                                      \
      uint_t hops, sound, then, then_hops;                                     \
    } runs[] = {{1, LOUD, AT_ONCE, SECONDS(1)},                                \
                {7, LOUD, LATER, SECONDS(1)},                                  \
                {SECONDS(9), LOUD, POP, LONG},                                 \
                {SECONDS(1), BROKEN, AT_ONCE, SECONDS(1)}};                    \
    uint_t r, n, i, heard, twin, same;                                         \
    type *a = create;                                                          \
    (void)method;                                                              \
    for (r = 0; r < sizeof(runs) / sizeof(runs[0]); r++) {                     \
      type *b = create;                                                        \
      for (twin = r ? 1 : 0; twin < 2; twin++) {                               \
        type *o = twin ? b : a;                                                \
        if (!o)                                                                \
          return 1;                                                            \
        settings;                                                              \
      }                                                                        \
      heard = MIN_OF(runs[r].hops, hops);                                      \
      for (n = 0; n < heard; n++) {                                            \
        next_input(runs[r].sound, n);                                          \
        step_##name(a, x, MAX_OUT / 2);                                        \
      }                                                                        \
      reset(a);                                                                \
      for (twin = 0; twin < 2; twin++) {                                       \
        type *o = twin ? b : a;                                                \
        (void)o;                                                               \
        after;                                                                 \
      }                                                                        \
      memset(x, 0, sizeof(x));                                                 \
      memset(y, 0, sizeof(y));                                                 \
      for (n = 0; n <= MIN_OF(runs[r].then_hops, hops); n++) {                 \
        /* first only the getters, before any input */                         \
        if (n)                                                                 \
          next_input(runs[r].then, n - 1);                                     \
        step_##name(a, x, n ? MAX_OUT / 2 : 0);                                \
        step_##name(b, y, n ? MAX_OUT / 2 : 0);                                \
        same = memcmp(x, y, sizeof(x)) == 0;                                   \
        for (i = 0; !same && i < MAX_OUT; i++) {                               \
          if (memcmp(&x[i], &y[i], sizeof(x[i])) != 0) {                       \
            PRINT_ERR("%s %s: reset after %d hops: on hop %d, value %d is "    \
                      "%g, not %g\n",                                          \
                      #name, method, heard, n, i, (double)x[i], (double)y[i]); \
            return 1;                                                          \
          }                                                                    \
        }                                                                      \
      }                                                                        \
      delete(b);                                                               \
    }                                                                          \
    delete(a);                                                                 \
    return 0;                                                                  \
  }

static uint_t with_settings; /* others than the defaults */

/* the spectrum, then the sound put together again */
static void run_pvoc(aubio_pvoc_t *o, smpl_t *out) {
  cvec_t spectrum = {WIN / 2 + 1, out, out + WIN / 2 + 1};
  fvec_t sound = {HOP, out + WIN + 2};
  aubio_pvoc_do(o, in, &spectrum);
  aubio_pvoc_rdo(o, &spectrum, &sound);
}
CHECK(pvoc, aubio_pvoc_t, new_aubio_pvoc(WIN, HOP),
      if (with_settings) aubio_pvoc_set_window(o, "hamming"), run_pvoc(o, out),
      (void)0, aubio_pvoc_reset, del_aubio_pvoc)

CHECK(specdesc, aubio_specdesc_t, new_aubio_specdesc(method, WIN),
      if (with_settings) aubio_specdesc_set_samplerate(o, 30000),
      aubio_specdesc_do(o, grain, OUT(1)),
      GET(aubio_specdesc_get_samplerate(o)), aubio_specdesc_reset,
      del_aubio_specdesc)

/* energies, which are not below 0 */
static fvec_t *bands(void) {
  static fvec_t some;
  some.data = grain->norm;
  some.length = 24;
  return &some;
}
CHECK(
    pcen, aubio_pcen_t, new_aubio_pcen(24, HOP, RATE),
    if (with_settings) {
      aubio_pcen_set_time_constant(o, (smpl_t).1);
      aubio_pcen_set_gain(o, (smpl_t).8);
      aubio_pcen_set_bias(o, 1);
      aubio_pcen_set_power(o, (smpl_t).25);
      aubio_pcen_set_eps(o, (smpl_t)1e-3);
    },
    aubio_pcen_do(o, bands(), OUT(24)), GET(aubio_pcen_get_time_constant(o));
    GET(aubio_pcen_get_smoothing(o)); GET(aubio_pcen_get_gain(o));
    GET(aubio_pcen_get_bias(o)); GET(aubio_pcen_get_power(o));
    GET(aubio_pcen_get_eps(o)), aubio_pcen_reset, del_aubio_pcen)

static fvec_t *one_value(void) {
  static fvec_t one;
  one.data = in->data;
  one.length = 1;
  return &one;
}
CHECK(
    peakpicker, aubio_peakpicker_t, new_aubio_peakpicker(),
    if (with_settings) {
      aubio_peakpicker_set_low_latency(o, 1, 2, 8, (smpl_t).99);
      aubio_peakpicker_set_threshold(o, (smpl_t).25);
    },
    aubio_peakpicker_do(o, one_value(), OUT(1)),
    GET(aubio_peakpicker_get_thresholded_input(o)->data[0]);
    GET(aubio_peakpicker_get_threshold(o));
    GET(aubio_peakpicker_get_low_latency(o)), aubio_peakpicker_reset,
    del_aubio_peakpicker)

/* as the onset uses it, and with values below 0 */
CHECK(recovery, aubio_peakpicker_t, new_aubio_peakpicker(),
      aubio_peakpicker_set_low_latency(o, 1, 2, 8, (smpl_t).99);
      aubio_peakpicker_set_spike_recovery(o, 20, 2, 4, 40),
      aubio_peakpicker_do_level(o, one_value(), in->data[0] * in->data[0],
                                OUT(1)),
      GET(aubio_peakpicker_get_thresholded_input(o)->data[0]),
      aubio_peakpicker_reset, del_aubio_peakpicker)

/* a window of many hops, which start in noise that isn't reported */
static fvec_t *part_of_hop(void) {
  static fvec_t part;
  part.data = in->data;
  part.length = HOP / 4;
  return &part;
}
CHECK(long_window, aubio_onset_t, new_aubio_onset(method, WIN, HOP / 4, RATE),
      aubio_onset_set_low_latency(o, with_settings);
      aubio_onset_set_minioi(o, 0); aubio_onset_set_delay(o, 0);
      aubio_onset_set_awhitening(o, 0); aubio_onset_set_compression(o, 1e6);
      aubio_onset_set_threshold(o, 0), aubio_onset_do(o, part_of_hop(), OUT(1)),
      GET(aubio_onset_get_last(o)), aubio_onset_reset, del_aubio_onset)

/* another method's settings after the reset, with another floor of the
 * whitening */
CHECK_THEN(refit, aubio_onset_t, new_aubio_onset("specflux", WIN, HOP, RATE),
           (void)o, aubio_onset_set_default_parameters(o, "kl"),
           aubio_onset_do(o, in, OUT(1)), GET(aubio_onset_get_descriptor(o)),
           aubio_onset_reset, del_aubio_onset)

CHECK(
    onset, aubio_onset_t, new_aubio_onset(method, WIN, HOP, RATE),
    if (with_settings) {
      aubio_onset_set_low_latency(o, !aubio_onset_get_low_latency(o));
      aubio_onset_set_awhitening(o, aubio_onset_get_awhitening(o) == 0);
      aubio_onset_set_compression(o, 5);
      aubio_onset_set_threshold(o, (smpl_t).1);
      aubio_onset_set_silence(o, -45);
      aubio_onset_set_minioi_ms(o, 30);
      aubio_onset_set_delay(o, 100);
    },
    aubio_onset_do(o, in, OUT(1)), GET(aubio_onset_get_last(o));
    GET(aubio_onset_get_last_s(o)); GET(aubio_onset_get_last_ms(o));
    GET(aubio_onset_get_awhitening(o)); GET(aubio_onset_get_compression(o));
    GET(aubio_onset_get_silence(o)); GET(aubio_onset_get_descriptor(o));
    GET(aubio_onset_get_thresholded_descriptor(o));
    GET(aubio_onset_get_minioi(o)); GET(aubio_onset_get_delay(o));
    GET(aubio_onset_get_threshold(o));
    GET(aubio_onset_get_low_latency(o)), aubio_onset_reset, del_aubio_onset)

CHECK(
    pitch, aubio_pitch_t, new_aubio_pitch(method, WIN, HOP, RATE),
    if (with_settings) {
      aubio_pitch_set_unit(o, "midi");
      aubio_pitch_set_tolerance(o, (smpl_t).3);
      aubio_pitch_set_silence(o, -30);
    },
    aubio_pitch_do(o, in, OUT(1)), GET(aubio_pitch_get_confidence(o));
    GET(aubio_pitch_get_tolerance(o));
    GET(aubio_pitch_get_silence(o)), aubio_pitch_reset, del_aubio_pitch)

/* some of them on their own: with a hop of samples, not a whole window, */
CHECK(pitchschmitt, aubio_pitchschmitt_t, new_aubio_pitchschmitt(WIN), (void)o,
      aubio_pitchschmitt_do(o, in, OUT(1)),
      GET(aubio_pitchschmitt_get_confidence(o)), aubio_pitchschmitt_reset,
      del_aubio_pitchschmitt)
CHECK(pitchfcomb, aubio_pitchfcomb_t, new_aubio_pitchfcomb(WIN, HOP), (void)o,
      aubio_pitchfcomb_do(o, either, OUT(1)),
      GET(aubio_pitchfcomb_get_confidence(o)), aubio_pitchfcomb_reset,
      del_aubio_pitchfcomb)
/* a spectrum, */
/* and the level of steady noise, which it follows with a samplerate only */
CHECK(pitchmcomb, aubio_pitchmcomb_t, new_aubio_pitchmcomb(WIN, HOP),
      if (with_settings) aubio_pitchmcomb_set_samplerate(o, RATE),
      aubio_pitchmcomb_do(o, grain, OUT(1)),
      GET(aubio_pitchmcomb_get_confidence(o)), aubio_pitchmcomb_reset,
      del_aubio_pitchmcomb)
/* and a lag */
CHECK(pitchpyinfft, aubio_pitchpyinfft_t,
      new_aubio_pitchpyinfft(RATE, WIN, HOP), aubio_pitchpyinfft_set_lag(o, 3),
      aubio_pitchpyinfft_do(o, frame, OUT(1)),
      GET(aubio_pitchpyinfft_get_confidence(o));
      GET(aubio_pitchpyinfft_get_lag(o)), aubio_pitchpyinfft_reset,
      del_aubio_pitchpyinfft)

/* a pulse every 40 frames, later on some hops than on others */
static fvec_t *pulses(void) {
  const uint_t later = (uint_t)(MIN_OF(fabs((double)in->data[0]), 1) * 39);
  uint_t i;
  for (i = 0; i < WIN; i++)
    frame->data[i] = (i + later) % 40 == 0 ? 1 : 0;
  return frame;
}
CHECK(beattracking, aubio_beattracking_t,
      new_aubio_beattracking(WIN, HOP, RATE),
      if (with_settings) aubio_beattracking_set_prior(o, 100, 2),
      aubio_beattracking_do(o, pulses(), OUT(WIN / 4)),
      GET(aubio_beattracking_get_bpm(o));
      GET(aubio_beattracking_get_confidence(o));
      GET(aubio_beattracking_get_prior(o)), aubio_beattracking_reset,
      del_aubio_beattracking)

CHECK_THEN(
    tempo, aubio_tempo_t, new_aubio_tempo(method, WIN, HOP, RATE),
    if (with_settings) {
      aubio_tempo_set_fast_response(o, 0);
      aubio_tempo_set_silence(o, -45);
      aubio_tempo_set_threshold(o, (smpl_t).2);
      aubio_tempo_set_delay(o, -300);
      aubio_tempo_set_phase_advance_s(o, (smpl_t).05);
      aubio_tempo_set_bar_length(o, 3);
      aubio_tempo_set_prior(o, 100, 2);
      aubio_tempo_set_tatum_signature(o, 3);
    },
    if (with_settings) {
      aubio_tempo_set_fast_response(o, 1);
      aubio_tempo_set_prior(o, 110, 1);
      aubio_tempo_set_bar_length(o, 4);
    },
    aubio_tempo_do(o, in, OUT(1)), GET(aubio_tempo_get_activation(o));
    GET(aubio_tempo_get_downbeat_activation(o)); GET(aubio_tempo_get_last(o));
    GET(aubio_tempo_get_last_s(o)); GET(aubio_tempo_get_last_ms(o));
    GET(aubio_tempo_get_silence(o)); GET(aubio_tempo_get_threshold(o));
    GET(aubio_tempo_get_period(o)); GET(aubio_tempo_get_period_s(o));
    GET(aubio_tempo_get_bpm(o)); GET(aubio_tempo_get_phase(o));
    GET(aubio_tempo_get_pulse(o)); GET(aubio_tempo_get_phase_advance_s(o));
    GET(aubio_tempo_get_bar_beat(o)); GET(aubio_tempo_get_bar_position(o));
    GET(aubio_tempo_get_bar_confidence(o)); GET(aubio_tempo_get_bar_length(o));
    GET(aubio_tempo_get_confidence(o)); GET(aubio_tempo_get_prior(o));
    GET(aubio_tempo_get_prior_width(o)); GET(aubio_tempo_get_fast_response(o));
    GET(aubio_tempo_heard_beat(o)); GET(aubio_tempo_heard_bpm(o));
    GET(aubio_tempo_get_hold_s(o)); GET(aubio_tempo_is_holding(o));
    GET(aubio_tempo_was_tatum(o)); GET(aubio_tempo_get_last_tatum(o));
    GET(aubio_tempo_get_delay(o)), aubio_tempo_reset, del_aubio_tempo)

CHECK(
    notes, aubio_notes_t, new_aubio_notes(method, WIN, HOP, RATE),
    if (with_settings) {
      aubio_notes_set_silence(o, -40);
      aubio_notes_set_minioi_ms(o, 60);
      aubio_notes_set_release_drop(o, 5);
    },
    aubio_notes_do(o, in, OUT(3)), GET(aubio_notes_get_silence(o));
    GET(aubio_notes_get_minioi_ms(o));
    GET(aubio_notes_get_release_drop(o)), aubio_notes_reset, del_aubio_notes)

int main(void) {
  static const char_t *const onsets[] = {
      "default",  "energy", "hfc", "complex",  "phase",     "wphase",
      "specdiff", "kl",     "mkl", "specflux", "superflux", "old_default"};
  static const char_t *const pitches[] = {"yin",     "yinfast", "yinfft",
                                          "pyinfft", "mcomb",   "fcomb",
                                          "schmitt", "specacf"};
  static const char_t *const tempos[] = {"energy", "phase", "wphase",
                                         "specdiff", "superflux"};
  uint_t failed = 0, i;
  in = new_fvec(HOP);
  frame = new_fvec(WIN);
  grain = new_cvec(WIN);
  if (!in || !frame || !grain)
    return 1;
  for (i = 0; i <= POP; i++) {
    sounds[i] = new_sound(i);
    if (!sounds[i])
      return 1;
  }
  for (with_settings = 0; with_settings < 2; with_settings++) {
    failed += check_pvoc("", 41);
    failed += check_pcen("", 41);
    failed += check_peakpicker("", SECONDS(9));
    failed += check_recovery("", SECONDS(9));
    for (i = 0; i < sizeof(onsets) / sizeof(onsets[0]); i++) {
      failed += check_specdesc(onsets[i], 20);
      failed += check_onset(onsets[i], i ? 20 : SECONDS(9));
    }
    failed += check_long_window("default", 41);
    failed += check_notes("default", SECONDS(1));
    for (i = 0; i < sizeof(pitches) / sizeof(pitches[0]); i++)
      failed += check_pitch(pitches[i], 20);
    failed += check_pitchschmitt("", 20);
    failed += check_pitchfcomb("", 20);
    failed += check_pitchmcomb("", 20);
    failed += check_pitchpyinfft("", 20);
    failed += check_refit("", 41);
    failed += check_beattracking("", 41);
    failed += check_tempo("default", LONG);
    failed += check_tempo("beatnn", SECONDS(1));
    /* the only one whose phase is a step back over a beat at the reset */
    failed += check_tempo("complex", SECONDS(1));
    for (i = 0; i < sizeof(tempos) / sizeof(tempos[0]); i++)
      failed += check_tempo(tempos[i], 20);
  }
  for (i = 0; i <= POP; i++)
    del_fvec(sounds[i]);
  del_cvec(grain);
  del_fvec(frame);
  del_fvec(in);
  return failed != 0;
}
