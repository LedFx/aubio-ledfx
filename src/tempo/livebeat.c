/*
  Copyright (C) 2026 aubio-ledfx contributors

  This file is part of aubio.

  aubio is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  aubio is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with aubio.  If not, see <http://www.gnu.org/licenses/>.

*/

#include "aubio_priv.h"
#include "fvec.h"
#include "cvec.h"
#include "mathutils.h"
#include "spectral/fft.h"
#include "tempo/livebeat.h"
#include "tempo/livebeat_priv.h"
#include "tempo/tempo_priv.h"

#ifdef LIVEBEAT_HAVE_AVX2
#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
#else
#include <cpuid.h>
#endif
#endif

/* what the network was trained on */
#define RATE 22050
#define WIN 1024
#define STEP 441
#define NMEL 128
#define NBINS 513     /* WIN / 2 + 1 */
#define LEAST 1.f     /* the least logit of a beat */
#define AHEAD 2       /* frames from the one after a peak, to its beat */
#define APART 5       /* frames between two beats, at least */
#define KEPT 9        /* beats to know the tempo by */
#define SLOWEST 1.5   /* seconds from beat to beat, at 40 bpm */
#define PAUSE 3.      /* seconds: a longer gap is not from beat to beat */
#define SILENCE (-90) /* dB, as in tempo.c */
/* the filter to the network's rate grows with this one: 110 MB here at worst,
   if the two have no divisor in common */
#define MOST_RATE 768000
#define MOST 0x1000000u /* samples in a hop, and weights */
#define TAPS_AT 30000   /* the resampler has 48 taps up to this rate */

/* the model's file: this header, then WIN floats, the window; NMEL and NMEL,
   the first bin of each mel band and how many it has; nfb, their weights; 16,
   the rotations' frequencies; and nnet half floats, the network. All little
   endian. */
typedef struct {
  char magic[8];
  unsigned int version, nnet, nfb, pad[11];
} header_t;

struct _aubio_livebeat_t {
  const aubio_livebeat_net_t *kind;
  void *net;
  float *model; /* the file's floats */
  const float *window, *first, *many, *fb;
  uint_t hop, rate;
  /* resampling by up / down */
  uint_t up, down, taps, phase;
  float *filter; /* [up][taps] */
  float *x;      /* input that is still needed */
  uint_t nx;
  float y[WIN + 1]; /* at RATE */
  uint_t ny;
  aubio_fft_t *fft;
  fvec_t *frame, *spec;
  /* beats */
  lsmp_t heard; /* samples */
  lsmp_t quiet; /* samples of silence, up to now */
  unsigned long long nframes, last_frame;
  float b[3]; /* the last logits */
  uint_t count;
  double beats[KEPT]; /* the last ones, the newest first */
  /* with those that were assumed in silence */
  uint_t told, assumed; /* how many, and whether the last one was */
  double last;
  double hold; /* seconds of silence that it runs on through */
  uint_t resting;
  double rest_at; /* the position meanwhile */
  /* the clock: at the time clock_at it was clock_beats after the first beat.
     Times are in samples */
  double clock_at, clock_beats, clock_period;
  double stray; /* the last beat that the clock didn't follow */
  uint_t strays;
};

static float half_to_float(unsigned int h) {
  unsigned int e = (h >> 10u) & 31u, m = h & 1023u;
  float v = e ? ldexpf((float)(m + 1024), (int)e - 25) : ldexpf((float)m, -24);
  return h & 0x8000u ? -v : v;
}

#ifdef LIVEBEAT_HAVE_AVX2
/* what the processor has and the system saves: 1 for AVX2, FMA and F16C, 2 for
   an AVX-512 that doesn't slow the processor down (since Ice Lake and Zen 4).
   These are all that the compilers' flags in src/meson.build let them use. */
static int x86_level(void) {
#if defined(_MSC_VER) && !defined(__clang__)
  /* /arch:AVX512 also allows CD, BW, DQ and VL */
  const unsigned int avx512 =
      1u << 16 | 1u << 17 | 1u << 28 | 1u << 30 | 1u << 31;
  const unsigned int needs = 1u << 12 | 1u << 27 | 1u << 29; /* FMA, OSXSAVE,
                                                                F16C */
  int r[4];
  unsigned long long saved;
  __cpuid(r, 0);
  if (r[0] < 7)
    return 0;
  __cpuid(r, 1);
  if (((unsigned int)r[2] & needs) != needs)
    return 0;
  saved = _xgetbv(0);
  __cpuidex(r, 7, 0);
  if ((saved & 6) != 6 || !(r[1] & (1 << 5)))
    return 0;
  return (saved & 0xe6) == 0xe6 && ((unsigned int)r[1] & avx512) == avx512 &&
                 (r[2] & (1 << 6)) /* VBMI2 */
             ? 2
             : 1;
#else
  unsigned int a, b, c, d;
  __builtin_cpu_init();
  if (!__builtin_cpu_supports("avx2") || !__builtin_cpu_supports("fma"))
    return 0;
  /* older compilers don't know the name of F16C. It uses AVX's registers, which
     the system saves if there is AVX2 */
  if (!__get_cpuid(1, &a, &b, &c, &d) || !(c & 0x20000000u))
    return 0;
#ifdef LIVEBEAT_HAVE_AVX512
  if (__builtin_cpu_supports("avx512f") &&
      __builtin_cpu_supports("avx512vbmi2"))
    return 2;
#endif
  return 1;
#endif
}
#endif

static const aubio_livebeat_net_t *choose(const char *simd) {
  const aubio_livebeat_net_t *has[3];
  uint_t i, n = 0;
#ifdef LIVEBEAT_HAVE_AVX2
  int level = x86_level();
#ifdef LIVEBEAT_HAVE_AVX512
  if (level > 1)
    has[n++] = &aubio_livebeat_net_avx512;
#endif
  if (level > 0)
    has[n++] = &aubio_livebeat_net_avx2;
#endif
  has[n++] = &aubio_livebeat_net_base;
  for (i = 0; i < n; i++)
    if (!simd || strcmp(simd, has[i]->simd) == 0)
      return has[i];
  return NULL;
}

/* a windowed sinc for each phase, the oldest sample first */
static void make_filter(aubio_livebeat_t *o) {
  uint_t n = o->up * o->taps, k, p;
  double cut = 0.94 * MIN(1., (double)RATE / o->rate); /* of half the rate */
  for (p = 0; p < o->up; p++) {
    for (k = 0; k < o->taps; k++) {
      double i = (double)(o->taps - 1 - k) * o->up + p;
      double t = (i - (n - 1) / 2.) / o->up;
      double a = PI * cut * t, u = TWO_PI * i / (n - 1);
      double s = fabs(a) < 1e-9 ? 1. : sin(a) / a;
      o->filter[p * o->taps + k] =
          (float)(cut * s * (0.42 - 0.5 * cos(u) + 0.08 * cos(2 * u)));
    }
  }
}

static uint_t gcd(uint_t a, uint_t b) {
  while (b) {
    uint_t c = a % b;
    a = b;
    b = c;
  }
  return a;
}

/* the state of a new tracker, but for the network */
static void start(aubio_livebeat_t *o) {
  uint_t i;
  /* as if silence came before: the first output is that of the first sample */
  o->nx = o->taps / 2 - 1;
  for (i = 0; i < o->nx; i++)
    o->x[i] = 0.f;
  o->ny = WIN / 2;
  for (i = 0; i < o->ny; i++)
    o->y[i] = 0.f;
  o->phase = 0;
  o->heard = 0;
  o->quiet = 0;
  o->nframes = o->last_frame = 0;
  o->b[0] = o->b[1] = o->b[2] = -100.f;
  o->count = 0;
  for (i = 0; i < KEPT; i++)
    o->beats[i] = 0.;
  o->clock_at = o->clock_beats = o->stray = 0.;
  o->clock_period = .5 * o->rate;
  o->strays = 0;
  o->told = o->assumed = o->resting = 0;
  o->last = o->rest_at = 0.;
}

aubio_livebeat_t *new_aubio_livebeat_simd(const void *model, uint_t size,
                                          uint_t hop_size, uint_t samplerate,
                                          const char *simd) {
  aubio_livebeat_t *o;
  float *net = NULL;
  header_t h;
  size_t plain, used;
  uint_t i, g;
  const unsigned char *bytes = (const unsigned char *)model;
  if ((sint_t)hop_size < 1 || (sint_t)samplerate < 1 || hop_size > MOST) {
    AUBIO_ERR("livebeat: hop size %d and samplerate %d must be positive\n",
              hop_size, samplerate);
    return NULL;
  }
  if (samplerate > MOST_RATE) {
    AUBIO_ERR("livebeat: samplerate %d can not be over %d\n", samplerate,
              MOST_RATE);
    return NULL;
  }
  if (!model || size < sizeof h) {
    AUBIO_ERR("livebeat: this is not a model\n");
    return NULL;
  }
  memcpy(&h, model, sizeof h);
  plain = (size_t)WIN + NMEL + NMEL + h.nfb + 16;
  if (memcmp(h.magic, "LIVEBEAT", 8) != 0 || h.version != 1 ||
      h.nfb > NMEL * NBINS || h.nnet > MOST || h.nnet < 16 ||
      size != sizeof h + plain * sizeof(float) + (size_t)h.nnet * 2) {
    AUBIO_ERR("livebeat: this is not a model, or not one of this version\n");
    return NULL;
  }
  o = AUBIO_NEW(aubio_livebeat_t);
  if (!o)
    return NULL;
  o->kind = choose(simd);
  if (!o->kind)
    goto fail;
  o->hop = hop_size;
  o->rate = samplerate;
  o->hold = AUBIO_TEMPO_HOLD;
  g = gcd(RATE, samplerate);
  o->up = RATE / g;
  o->down = samplerate / g;
  o->taps = 48 * ((samplerate + TAPS_AT - 1) / TAPS_AT);
  o->model = AUBIO_ARRAY(float, plain);
  net = AUBIO_ARRAY(float, h.nnet);
  o->filter = AUBIO_ARRAY(float, (size_t)o->up * o->taps);
  o->x = AUBIO_ARRAY(float, (size_t)o->taps + hop_size + o->down / o->up + 1);
  o->fft = new_aubio_fft(WIN);
  o->frame = new_fvec(WIN);
  o->spec = new_fvec(WIN);
  if (!o->model || !net || !o->filter || !o->x || !o->fft || !o->frame ||
      !o->spec)
    goto fail;
  memcpy(o->model, bytes + sizeof h, plain * sizeof(float));
  bytes += sizeof h + plain * sizeof(float);
  for (i = 0; i < plain; i++)
    if (!isfinite(o->model[i]))
      goto wrong;
  for (i = 0; i < h.nnet; i++) {
    const unsigned char *at = bytes + (size_t)i * 2;
    unsigned int half = at[0] + 256u * at[1];
    if ((half & 0x7c00u) == 0x7c00u) /* infinite, or not a number */
      goto wrong;
    net[i] = half_to_float(half);
  }
  o->window = o->model;
  o->first = o->window + WIN;
  o->many = o->first + NMEL;
  o->fb = o->many + NMEL;
  /* the network ends with the frequencies: in half floats their error would
     grow from frame to frame */
  memcpy(net + h.nnet - 16, o->fb + h.nfb, 16 * sizeof(float));
  for (i = 0, g = 0; i < NMEL; i++) {
    if (!(o->first[i] >= 0.f && o->many[i] >= 0.f &&
          o->first[i] + o->many[i] <= (float)NBINS))
      goto wrong;
    g += (uint_t)o->many[i];
  }
  if (g != h.nfb)
    goto wrong;
  o->net = o->kind->make(net, h.nnet, &used);
  if (used != h.nnet)
    goto wrong;
  if (!o->net)
    goto fail;
  AUBIO_FREE(net);
  make_filter(o);
  start(o);
  return o;
wrong:
  AUBIO_ERR("livebeat: the model is damaged\n");
fail:
  AUBIO_FREE(net);
  del_aubio_livebeat(o);
  return NULL;
}

aubio_livebeat_t *new_aubio_livebeat(const void *model, uint_t size,
                                     uint_t hop_size, uint_t samplerate) {
  return new_aubio_livebeat_simd(model, size, hop_size, samplerate, NULL);
}

/* the time between the last beats, in samples: the mean of those within a tenth
   of the median, as a beat's time is a multiple of 20 ms. even: how many. A
   pause between two beats isn't one of them. 0 if there are less than two */
static double mean_period(const aubio_livebeat_t *o, uint_t *even) {
  double d[KEPT - 1], m, sum = 0.;
  uint_t i, k, n = 0;
  *even = 0;
  for (i = 1; i < MIN(o->count, KEPT); i++) {
    double v = o->beats[i - 1] - o->beats[i];
    if (v > PAUSE * o->rate)
      continue;
    for (k = n++; k > 0 && d[k - 1] > v; k--)
      d[k] = d[k - 1];
    d[k] = v;
  }
  if (n < 2)
    return 0.;
  m = n % 2 ? d[n / 2] : (d[n / 2 - 1] + d[n / 2]) / 2.;
  for (i = 0; i < n; i++) {
    if (fabs(d[i] - m) <= 0.1 * m) {
      sum += d[i];
      (*even)++;
    }
  }
  return *even ? sum / *even : m;
}

/* silence for longer than a beat: what the network finds there is no beat */
static uint_t is_silent(const aubio_livebeat_t *o) {
  return (double)o->quiet > o->clock_period;
}

/* There can be digital silence between the hits of slow music, and the network
   tells some beats just before they sound. So it is heard for this long, also
   while the tempo isn't known or is still that of the last song. */
static double longest_beat(const aubio_livebeat_t *o) {
  return MAX(o->clock_period, SLOWEST * o->rate);
}

/* the position at this time, in samples */
static double clock_position(const aubio_livebeat_t *o, double at) {
  return o->clock_beats + (at - o->clock_at) / o->clock_period;
}

static double off_beat(double beats) { return beats - floor(beats + .5); }

/* The network finds each beat by itself: now and then it misses one, or finds
   one between two. The clock runs on through both. It goes half of the way to
   a beat near its own, and to other ones only when two of them agree. */
static void set_clock(aubio_livebeat_t *o) {
  uint_t even;
  double beat = o->beats[0], period = mean_period(o, &even), gain = .5;
  double at = clock_position(o, beat);
  if (o->resting) { /* the first beat after it goes on from there, unless it is
                       the last one that was assumed */
    o->resting = o->strays = 0;
    o->clock_beats = o->rest_at + (o->assumed ? 0. : 1.);
    o->clock_at = beat;
    if (period > 0.)
      o->clock_period = period;
    return;
  }
  if (o->count <= 4) { /* until now it ran at a tempo that was only a guess */
    gain = 1.;
    at = o->count == 1 ? 0.
         : period > 0. ? o->clock_beats + (beat - o->clock_at) / period
                       : o->clock_beats + 1.;
  } else if (fabs(off_beat(at)) > .25) {
    int agree =
        o->strays && fabs(off_beat((beat - o->stray) / o->clock_period)) < .15;
    o->stray = beat;
    o->strays = agree ? o->strays + 1 : 1;
    if (o->strays < 2)
      return;
    gain = 1.;
  }
  o->strays = 0;
  o->clock_beats = at - gain * off_beat(at);
  o->clock_at = beat;
  if (period > 0.)
    o->clock_period = period;
}

/* from the first beat that is only assumed, or after a beat of silence. Not
   sooner: there can be digital silence between the hits of a song */
static uint_t is_holding(const aubio_livebeat_t *o) {
  uint_t even;
  if (!(o->hold > 0.))
    return 0;
  if (o->resting) /* for the call that told a beat, and then ended the hold */
    return o->assumed && o->last > (double)o->heard - o->hop;
  if (o->assumed && o->last > (double)o->heard - (double)o->quiet)
    return 1;
  return is_silent(o) && mean_period(o, &even) > 0.;
}

static void tell(aubio_livebeat_t *o, double beat, uint_t assumed) {
  o->told++;
  o->last = beat;
  o->assumed = assumed;
}

/* the last frame had a peak, or not */
static void find_beat(aubio_livebeat_t *o) {
  uint_t i;
  unsigned long long t = o->nframes; /* this frame */
  /* written so that a number that isn't one is no beat */
  if (t < 2 || (double)o->quiet > longest_beat(o) || !(o->b[1] >= LEAST) ||
      !(o->b[1] >= o->b[0]) || !(o->b[1] >= o->b[2]) ||
      (o->count && t - o->last_frame < APART))
    return;
  o->last_frame = t;
  for (i = KEPT - 1; i > 0; i--)
    o->beats[i] = o->beats[i - 1];
  o->beats[0] = (double)(t + AHEAD) * STEP * o->rate / RATE;
  o->count++;
  /* not a second time, if it was assumed just before */
  if (!o->assumed || o->beats[0] - o->last > .5 * o->clock_period)
    tell(o, o->beats[0], 0);
  set_clock(o);
}

/* what silence does, after each hop: the clock runs on for the time that was
   set, or for a beat if that is longer. Then it rests on the last beat. */
static void heed_silence(aubio_livebeat_t *o) {
  double now = (double)o->heard, silent = (double)o->quiet, first, last;
  uint_t i, even, known = mean_period(o, &even) > 0.;
  double most =
      MAX(o->hold * o->rate, known ? o->clock_period : longest_beat(o));
  if (!o->count || o->resting)
    return;
  last = floor(clock_position(o, now - MAX(silent - most, 0.)) + 1e-6);
  if (known && o->hold > 0. && silent > .5 * o->clock_period) {
    /* also the beat before the hold, which the network can't hear any more. A
       hop can be longer than a beat */
    first = floor(clock_position(o, now - o->hop)) + 1.;
    for (i = 0; first + i <= last; i++) {
      double beat =
          o->clock_at + (first + i - o->clock_beats) * o->clock_period;
      if (beat - o->last > .5 * o->clock_period)
        tell(o, beat, 1);
    }
  }
  if (silent > most) {
    o->resting = 1;
    o->rest_at = last;
  }
}

static void do_frame(aubio_livebeat_t *o) {
  float power[NBINS], mel[NMEL], out[2];
  const float *fb = o->fb;
  const smpl_t *s = o->spec->data;
  uint_t i, k;
  for (i = 0; i < WIN; i++)
    o->frame->data[i] = o->y[i] * o->window[i];
  aubio_fft_do_complex(o->fft, o->frame, o->spec);
  power[0] = (float)fabs((double)s[0]);
  power[WIN / 2] = (float)fabs((double)s[WIN / 2]);
  for (i = 1; i < WIN / 2; i++) {
    float re = (float)s[i], im = (float)s[WIN - i];
    power[i] = sqrtf(re * re + im * im);
  }
  for (i = 0; i < NMEL; i++) {
    const float *p = power + (uint_t)o->first[i];
    uint_t n = (uint_t)o->many[i];
    float a = 0.f;
    for (k = 0; k < n; k++)
      a += p[k] * fb[k];
    fb += n;
    mel[i] = log1pf(1000.f * a);
  }
  o->kind->step(o->net, mel, out);
  o->b[0] = o->b[1];
  o->b[1] = o->b[2];
  o->b[2] = out[0];
  find_beat(o);
  o->nframes++;
}

void aubio_livebeat_do(aubio_livebeat_t *o, const fvec_t *input) {
  uint_t i, at = 0;
  float *x = o->x + o->nx;
  if (input->length < o->hop) {
    AUBIO_ERR("livebeat: expected a block of at least %d samples, got %d\n",
              o->hop, input->length);
    return;
  }
  for (i = 0; i < o->hop; i++) {
    x[i] = (float)input->data[i];
    if (!(fabsf(x[i]) <= 1e10f))
      break;
  }
  if (i < o->hop) {
    for (i = 0; i < o->hop; i++)
      x[i] = 0.f;
    o->quiet += o->hop;
  } else if (aubio_silence_detection(input, SILENCE)) {
    o->quiet += o->hop;
  } else {
    o->quiet = 0;
  }
  o->nx += o->hop;
  o->heard += o->hop;
  while (at + o->taps <= o->nx) {
    o->y[o->ny++] = o->kind->dot(o->filter + (size_t)o->phase * o->taps,
                                 o->x + at, (ptrdiff_t)o->taps);
    o->phase += o->down;
    at += o->phase / o->up;
    o->phase %= o->up;
    if (o->ny == WIN) {
      do_frame(o);
      o->ny = WIN - STEP;
      memmove(o->y, o->y + STEP, o->ny * sizeof(float));
    }
  }
  /* at may be past the end, if a step is longer than what is there */
  if (at > o->nx) {
    /* can't be: a step is at most down / up + 1, and taps is more */
    at = o->nx;
  }
  o->nx -= at;
  memmove(o->x, o->x + at, o->nx * sizeof(float));
  heed_silence(o);
}

uint_t aubio_livebeat_set_hold_s(aubio_livebeat_t *o, smpl_t seconds) {
  if (!(seconds >= 0 && seconds <= AUBIO_TEMPO_HOLD_MAX)) {
    AUBIO_ERR("livebeat: hold should be from 0 to %d s, got %g\n",
              AUBIO_TEMPO_HOLD_MAX, (double)seconds);
    return AUBIO_FAIL;
  }
  o->hold = (double)seconds;
  return AUBIO_OK;
}

smpl_t aubio_livebeat_get_hold_s(const aubio_livebeat_t *o) {
  return (smpl_t)o->hold;
}

uint_t aubio_livebeat_is_holding(const aubio_livebeat_t *o) {
  return is_holding(o);
}

uint_t aubio_livebeat_get_count(const aubio_livebeat_t *o) { return o->told; }

uint_t aubio_livebeat_get_last(const aubio_livebeat_t *o) {
  return (uint_t)((uint64_t)(o->last + .5) & 0xffffffffu);
}

smpl_t aubio_livebeat_get_last_s(const aubio_livebeat_t *o) {
  return (smpl_t)(o->last / o->rate);
}

smpl_t aubio_livebeat_get_last_ms(const aubio_livebeat_t *o) {
  return (smpl_t)(1000. * o->last / o->rate);
}

double aubio_livebeat_get_position(const aubio_livebeat_t *o) {
  if (!o->count)
    return 0.;
  return o->resting ? o->rest_at : clock_position(o, (double)o->heard);
}

smpl_t aubio_livebeat_get_period_s(const aubio_livebeat_t *o) {
  uint_t even;
  return (smpl_t)(mean_period(o, &even) / o->rate);
}

smpl_t aubio_livebeat_get_bpm(const aubio_livebeat_t *o) {
  uint_t even;
  double m = mean_period(o, &even);
  return m > 0. ? (smpl_t)(60. * o->rate / m) : 0;
}

smpl_t aubio_livebeat_get_confidence(const aubio_livebeat_t *o) {
  uint_t even;
  double m = mean_period(o, &even);
  /* no beat for three beats' time: the beat is gone */
  if (m <= 0. || o->resting || is_silent(o) ||
      (double)o->heard - o->beats[0] > 3. * m)
    return 0;
  return (smpl_t)even / (KEPT - 1);
}

smpl_t aubio_livebeat_get_activation(const aubio_livebeat_t *o) {
  /* weights that are finite but huge can make it NaN */
  return isnan(o->b[2]) ? 0 : (smpl_t)(1. / (1. + exp(-(double)o->b[2])));
}

float aubio_livebeat_get_logit(const aubio_livebeat_t *o) { return o->b[2]; }

uint64_t aubio_livebeat_get_nframes(const aubio_livebeat_t *o) {
  return o->nframes;
}

const char *aubio_livebeat_get_simd(const aubio_livebeat_t *o) {
  return o->kind->simd;
}

void aubio_livebeat_reset(aubio_livebeat_t *o) {
  o->kind->reset(o->net);
  start(o);
}

void del_aubio_livebeat(aubio_livebeat_t *o) {
  if (!o)
    return;
  if (o->net)
    o->kind->del(o->net);
  if (o->fft)
    del_aubio_fft(o->fft);
  if (o->frame)
    del_fvec(o->frame);
  if (o->spec)
    del_fvec(o->spec);
  AUBIO_FREE(o->model);
  AUBIO_FREE(o->filter);
  AUBIO_FREE(o->x);
  AUBIO_FREE(o);
}
