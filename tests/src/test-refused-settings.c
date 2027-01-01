#define AUBIO_UNSTABLE 1
#include <aubio.h>
#include "aubio_priv.h"
#include "utils_tests.h"
#include "tempo/livebeat_model.h"

/* A setter that returns non-zero has changed nothing. Of two objects that hear
 * the same, one is given the values that its setters refuse, one more every few
 * hops; its outputs and getters stay those of the other. Before, both get
 * settings that aren't the defaults, as a refused value could bring those
 * back. */

#define RATE 44100
#define WIN 1024
#define HOP 512
#define HOPS 200
#define NO_MORE 1000                /* after the last value that is refused */
#define MAX_OUT (2 * (WIN + 2) + 3) /* two spectra and three settings */

static fvec_t *in;    /* a hop of sound */
static fvec_t *frame; /* a window of it */
static cvec_t *grain; /* a spectrum */

/* a tone, with a burst of noise every half second (120 bpm) */
static void next_input(uint_t hop) {
  uint_t i, seed;
  for (i = 0; i < WIN; i++) {
    uint_t n = hop * HOP + i, t = n % (RATE / 2);
    double x = 0.2 * sin(2. * M_PI * 440. * n / RATE);
    seed = n;
    if (t < 4000)
      x += 0.7 * exp(-(double)t / 800.) * utils_lcg_noise(&seed);
    frame->data[i] = (smpl_t)x;
    if (i < HOP)
      in->data[i] = (smpl_t)x;
  }
  for (i = 0; i < grain->length; i++) {
    grain->norm[i] = ABS(frame->data[i]) * 10;
    grain->phas[i] = frame->data[i + 1];
  }
}

/* the output, then the getters */
#define OUT(n) (view.data = out, view.length = (n), &view)
/* a spectrum at the start of the output */
#define SPECTRUM                                                               \
  (bins.norm = out, bins.phas = out + grain->length,                           \
   bins.length = grain->length, &bins)
#define GET(value) out[length++] = (smpl_t)(value)

/* another one after it */
static cvec_t *second_spectrum(smpl_t *out) {
  static cvec_t view;
  view.length = grain->length;
  view.norm = out + 2 * view.length;
  view.phas = view.norm + view.length;
  return &view;
}

/* a hop of the output, after the spectrum */
static fvec_t *rest(smpl_t *out) {
  static fvec_t view;
  view.data = out + 2 * grain->length;
  view.length = HOP;
  return &view;
}

/* one value of a vector */
static fvec_t *first(fvec_t *v) {
  static fvec_t view;
  view.data = v->data;
  view.length = 1;
  return &view;
}

/* bad(o, i) gives o the i-th value: what the setter returned, or NO_MORE */
#define CHECK(name, type, create, settings, step, delete)                      \
  static void step_##name(type *o, smpl_t *out) {                              \
    fvec_t view;                                                               \
    cvec_t bins;                                                               \
    uint_t length = 0;                                                         \
    (void)view;                                                                \
    (void)bins;                                                                \
    step;                                                                      \
    (void)length;                                                              \
  }                                                                            \
  static int check_##name(void) {                                              \
    static smpl_t x[MAX_OUT], y[MAX_OUT];                                      \
    uint_t n, i = 0, result, j, twin;                                          \
    type *a = create, *b = create;                                             \
    for (twin = 0; twin < 2; twin++) {                                         \
      type *o = twin ? b : a;                                                  \
      if (!o)                                                                  \
        return 1;                                                              \
      settings;                                                                \
    }                                                                          \
    for (n = 0; n < HOPS; n++) {                                               \
      next_input(n);                                                           \
      if (n >= 20 && n % 5 == 0) {                                             \
        aubio_tests_capture_log();                                             \
        result = bad_##name(a, i);                                             \
        aubio_log_reset();                                                     \
        if (result == 0) {                                                     \
          PRINT_ERR("%s: value %d was taken\n", #name, i);                     \
          return 1;                                                            \
        }                                                                      \
        if (result != NO_MORE)                                                 \
          i++;                                                                 \
      }                                                                        \
      step_##name(a, x);                                                       \
      step_##name(b, y);                                                       \
      for (j = 0; j < MAX_OUT; j++) {                                          \
        if (x[j] != y[j]) {                                                    \
          PRINT_ERR("%s: after refused value %d, value %d is %g, not %g\n",    \
                    #name, (sint_t)i - 1, j, (double)x[j], (double)y[j]);      \
          return 1;                                                            \
        }                                                                      \
      }                                                                        \
    }                                                                          \
    if (bad_##name(a, i) != NO_MORE) {                                         \
      PRINT_ERR("%s: more values than hops for them\n", #name);                \
      return 1;                                                                \
    }                                                                          \
    delete(a);                                                                 \
    delete(b);                                                                 \
    return 0;                                                                  \
  }

static uint_t bad_onset(aubio_onset_t *o, uint_t i) {
  switch (i) {
  case 0:
    return aubio_onset_set_default_parameters(o, "nope");
  case 1:
    return aubio_onset_set_default_parameters(o, "centroid");
  case 2:
    return aubio_onset_set_default_parameters(o, NULL);
  case 3:
    return aubio_onset_set_compression(o, -1);
  case 4:
    return aubio_onset_set_silence(o, (smpl_t)NAN);
  case 5:
    return aubio_onset_set_threshold(o, (smpl_t)INFINITY);
  case 6:
    return aubio_onset_set_minioi_s(o, -1);
  case 7:
    return aubio_onset_set_minioi_ms(o, (smpl_t)1e30);
  case 8:
    return aubio_onset_set_delay_s(o, (smpl_t)NAN);
  case 9:
    return aubio_onset_set_delay_ms(o, -1);
  default:
    return NO_MORE;
  }
}
CHECK(onset, aubio_onset_t, new_aubio_onset("specflux", WIN, HOP, RATE),
      aubio_onset_set_minioi(o, 1234);
      aubio_onset_set_delay(o, 345); aubio_onset_set_silence(o, -33);
      aubio_onset_set_compression(o, 3);
      aubio_onset_set_threshold(o, (smpl_t).0625),
      aubio_onset_do(o, in, OUT(1));
      length = 1; GET(aubio_onset_get_last(o));
      GET(aubio_onset_get_descriptor(o));
      GET(aubio_onset_get_thresholded_descriptor(o));
      GET(aubio_onset_get_minioi(o)); GET(aubio_onset_get_delay(o));
      GET(aubio_onset_get_silence(o)); GET(aubio_onset_get_compression(o));
      GET(aubio_onset_get_awhitening(o)); GET(aubio_onset_get_threshold(o));
      GET(aubio_onset_get_low_latency(o)), del_aubio_onset)

static uint_t bad_pitch(aubio_pitch_t *o, uint_t i) {
  switch (i) {
  case 0:
    return aubio_pitch_set_unit(o, "nope");
  case 1:
    return aubio_pitch_set_unit(o, NULL);
  case 2:
    return aubio_pitch_set_tolerance(o, (smpl_t)NAN);
  case 3:
    return aubio_pitch_set_silence(o, 1);
  case 4:
    return aubio_pitch_set_silence(o, (smpl_t)NAN);
  default:
    return NO_MORE;
  }
}
#define CHECK_PITCH(method)                                                    \
  static uint_t bad_pitch_##method(aubio_pitch_t *o, uint_t i) {               \
    return bad_pitch(o, i);                                                    \
  }                                                                            \
  CHECK(pitch_##method, aubio_pitch_t,                                         \
        new_aubio_pitch(#method, WIN, HOP, RATE),                              \
        aubio_pitch_set_unit(o, "midi");                                       \
        aubio_pitch_set_tolerance(o, (smpl_t).3);                              \
        aubio_pitch_set_silence(o, -40), aubio_pitch_do(o, in, OUT(1));        \
        length = 1; GET(aubio_pitch_get_confidence(o));                        \
        GET(aubio_pitch_get_tolerance(o));                                     \
        GET(aubio_pitch_get_silence(o)), del_aubio_pitch)
CHECK_PITCH(yin)
CHECK_PITCH(yinfast)
CHECK_PITCH(yinfft)
CHECK_PITCH(pyinfft)
CHECK_PITCH(mcomb)
CHECK_PITCH(specacf)
CHECK_PITCH(fcomb)
CHECK_PITCH(schmitt)

/* the methods themselves */
#define CHECK_TOLERANCE(name)                                                  \
  static uint_t bad_##name(aubio_##name##_t *o, uint_t i) {                    \
    return i ? NO_MORE : aubio_##name##_set_tolerance(o, (smpl_t)NAN);         \
  }                                                                            \
  CHECK(name, aubio_##name##_t, CREATE_##name,                                 \
        aubio_##name##_set_tolerance(o, (smpl_t).3),                           \
        aubio_##name##_do(o, frame, OUT(1));                                   \
        length = 1; GET(aubio_##name##_get_tolerance(o));                      \
        GET(aubio_##name##_get_confidence(o)), del_aubio_##name)
#define CREATE_pitchyin new_aubio_pitchyin(WIN)
#define CREATE_pitchyinfast new_aubio_pitchyinfast(WIN)
#define CREATE_pitchyinfft new_aubio_pitchyinfft(RATE, WIN)
#define CREATE_pitchspecacf new_aubio_pitchspecacf(WIN)
#define CREATE_pitchfcomb new_aubio_pitchfcomb(WIN, HOP)
#define CREATE_pitchschmitt new_aubio_pitchschmitt(WIN)
CHECK_TOLERANCE(pitchyin)
CHECK_TOLERANCE(pitchyinfast)
CHECK_TOLERANCE(pitchyinfft)
CHECK_TOLERANCE(pitchspecacf)
CHECK_TOLERANCE(pitchfcomb)
CHECK_TOLERANCE(pitchschmitt)

static uint_t bad_pitchpyinfft(aubio_pitchpyinfft_t *o, uint_t i) {
  return i ? NO_MORE : aubio_pitchpyinfft_set_lag(o, 1000000);
}
CHECK(pitchpyinfft, aubio_pitchpyinfft_t,
      new_aubio_pitchpyinfft(RATE, WIN, HOP), aubio_pitchpyinfft_set_lag(o, 4),
      aubio_pitchpyinfft_do(o, frame, OUT(1));
      length = 1; GET(aubio_pitchpyinfft_get_confidence(o));
      GET(aubio_pitchpyinfft_get_lag(o)), del_aubio_pitchpyinfft)

static uint_t bad_pitchmcomb(aubio_pitchmcomb_t *o, uint_t i) {
  return i ? NO_MORE : aubio_pitchmcomb_set_samplerate(o, 0);
}
CHECK(pitchmcomb, aubio_pitchmcomb_t, new_aubio_pitchmcomb(WIN, HOP),
      aubio_pitchmcomb_set_samplerate(o, RATE),
      aubio_pitchmcomb_do(o, grain, OUT(1));
      length = 1; GET(aubio_pitchmcomb_get_confidence(o)), del_aubio_pitchmcomb)

static uint_t bad_notes(aubio_notes_t *o, uint_t i) {
  switch (i) {
  case 0:
    return aubio_notes_set_silence(o, 1);
  case 1:
    return aubio_notes_set_silence(o, (smpl_t)NAN);
  case 2:
    return aubio_notes_set_silence(o, -201);
  case 3:
    return aubio_notes_set_minioi_ms(o, -1);
  case 4:
    return aubio_notes_set_release_drop(o, 0);
  default:
    return NO_MORE;
  }
}
CHECK(notes, aubio_notes_t, new_aubio_notes("default", WIN, HOP, RATE),
      aubio_notes_set_silence(o, -40);
      aubio_notes_set_minioi_ms(o, 70);
      aubio_notes_set_release_drop(o, 8), aubio_notes_do(o, in, OUT(3));
      length = 3; GET(aubio_notes_get_silence(o));
      GET(aubio_notes_get_minioi_ms(o));
      GET(aubio_notes_get_release_drop(o)), del_aubio_notes)

static uint_t bad_tempo(aubio_tempo_t *o, uint_t i) {
  switch (i) {
  case 0:
    return aubio_tempo_set_silence(o, (smpl_t)NAN);
  case 1:
    return aubio_tempo_set_threshold(o, (smpl_t)INFINITY);
  case 2:
    return aubio_tempo_set_delay_s(o, (smpl_t)NAN);
  case 3:
    return aubio_tempo_set_delay_ms(o, (smpl_t)1e30);
  case 4:
    return aubio_tempo_set_phase_advance_s(o, 1);
  case 5:
    return aubio_tempo_set_phase_advance_ms(o, -1);
  case 6:
    return aubio_tempo_set_bar_length(o, 1);
  case 7:
    return aubio_tempo_set_bar_length(o, 100);
  case 8:
    return aubio_tempo_set_prior(o, -1, 1);
  case 9:
    return aubio_tempo_set_prior(o, 120, 0);
  case 10:
    return aubio_tempo_set_prior(o, 100000, 1);
  case 11:
    return aubio_tempo_set_fast_response(o, !aubio_tempo_get_fast_response(o));
  case 12:
    return aubio_tempo_set_tatum_signature(o, 0);
  case 13:
    return aubio_tempo_set_tatum_signature(o, 65);
  default:
    return NO_MORE;
  }
}
CHECK(tempo, aubio_tempo_t, new_aubio_tempo("default", WIN, HOP, RATE),
      aubio_tempo_set_silence(o, -50);
      aubio_tempo_set_threshold(o, (smpl_t).25); aubio_tempo_set_delay(o, 77);
      aubio_tempo_set_phase_advance_s(o, (smpl_t).05);
      aubio_tempo_set_bar_length(o, 3); aubio_tempo_set_prior(o, 100, 2);
      aubio_tempo_set_tatum_signature(o, 3), aubio_tempo_do(o, in, OUT(1));
      length = 1; GET(aubio_tempo_was_tatum(o)); GET(aubio_tempo_get_last(o));
      GET(aubio_tempo_get_bpm(o)); GET(aubio_tempo_get_confidence(o));
      GET(aubio_tempo_get_phase(o)); GET(aubio_tempo_get_bar_position(o));
      GET(aubio_tempo_get_bar_confidence(o)); GET(aubio_tempo_get_silence(o));
      GET(aubio_tempo_get_threshold(o)); GET(aubio_tempo_get_delay(o));
      GET(aubio_tempo_get_phase_advance_s(o));
      GET(aubio_tempo_get_bar_length(o)); GET(aubio_tempo_get_prior(o));
      GET(aubio_tempo_get_prior_width(o));
      GET(aubio_tempo_get_fast_response(o)), del_aubio_tempo)

static uint8_t *model; /* of livebeat */
static uint_t bad_livebeat(aubio_livebeat_t *o, uint_t i) {
  switch (i) {
  case 0:
    return aubio_livebeat_set_hold_s(o, (smpl_t)NAN);
  case 1:
    return aubio_livebeat_set_hold_s(o, -1);
  case 2:
    return aubio_livebeat_set_hold_s(o, 11);
  default:
    return NO_MORE;
  }
}
CHECK(livebeat, aubio_livebeat_t,
      new_aubio_livebeat(model, MODEL_SIZE, HOP, RATE),
      aubio_livebeat_set_hold_s(o, 3), aubio_livebeat_do(o, in);
      GET(aubio_livebeat_get_hold_s(o)); GET(aubio_livebeat_get_count(o));
      GET(aubio_livebeat_get_last(o)); GET(aubio_livebeat_get_position(o));
      GET(aubio_livebeat_get_bpm(o)); GET(aubio_livebeat_get_confidence(o));
      GET(aubio_livebeat_get_activation(o)), del_aubio_livebeat)

static aubio_tempo_t *beats; /* only read */
static uint_t bad_sections(aubio_sections_t *o, uint_t i) {
  return i ? NO_MORE : aubio_sections_set_silence(o, 1);
}
CHECK(sections, aubio_sections_t, new_aubio_sections(WIN, HOP, RATE),
      aubio_sections_set_silence(o, -50),
      aubio_sections_do(o, in, beats, OUT(AUBIO_SECTIONS_NOUT));
      length = AUBIO_SECTIONS_NOUT;
      GET(aubio_sections_get_silence(o)), del_aubio_sections)

static uint_t bad_drums(aubio_drums_t *o, uint_t i) {
  switch (i) {
  case 0:
    return aubio_drums_set_threshold(o, 5);
  case 1:
    return aubio_drums_set_threshold(o, (smpl_t)NAN);
  case 2:
    return aubio_drums_set_kick_threshold(o, 2);
  default:
    return NO_MORE;
  }
}
CHECK(drums, aubio_drums_t, new_aubio_drums(WIN, HOP, RATE),
      aubio_drums_set_threshold(o, 2);
      aubio_drums_set_kick_threshold(o, (smpl_t).25),
      aubio_drums_do_kick(o, grain, in, OUT(AUBIO_DRUMS_KICK_NOUT));
      length = AUBIO_DRUMS_KICK_NOUT; GET(aubio_drums_get_threshold(o));
      GET(aubio_drums_get_kick_threshold(o)), del_aubio_drums)

static uint_t bad_notefinder(aubio_notefinder_t *o, uint_t i) {
  const smpl_t nan = (smpl_t)NAN;
  switch (i) {
  case 0:
    return aubio_notefinder_set_frontend(o, "nope");
  case 1:
    return aubio_notefinder_set_frontend(o, NULL);
  case 2:
    return aubio_notefinder_set_range(o, 500, 400);
  case 3:
    return aubio_notefinder_set_range(o, 100, 5000);
  case 4:
    return aubio_notefinder_set_tuning(o, 399);
  case 5:
    return aubio_notefinder_set_threshold(o, nan);
  case 6:
    return aubio_notefinder_set_release(o, nan);
  case 7:
    return aubio_notefinder_set_attack(o, nan);
  case 8:
    return aubio_notefinder_set_smoothing(o, nan);
  case 9:
    return aubio_notefinder_set_blur(o, nan);
  case 10:
    return aubio_notefinder_set_contrast(o, nan);
  case 11:
    return aubio_notefinder_set_exponent(o, nan);
  case 12:
    return aubio_notefinder_set_jump(o, nan);
  case 13:
    return aubio_notefinder_set_silence(o, nan);
  default:
    return NO_MORE;
  }
}
CHECK(notefinder, aubio_notefinder_t, new_aubio_notefinder(WIN, RATE),
      aubio_notefinder_set_range(o, 100, 2000);
      aubio_notefinder_set_tuning(o, 430);
      aubio_notefinder_set_threshold(o, (smpl_t).25),
      aubio_notefinder_do(o, grain, OUT(12));
      length = 12; GET(aubio_notefinder_get_count(o));
      GET(aubio_notefinder_get_fmin(o)); GET(aubio_notefinder_get_fmax(o));
      GET(aubio_notefinder_get_tuning(o));
      GET(aubio_notefinder_get_threshold(o));
      GET(aubio_notefinder_get_release(o)); GET(aubio_notefinder_get_attack(o));
      GET(aubio_notefinder_get_smoothing(o)); GET(aubio_notefinder_get_blur(o));
      GET(aubio_notefinder_get_contrast(o));
      GET(aubio_notefinder_get_exponent(o)); GET(aubio_notefinder_get_jump(o));
      GET(aubio_notefinder_get_silence(o)), del_aubio_notefinder)

static uint_t bad_chroma(aubio_chroma_t *o, uint_t i) {
  switch (i) {
  case 0:
    return aubio_chroma_set_range(o, 500, 400);
  case 1:
    return aubio_chroma_set_range(o, 100, RATE);
  case 2:
    return aubio_chroma_set_tuning(o, 481);
  default:
    return NO_MORE;
  }
}
CHECK(chroma, aubio_chroma_t, new_aubio_chroma(WIN, RATE),
      aubio_chroma_set_range(o, 100, 2000);
      aubio_chroma_set_tuning(o, 430), aubio_chroma_do(o, grain, OUT(12));
      length = 12; GET(aubio_chroma_get_fmin(o)); GET(aubio_chroma_get_fmax(o));
      GET(aubio_chroma_get_tuning(o)), del_aubio_chroma)

static uint_t bad_pcen(aubio_pcen_t *o, uint_t i) {
  switch (i) {
  case 0:
    return aubio_pcen_set_time_constant(o, 0);
  case 1:
    return aubio_pcen_set_smoothing(o, 2);
  case 2:
    return aubio_pcen_set_gain(o, -1);
  case 3:
    return aubio_pcen_set_bias(o, -1);
  case 4:
    return aubio_pcen_set_power(o, -1);
  case 5:
    return aubio_pcen_set_eps(o, 0);
  default:
    return NO_MORE;
  }
}
CHECK(pcen, aubio_pcen_t, new_aubio_pcen(HOP, HOP, RATE),
      aubio_pcen_set_time_constant(o, 1);
      aubio_pcen_set_gain(o, (smpl_t).5); aubio_pcen_set_bias(o, 3);
      aubio_pcen_set_power(o, (smpl_t).25), aubio_pcen_do(o, in, OUT(HOP));
      length = HOP; GET(aubio_pcen_get_time_constant(o));
      GET(aubio_pcen_get_smoothing(o)); GET(aubio_pcen_get_gain(o));
      GET(aubio_pcen_get_bias(o)); GET(aubio_pcen_get_power(o));
      GET(aubio_pcen_get_eps(o)), del_aubio_pcen)

static uint_t bad_whitening(aubio_spectral_whitening_t *o, uint_t i) {
  switch (i) {
  case 0:
    return aubio_spectral_whitening_set_relax_time(o, -1);
  case 1:
    return aubio_spectral_whitening_set_floor(o, 0);
  default:
    return NO_MORE;
  }
}
CHECK(whitening, aubio_spectral_whitening_t,
      new_aubio_spectral_whitening(WIN, HOP, RATE),
      aubio_spectral_whitening_set_relax_time(o, 10);
      aubio_spectral_whitening_set_floor(o, (smpl_t).5),
      cvec_copy(grain, SPECTRUM);
      aubio_spectral_whitening_do(o, SPECTRUM); length = WIN + 2;
      GET(aubio_spectral_whitening_get_relax_time(o));
      GET(aubio_spectral_whitening_get_floor(o)), del_aubio_spectral_whitening)

static uint_t bad_filterbank(aubio_filterbank_t *o, uint_t i) {
  const fmat_t small = {1, 1, NULL};
  smpl_t unsorted_data[] = {100, 300, 200}, negative_data[] = {-1, 100, 200};
  const fvec_t unsorted = {3, unsorted_data}, negative = {3, negative_data};
  switch (i) {
  case 0:
    return aubio_filterbank_set_norm(o, 2);
  case 1:
    return aubio_filterbank_set_coeffs(o, &small);
  case 2:
    return aubio_filterbank_set_triangle_bands(o, &unsorted, RATE);
  case 3:
    return aubio_filterbank_set_triangle_bands(o, &negative, RATE);
  case 4:
    return aubio_filterbank_set_mel_coeffs(o, RATE, 500, 400);
  case 5:
    return aubio_filterbank_set_mel_coeffs_htk(o, RATE, -1, 400);
  case 6:
    return aubio_filterbank_set_mel_coeffs_slaney(o, 0);
  default:
    return NO_MORE;
  }
}
CHECK(filterbank, aubio_filterbank_t, new_aubio_filterbank(40, WIN),
      aubio_filterbank_set_norm(o, 0);
      aubio_filterbank_set_power(o, 2);
      aubio_filterbank_set_mel_coeffs(o, RATE, 100, 5000),
      aubio_filterbank_do(o, grain, OUT(40));
      length = 40; GET(aubio_filterbank_get_norm(o));
      GET(aubio_filterbank_get_power(o)), del_aubio_filterbank)

static uint_t bad_mfcc(aubio_mfcc_t *o, uint_t i) {
  switch (i) {
  case 0:
    return aubio_mfcc_set_mel_coeffs(o, 500, 400);
  case 1:
    return aubio_mfcc_set_mel_coeffs_htk(o, -1, 400);
  case 2:
    return aubio_mfcc_set_power(o, (smpl_t)NAN);
  case 3:
    return aubio_mfcc_set_power(o, (smpl_t)-INFINITY);
  case 4:
    return aubio_mfcc_set_scale(o, (smpl_t)NAN);
  case 5:
    return aubio_mfcc_set_scale(o, (smpl_t)INFINITY);
  default:
    return NO_MORE;
  }
}
CHECK(mfcc, aubio_mfcc_t, new_aubio_mfcc(WIN, 40, 13, RATE),
      aubio_mfcc_set_mel_coeffs(o, 100, 5000);
      aubio_mfcc_set_power(o, 2);
      aubio_mfcc_set_scale(o, (smpl_t).5), aubio_mfcc_do(o, grain, OUT(13));
      length = 13; GET(aubio_mfcc_get_power(o));
      GET(aubio_mfcc_get_scale(o)), del_aubio_mfcc)

static uint_t bad_tss(aubio_tss_t *o, uint_t i) {
  switch (i) {
  case 0:
    return aubio_tss_set_threshold(o, (smpl_t)NAN);
  case 1:
    return aubio_tss_set_threshold(o, (smpl_t)INFINITY);
  case 2:
    return aubio_tss_set_alpha(o, (smpl_t)NAN);
  case 3:
    return aubio_tss_set_alpha(o, (smpl_t)INFINITY);
  case 4:
    return aubio_tss_set_beta(o, (smpl_t)NAN);
  case 5:
    return aubio_tss_set_beta(o, (smpl_t)-INFINITY);
  default:
    return NO_MORE;
  }
}
CHECK(tss, aubio_tss_t, new_aubio_tss(WIN, HOP),
      aubio_tss_set_threshold(o, (smpl_t).03);
      aubio_tss_set_alpha(o, 4);
      aubio_tss_set_beta(o, 2),
      aubio_tss_do(o, grain, SPECTRUM, second_spectrum(out));
      length = 2 * (WIN + 2); GET(aubio_tss_get_threshold(o));
      GET(aubio_tss_get_alpha(o)); GET(aubio_tss_get_beta(o)), del_aubio_tss)

static uint_t bad_pvoc(aubio_pvoc_t *o, uint_t i) {
  switch (i) {
  case 0:
    return aubio_pvoc_set_window(o, "nope");
  case 1:
    return aubio_pvoc_set_window(o, NULL);
  default:
    return NO_MORE;
  }
}
CHECK(pvoc, aubio_pvoc_t, new_aubio_pvoc(WIN, HOP),
      aubio_pvoc_set_window(o, "hamming"), aubio_pvoc_do(o, in, SPECTRUM);
      aubio_pvoc_rdo(o, SPECTRUM, rest(out)), del_aubio_pvoc)

static uint_t bad_specdesc(aubio_specdesc_t *o, uint_t i) {
  return i ? NO_MORE : aubio_specdesc_set_samplerate(o, 0);
}
CHECK(specdesc, aubio_specdesc_t, new_aubio_specdesc("superflux", WIN),
      aubio_specdesc_set_samplerate(o, 22050),
      aubio_specdesc_do(o, grain, OUT(1));
      length = 1; GET(aubio_specdesc_get_samplerate(o)), del_aubio_specdesc)

static uint_t bad_filter(aubio_filter_t *o, uint_t i) {
  const lsmp_t num[5] = {1, 0, 0, 0, 0}, den[5] = {0, 0, 0, 0, 0};
  switch (i) {
  case 0:
    return aubio_filter_set_biquad(o, 1, 1, 1, 1, 1);
  case 1:
    return aubio_filter_set_a_weighting(o, 48000);
  case 2:
    return aubio_filter_set_c_weighting(o, 0);
  case 3:
    return aubio_filter_set_analog(o, num, den, 4);
  case 4:
    return aubio_filter_set_analog(o, num, den, 3);
  default:
    return NO_MORE;
  }
}
CHECK(filter, aubio_filter_t, new_aubio_filter_c_weighting(RATE), (void)o,
      aubio_filter_do_outplace(o, in, OUT(HOP));
      length = HOP; GET(aubio_filter_get_samplerate(o)), del_aubio_filter)

static uint_t bad_peakpicker(aubio_peakpicker_t *o, uint_t i) {
  switch (i) {
  case 0:
    return aubio_peakpicker_set_low_latency(o, 1, 5, 4, (smpl_t).5);
  case 1:
    return aubio_peakpicker_set_low_latency(o, 1, 2, 4, 0);
  default:
    return NO_MORE;
  }
}
CHECK(peakpicker, aubio_peakpicker_t, new_aubio_peakpicker(),
      aubio_peakpicker_set_low_latency(o, 1, 2, 8, (smpl_t).9);
      aubio_peakpicker_set_threshold(o, (smpl_t).25),
      aubio_peakpicker_do(o, first(in), OUT(1));
      length = 1; GET(aubio_peakpicker_get_thresholded_input(o)->data[0]);
      GET(aubio_peakpicker_get_low_latency(o)), del_aubio_peakpicker)

static uint_t bad_parameter(aubio_parameter_t *o, uint_t i) {
  return i ? NO_MORE : aubio_parameter_set_steps(o, 0);
}
CHECK(parameter, aubio_parameter_t, new_aubio_parameter(0, 1, 100),
      aubio_parameter_set_target_value(o, 1),
      GET(aubio_parameter_get_next_value(o));
      GET(aubio_parameter_get_steps(o)), del_aubio_parameter)

int main(void) {
  uint_t failed = 0;
  in = new_fvec(HOP);
  frame = new_fvec(WIN);
  grain = new_cvec(WIN);
  beats = new_aubio_tempo("default", WIN, HOP, RATE);
  model = make_livebeat_model();
  if (!in || !frame || !grain || !beats || !model)
    return 1;
  failed += check_onset();
  failed += check_pitch_yin();
  failed += check_pitch_yinfast();
  failed += check_pitch_yinfft();
  failed += check_pitch_pyinfft();
  failed += check_pitch_mcomb();
  failed += check_pitch_specacf();
  failed += check_pitch_fcomb();
  failed += check_pitch_schmitt();
  failed += check_pitchyin();
  failed += check_pitchyinfast();
  failed += check_pitchyinfft();
  failed += check_pitchmcomb();
  failed += check_pitchspecacf();
  failed += check_pitchfcomb();
  failed += check_pitchschmitt();
  failed += check_pitchpyinfft();
  failed += check_notes();
  failed += check_tempo();
  failed += check_livebeat();
  failed += check_sections();
  failed += check_drums();
  failed += check_notefinder();
  failed += check_chroma();
  failed += check_pcen();
  failed += check_whitening();
  failed += check_filterbank();
  failed += check_mfcc();
  failed += check_tss();
  failed += check_pvoc();
  failed += check_specdesc();
  failed += check_filter();
  failed += check_peakpicker();
  failed += check_parameter();
  free(model);
  del_aubio_tempo(beats);
  del_cvec(grain);
  del_fvec(frame);
  del_fvec(in);
  return failed != 0;
}
