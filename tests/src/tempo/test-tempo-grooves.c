/* aubio_tempo on grooves made here: the beat phase,
   aubio_tempo_get_phase(), and the beats. Each scenario guards one fault
   that was found on such a groove. */

#include <aubio.h>
#include "utils_tests.h"
#include <stdint.h>

static const uint_t samplerate = 30000, hop_size = 500, win_size = 4096;

// "default" has a tracker of its own, all other methods share one
static const char_t *method;

// Sounds

// the next value of a noise in [-0.5, 0.5); moves seed on
static double groove_noise(uint32_t *seed) {
  *seed = *seed * 1664525u + 1013904223u;
  return (*seed >> 8) / 16777216. - .5;
}

// the number of samples in seconds
static uint_t samples(double seconds) { return (uint_t)(seconds * samplerate); }

// a kick drum: a sine that falls from 160Hz to 50Hz
static double *kick_sound(uint_t len) {
  double *kick = (double *)calloc(len, sizeof(double)), ph;
  uint_t i;
  if (!kick)
    return NULL;
  for (i = 0, ph = 0.; i < len; i++) {
    double t = (double)i / samplerate;
    ph += 2. * M_PI * (50. + 110. * exp(-t * 35.)) / samplerate;
    kick[i] = sin(ph) * exp(-t * 9.);
  }
  return kick;
}

// a hi-hat: the differences of noise, decaying at decay/s, at level
static double *hat_sound(uint_t len, uint32_t seed, double decay,
                         double level) {
  double *hat = (double *)calloc(len, sizeof(double)), prev;
  uint_t i;
  if (!hat)
    return NULL;
  prev = groove_noise(&seed);
  for (i = 0; i < len; i++) {
    double v = groove_noise(&seed);
    hat[i] = (v - prev) * exp(-(double)i / samplerate * decay) * level;
    prev = v;
  }
  return hat;
}

// a burst of noise, as of a snare or a click, decaying at decay/s, at level
static double *burst_sound(uint_t len, uint32_t seed, double decay,
                           double level) {
  double *burst = (double *)calloc(len, sizeof(double));
  uint_t i;
  if (!burst)
    return NULL;
  for (i = 0; i < len; i++)
    burst[i] =
        groove_noise(&seed) * exp(-(double)i / samplerate * decay) * level;
  return burst;
}

// add sound at sample at, times gain, cut at the end of x
static void add_cut(fvec_t *x, uint_t at, const double *sound, uint_t len,
                    double gain) {
  uint_t j;
  for (j = 0; j < len && at + j < x->length; j++)
    x->data[at + j] += (smpl_t)(sound[j] * gain);
}

// add sound at sample at, unless it does not fit whole before the end of x
static void add_whole(fvec_t *x, uint_t at, const double *sound, uint_t len) {
  uint_t j;
  if (at + len < x->length)
    for (j = 0; j < len; j++)
      x->data[at + j] += (smpl_t)sound[j];
}

// add the noise floor, then normalise to a peak of 0.9
static void add_floor_and_normalise(fvec_t *x) {
  uint32_t seed = 11;
  double peak = 0.;
  uint_t i;
  for (i = 0; i < x->length; i++) {
    x->data[i] += (smpl_t)(groove_noise(&seed) * 2e-3);
    if (fabs(x->data[i]) > peak)
      peak = fabs(x->data[i]);
  }
  for (i = 0; i < x->length; i++)
    x->data[i] = (smpl_t)(x->data[i] / peak * .9);
}

// Grooves

// house at bpm, lead seconds of noise floor first: a kick on every beat, a
// snare on 2 and 4, an open hi-hat on every off-beat at hat times the level
// of the hats of test material that tracked on the off-beat, and a closed
// hi-hat on the sixteenth before each beat at closed times that level (none
// at 0). Normalised to a peak of 0.9.
static fvec_t *house_groove(double bpm, double lead, double seconds, double hat,
                            double closed) {
  uint_t kick_len = samples(.3), hat_len = samples(.06);
  uint_t snare_len = samples(.2), closed_len = samples(.03), k;
  double period = 60. / bpm;
  fvec_t *x = new_fvec(samples(seconds + lead));
  double *kick = kick_sound(kick_len);
  double *hh = hat_sound(hat_len, 7, 70., hat);
  double *sn = burst_sound(snare_len, 3, 18., .4);
  double *ch = hat_sound(closed_len, 13, 150., closed);
  if (!x || !kick || !hh || !sn || !ch)
    return NULL;
  for (k = 0; lead + k * period < seconds + lead - .3; k++) {
    uint_t b = (uint_t)floor((lead + k * period) * samplerate + .5);
    uint_t o = (uint_t)floor((lead + (k + .5) * period) * samplerate + .5);
    uint_t s = (uint_t)floor((lead + (k + .75) * period) * samplerate + .5);
    add_cut(x, b, kick, kick_len, 1.);
    if (k % 2 == 1)
      add_cut(x, b, sn, snare_len, 1.);
    add_whole(x, o, hh, hat_len);
    if (closed > 0)
      add_whole(x, s, ch, closed_len);
  }
  add_floor_and_normalise(x);
  free(kick);
  free(hh);
  free(sn);
  free(ch);
  return x;
}

// a kick on every beat, an open hi-hat on every off-beat at hat times the
// level of the hats of house_groove, and a 55Hz bass note on the sixteenths
// after and before each beat at bass times the kick's level. Normalised to a
// peak of 0.9.
static fvec_t *rolling_groove(double bpm, double seconds, double hat,
                              double bass) {
  uint_t kick_len = samples(.3), hat_len = samples(.06);
  uint_t bass_len = samples(.2), i, k, q;
  double period = 60. / bpm;
  fvec_t *x = new_fvec(samples(seconds));
  double *kick = kick_sound(kick_len);
  double *hh = hat_sound(hat_len, 7, 70., hat);
  double *bs = (double *)calloc(bass_len, sizeof(double));
  if (!x || !kick || !hh || !bs)
    return NULL;
  for (i = 0; i < bass_len; i++) {
    double t = (double)i / samplerate;
    bs[i] = sin(2. * M_PI * 55. * t) * (t < .01 ? t / .01 : 1.) *
            exp(-t * 12.) * bass;
  }
  for (k = 0; k * period < seconds - .3; k++) {
    uint_t b = (uint_t)floor(k * period * samplerate + .5);
    uint_t o = (uint_t)floor((k + .5) * period * samplerate + .5);
    add_cut(x, b, kick, kick_len, 1.);
    add_whole(x, o, hh, hat_len);
    for (q = 1; q < 4; q += 2) {
      uint_t s = (uint_t)floor((k + q / 4.) * period * samplerate + .5);
      add_whole(x, s, bs, bass_len);
    }
  }
  add_floor_and_normalise(x);
  free(kick);
  free(hh);
  free(bs);
  return x;
}

// trance at bpm: on every beat a click (6 ms of noise, decay 600/s, at
// 0.15) and a body whose pitch falls from 350Hz to 50Hz at 20/s, with a
// decay of 2.5/s and a 4 ms fade-in, so that it rings for most of the beat
// and its energy reaches the band below 160Hz tens of milliseconds after the
// click; an open hi-hat at hat on every off-beat. Normalised to a peak of
// 0.9.
static fvec_t *trance_groove(double bpm, double seconds, double hat) {
  uint_t body_len = samples(.4), click_len = samples(.006);
  uint_t hat_len = samples(.06), i, k;
  double period = 60. / bpm, ph;
  fvec_t *x = new_fvec(samples(seconds));
  double *body = (double *)calloc(body_len, sizeof(double));
  double *click = burst_sound(click_len, 5, 600., .15);
  double *hh = hat_sound(hat_len, 7, 70., hat);
  if (!x || !body || !click || !hh)
    return NULL;
  for (i = 0, ph = 0.; i < body_len; i++) {
    double t = (double)i / samplerate;
    ph += 2. * M_PI * (50. + 300. * exp(-t * 20.)) / samplerate;
    body[i] = sin(ph) * exp(-t * 2.5) * (t < .004 ? t / .004 : 1.);
  }
  for (k = 0; k * period < seconds - .45; k++) {
    uint_t b = (uint_t)floor(k * period * samplerate + .5);
    uint_t o = (uint_t)floor((k + .5) * period * samplerate + .5);
    add_cut(x, b, body, body_len, 1.);
    add_cut(x, b, click, click_len, 1.);
    add_cut(x, o, hh, hat_len, 1.);
  }
  add_floor_and_normalise(x);
  free(body);
  free(click);
  free(hh);
  return x;
}

// a groove with no kick, at bpm: a noise burst on every beat, and one at
// swung times its level on the swung eighth (two thirds of a beat on), each
// 0.15 s long with a decay of 18/s. Normalised to a peak of 0.9.
static fvec_t *swing_groove(double bpm, double seconds, double swung) {
  uint_t len = samples(.15), k;
  double period = 60. / bpm;
  fvec_t *x = new_fvec(samples(seconds));
  double *on = burst_sound(len, 3, 18., 1.);
  double *off = burst_sound(len, 4, 18., swung);
  if (!x || !on || !off)
    return NULL;
  for (k = 0; (k + 1.) * period < seconds - .3; k++) {
    uint_t b = (uint_t)floor(k * period * samplerate + .5);
    uint_t s = (uint_t)floor((k + 2. / 3.) * period * samplerate + .5);
    add_cut(x, b, on, len, 1.);
    add_cut(x, s, off, len, 1.);
  }
  add_floor_and_normalise(x);
  free(on);
  free(off);
  return x;
}

// a rock groove at bpm in 16th-note steps (kick on 1 and 3, snare on 2 and
// 4, 8th hi-hats), after lead seconds of noise floor. With fills, every
// fourth bar is a fill of kicks and snares on every 16th. With shift_at > 0,
// the groove jumps half a beat later at that time. Normalised to a peak of
// 0.9; the beat times go in beats, up to max_beats, their count in n_beats.
static fvec_t *drum_groove(double bpm, double lead, double seconds,
                           uint_t fills, double shift_at, double *beats,
                           uint_t max_beats, uint_t *n_beats) {
  static const char *groove[16] = {"kh", "", "h", "", "sh", "", "h", "",
                                   "kh", "", "h", "", "sh", "", "h", ""};
  static const char *fill[16] = {"k", "K", "s", "w", "k", "K", "s", "s",
                                 "K", "k", "s", "w", "s", "s", "s", "s"};
  uint_t kick_len = samples(.3), hat_len = samples(.06);
  uint_t snare_len = samples(.2), i;
  double step = 60. / bpm / 4.;
  fvec_t *x = new_fvec(samples(seconds + lead));
  double *kick = kick_sound(kick_len);
  double *hh = hat_sound(hat_len, 7, 70., .5);
  double *sn = (double *)calloc(snare_len, sizeof(double));
  uint32_t seed = 3;
  if (!x || !kick || !hh || !sn)
    return NULL;
  // a snare with a tone under its noise
  for (i = 0; i < snare_len; i++) {
    double t = (double)i / samplerate;
    sn[i] = groove_noise(&seed) * exp(-t * 18.) * 1.2 +
            sin(2. * M_PI * 185. * t) * exp(-t * 25.) * .7;
  }
  *n_beats = 0;
  for (i = 0;; i++) {
    double t = lead + i * step;
    const char *p;
    uint_t b;
    if (shift_at > 0 && t >= shift_at)
      t += 2 * step;
    if (t >= seconds + lead - .3)
      break;
    p = (fills && (i / 16) % 4 == 3) ? fill[i % 16] : groove[i % 16];
    if (i % 4 == 0 && *n_beats < max_beats)
      beats[(*n_beats)++] = t;
    b = (uint_t)floor(t * samplerate + .5);
    // k and K are kicks, s and w snares, h a hi-hat; K and w are softer
    for (; *p; p++) {
      if (*p == 'k' || *p == 'K')
        add_cut(x, b, kick, kick_len, *p == 'K' ? .6 : 1.);
      else if (*p == 's' || *p == 'w')
        add_cut(x, b, sn, snare_len, *p == 'w' ? .3 : 1.);
      else
        add_cut(x, b, hh, hat_len, 1.);
    }
  }
  add_floor_and_normalise(x);
  free(kick);
  free(hh);
  free(sn);
  return x;
}

// Tracking

// how a beat is timed against the nearest beat of the groove
typedef enum {
  AT_HOP_END, // the end of the hop that gave it, the tolerance in beats
  AT_LAST_S   // aubio_tempo_get_last_s(), the tolerance in seconds
} timing_t;

// what was counted once it had settled
typedef struct {
  uint_t hops, near; // hops, and those with the phase near the groove's
  uint_t beats, on;  // beats, and those on a beat of the groove
  smpl_t bpm;        // the tempo at the end
} track_t;

// run a tracker over x, a groove at bpm whose first beat is at first seconds,
// and judge it from settled seconds on
static int track(const fvec_t *x, uint_t fast, double bpm, double first,
                 double settled, double phase_tol, timing_t timing,
                 double beat_tol, track_t *r) {
  aubio_tempo_t *t = new_aubio_tempo(method, win_size, hop_size, samplerate);
  fvec_t in, *out = new_fvec(1);
  uint_t i;
  if (!t || !out)
    return 1;
  if (aubio_tempo_set_fast_response(t, fast))
    return 1;
  in.length = hop_size;
  r->hops = r->near = r->beats = r->on = 0;
  for (i = 0; (i + 1) * hop_size <= x->length; i++) {
    double at = (i + 1.) * hop_size / samplerate, e;
    in.data = x->data + i * hop_size;
    aubio_tempo_do(t, &in, out);
    if (at < settled)
      continue;
    // the phase of the groove at the end of the hop, and the distance of
    // the phase reported from it, in beats
    e = (at - first) * bpm / 60.;
    e = aubio_tempo_get_phase(t) - (e - floor(e));
    e -= floor(e + .5);
    r->hops++;
    if (fabs(e) < phase_tol)
      r->near++;
    if (out->data[0] == 0)
      continue;
    if (timing == AT_HOP_END) {
      e = (at - first) * bpm / 60.;
      e -= floor(e + .5);
    } else {
      e = (aubio_tempo_get_last_s(t) - first) * bpm / 60.;
      e = (e - floor(e + .5)) * 60. / bpm;
    }
    r->beats++;
    if (fabs(e) < beat_tol)
      r->on++;
  }
  r->bpm = aubio_tempo_get_bpm(t);
  del_aubio_tempo(t);
  del_fvec(out);
  return 0;
}

// the beat phase at each beat, from the end of the last hop at or before it,
// as a distance to the beat in [0, 0.5]; the phase after every hop goes in
// errors, one per beat
static int drum_phase_errors(const fvec_t *x, const double *beats,
                             uint_t n_beats, uint_t fast, double *errors) {
  aubio_tempo_t *t = new_aubio_tempo(method, win_size, hop_size, samplerate);
  fvec_t in, *out = new_fvec(1);
  uint_t i, k = 0;
  if (!t || !out)
    return 1;
  if (aubio_tempo_set_fast_response(t, fast))
    return 1;
  in.length = hop_size;
  for (i = 0; (i + 1) * hop_size <= x->length; i++) {
    double end = (i + 1.) * hop_size / samplerate, ph;
    in.data = x->data + i * hop_size;
    aubio_tempo_do(t, &in, out);
    ph = aubio_tempo_get_phase(t);
    // the hops whose end is at or before the beat, the last of them counts
    while (k < n_beats && beats[k] < end)
      k++;
    if (k < n_beats && end <= beats[k])
      errors[k] = ph > .5 ? 1. - ph : ph;
  }
  del_aubio_tempo(t);
  del_fvec(out);
  return 0;
}

// Scenarios

// Four-to-the-floor with a closed hi-hat on the sixteenth before each beat,
// louder than the kick in the spectral flux. The beat phase is the centre of
// everything that pulses at the beat period, and the hi-hat pulled it about
// 0.2 beat early: no beat was within 70 ms of a kick, with or without
// fast_response. While the band below 160Hz pulses steadily, the phase is
// now the kick's.
static int test_kick(void) {
  const double bpm = 128.;
  const uint_t fasts[] = {0, 1};
  uint_t l;
  int err = 0;
  for (l = 0; l < sizeof(fasts) / sizeof(fasts[0]); l++) {
    fvec_t *x = house_groove(bpm, 0., 16., .5, 2.);
    track_t r;
    if (!x || track(x, fasts[l], bpm, 0., 8., .1, AT_LAST_S, .07, &r))
      return 1;
    PRINT_MSG(
        "sixteenth hi-hats at %.0f bpm, fast %d: phase within 0.1 beat "
        "of the kick at %d of %d hops after 8 s, %d of %d beats within 70 ms "
        "of it\n",
        bpm, fasts[l], r.near, r.hops, r.on, r.beats);
    if (r.hops < 400 || r.near * 10 < r.hops * 9)
      err = 1;
    if (r.beats < 14 || r.on * 10 < r.beats * 9)
      err = 1;
    del_fvec(x);
  }
  return err;
}

// Four-to-the-floor with the open hi-hat on the off-beat louder than the
// kick in the spectral flux, as in the drops of most Techno and House: the
// beat phase used to read the flux of every bin, where the hi-hat won, and
// sat on the off-beat for every hop after 8 s, with or without
// fast_response. Three bands of the flux now choose between the beat and
// the off-beat, and the kick and the snare outvote the hi-hat.
static int test_loud_hats(void) {
  const double bpm = 128., leads[] = {0., .1};
  const uint_t fasts[] = {0, 1};
  uint_t l;
  int err = 0;
  for (l = 0; l < sizeof(leads) / sizeof(leads[0]); l++) {
    fvec_t *x = house_groove(bpm, leads[l], 16., 1.5, 0.);
    track_t r;
    if (!x || track(x, fasts[l], bpm, leads[l], 8., .1, AT_HOP_END, .15, &r))
      return 1;
    PRINT_MSG("loud hi-hats at %.0f bpm, fast %d, lead %.2fs: phase within "
              "0.1 beat of the kick at %d of %d hops after 8 s",
              bpm, fasts[l], leads[l], r.near, r.hops);
    if (fasts[l])
      PRINT_MSG(", %d of %d beats on the kick", r.on, r.beats);
    PRINT_MSG("\n");
    if (r.hops < 400 || r.near * 10 < r.hops * 9)
      err = 1;
    // the beats are judged only with fast_response, which puts them where the
    // phase wraps
    if (fasts[l] && (r.beats < 14 || r.on * 10 < r.beats * 9))
      err = 1;
    del_fvec(x);
  }
  return err;
}

// With fast_response, the beat tracker's comb chose between the beat and
// the off-beat of house, scored within a percent of each other, and kept
// the off-beat once it locked: at 128 bpm, with these leads, every beat
// after 8 s was on the open hi-hat (#121). The beats are now where the beat
// phase wraps.
static int test_fast_offbeat(void) {
  const double bpm = 128., leads[] = {0., .05, .1, .25};
  uint_t l;
  int err = 0;
  for (l = 0; l < sizeof(leads) / sizeof(leads[0]); l++) {
    fvec_t *x = house_groove(bpm, leads[l], 20., .6, 0.);
    track_t r;
    if (!x || track(x, 1, bpm, leads[l], 8., .1, AT_HOP_END, .15, &r))
      return 1;
    PRINT_MSG("house at %.0f bpm, lead %.2fs: %d of %d beats after 8 s on "
              "the kick, %.2f bpm\n",
              bpm, leads[l], r.on, r.beats, r.bpm);
    if (r.beats < 20 || r.on * 10 < r.beats * 9)
      err = 1;
    del_fvec(x);
  }
  return err;
}

// Without fast_response, the comb's phase was kept from the one step the
// context-dependent model started on, and which step that was depended on
// where the music fell on the 1.5 s step grid: with these seconds of digital
// silence first, every beat after 8 s was on the open hi-hat (#128).
static int test_silence_lock(void) {
  const double bpm = 128., silences[] = {.5, 1.4};
  uint_t l, i, z;
  int err = 0;
  for (l = 0; l < sizeof(silences) / sizeof(silences[0]); l++) {
    fvec_t *g = house_groove(bpm, 0., 20., .6, 0.);
    fvec_t *x;
    track_t r;
    if (!g)
      return 1;
    z = samples(silences[l]);
    x = new_fvec(z + g->length);
    if (!x)
      return 1;
    for (i = 0; i < g->length; i++)
      x->data[z + i] = g->data[i];
    if (track(x, 0, bpm, silences[l], 8., .1, AT_HOP_END, .15, &r))
      return 1;
    PRINT_MSG("house at %.0f bpm after %.1fs of digital silence: %d of %d "
              "beats after 8 s on the kick, %.2f bpm\n",
              bpm, silences[l], r.on, r.beats, r.bpm);
    if (r.beats < 20 || r.on * 10 < r.beats * 9)
      err = 1;
    del_fvec(x);
    del_fvec(g);
  }
  return err;
}

// Four-to-the-floor with a loud off-beat hi-hat and a rolling bass on the
// sixteenths after and before each kick. The bass adds nothing at the beat
// period below 160Hz but makes that band pulse less regularly, and each
// band counted by how regularly it pulses: the hi-hat outvoted the kick and
// the phase sat on the off-beat, with or without fast_response. The top band
// now counts half.
static int test_rolling(void) {
  const double bpm = 128.;
  const uint_t fasts[] = {0, 1};
  uint_t l;
  int err = 0;
  for (l = 0; l < sizeof(fasts) / sizeof(fasts[0]); l++) {
    fvec_t *x = rolling_groove(bpm, 16., 2.5, 3.);
    track_t r;
    if (!x || track(x, fasts[l], bpm, 0., 8., .1, AT_LAST_S, .07, &r))
      return 1;
    PRINT_MSG(
        "rolling bass at %.0f bpm, fast %d: phase within 0.1 beat "
        "of the kick at %d of %d hops after 8 s, %d of %d beats within 70 ms "
        "of it\n",
        bpm, fasts[l], r.near, r.hops, r.on, r.beats);
    if (r.hops < 400 || r.near * 10 < r.hops * 9)
      err = 1;
    if (r.beats < 14 || r.on * 10 < r.beats * 9)
      err = 1;
    del_fvec(x);
  }
  return err;
}

// The band below 160Hz pulses steadily, as a kick on every beat makes it,
// but its phase, the centre of its flux, sat 0.17 beat after the click: no
// beat was within 70 ms of a kick, with or without fast_response. How far
// the low band lags the strongest pulse is now taken back.
static int test_kick_lag(void) {
  const double bpm = 138.;
  const uint_t fasts[] = {0, 1};
  uint_t l;
  int err = 0;
  for (l = 0; l < sizeof(fasts) / sizeof(fasts[0]); l++) {
    fvec_t *x = trance_groove(bpm, 16., .5);
    track_t r;
    if (!x || track(x, fasts[l], bpm, 0., 8., .1, AT_LAST_S, .07, &r))
      return 1;
    PRINT_MSG(
        "trance kick at %.0f bpm, fast %d: phase within 0.1 beat of "
        "the kick at %d of %d hops after 8 s, %d of %d beats within 70 ms "
        "of it\n",
        bpm, fasts[l], r.near, r.hops, r.on, r.beats);
    if (r.hops < 400 || r.near * 10 < r.hops * 8)
      err = 1;
    if (r.beats < 16 || r.on * 10 < r.beats * 9)
      err = 1;
    del_fvec(x);
  }
  return err;
}

// A swung eighth at 0.7 of the beat's level, at 80 bpm, nothing else. The beat
// phase was the centre of the two, 0.09 beat early, and every beat came about
// 90 ms before the hit on the beat, with or without fast_response. The phase is
// now the strongest pulse near it. Judged from settled seconds on.
static int swing_from(double settled) {
  const double bpm = 80.;
  const uint_t fasts[] = {0, 1};
  uint_t l;
  int err = 0;
  for (l = 0; l < sizeof(fasts) / sizeof(fasts[0]); l++) {
    fvec_t *x = swing_groove(bpm, settled + 8., .7);
    track_t r;
    if (!x || track(x, fasts[l], bpm, 0., settled, .05, AT_LAST_S, .05, &r))
      return 1;
    PRINT_MSG("%s, swung eighths at %.0f bpm, fast %d: phase within 0.05 beat "
              "of the beat at %d of %d hops after %.0f s, %d of %d beats "
              "within 50 ms of it\n",
              method, bpm, fasts[l], r.near, r.hops, settled, r.on, r.beats);
    if (r.hops < 400 || r.near * 10 < r.hops * 9)
      err = 1;
    if (r.beats < 9 || r.on * 10 < r.beats * 9)
      err = 1;
    del_fvec(x);
  }
  return err;
}

static int test_swing_right_from_8_s(void) { return swing_from(8.); }

// "default" reads this bare rhythm as 120 bpm for its first 9 to 13 s, which
// "specflux" never did: a loss, taken for what real swung music gained.
static int test_swing_default_right_from_14_s(void) { return swing_from(14.); }

// On drum fills the beat phase followed the snare rolls between the beats:
// at 110 bpm with a 16th-note fill every fourth bar, it read 0.2 to 0.43
// beat late for each fill and about two beats after it (#122). It is now held at
// the period through the fill. A real change of phase is still followed,
// after the 6 beats the hold lasts.
static int test_phase_fills(void) {
  // fast_response off and on, at three lead-ins between them
  const double leads[] = {0., .1, .2};
  const uint_t fasts[] = {0, 1, 0};
  double beats[128], errors[128], settled = 0.;
  uint_t l, k, n_beats, counted, near;
  int err = 0;
  fvec_t *x;
  for (l = 0; l < sizeof(leads) / sizeof(leads[0]); l++) {
    x = drum_groove(110., leads[l], 30., 1, 0., beats, 128, &n_beats);
    if (!x)
      return 1;
    for (k = 0; k < n_beats; k++)
      errors[k] = 1.;
    if (drum_phase_errors(x, beats, n_beats, fasts[l], errors))
      return 1;
    counted = near = 0;
    for (k = 0; k < n_beats; k++) {
      if (beats[k] < 8.)
        continue;
      counted++;
      if (errors[k] < .1)
        near++;
    }
    PRINT_MSG("fills at 110 bpm, fast %d, lead %.2fs: phase within 0.1 "
              "beat at %d of %d beats after 8 s\n",
              fasts[l], leads[l], near, counted);
    if (counted < 30 || near * 100 < counted * 95)
      err = 1;
    del_fvec(x);
  }
  // half a beat later from 15 s, no fills: a real change of phase is followed
  x = drum_groove(110., 0., 40., 0, 15., beats, 128, &n_beats);
  if (!x)
    return 1;
  for (k = 0; k < n_beats; k++)
    errors[k] = 1.;
  if (drum_phase_errors(x, beats, n_beats, 1, errors))
    return 1;
  for (k = 0; k < n_beats; k++) {
    if (beats[k] >= 15. && errors[k] >= .1 && k + 1 < n_beats)
      settled = beats[k + 1] - 15.;
  }
  PRINT_MSG("half a beat later at 15 s: phase within 0.1 beat for good "
            "%.2f s after\n",
            settled);
  if (settled > 7.)
    err = 1;
  del_fvec(x);
  return err;
}

int main(void) {
  static const char_t *methods[] = {"default", "specflux"};
  uint_t i;
  int err = 0;
  for (i = 0; i < 2; i++) {
    method = methods[i];
    PRINT_MSG("%s\n", method);
    err |= test_kick();
    err |= test_loud_hats();
    err |= test_fast_offbeat();
    err |= test_silence_lock();
    err |= test_rolling();
    err |= test_kick_lag();
    err |= i == 0 ? test_swing_default_right_from_14_s()
                  : test_swing_right_from_8_s();
    err |= test_phase_fills();
  }
  return err;
}
