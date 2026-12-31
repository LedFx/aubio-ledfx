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
#include "fmat.h"
#include "tempo/bandtracker.h"
#include "tempo/bandtracker_weights.h"

/* The tempo and the beat phase, both read off the same four signals: how much
 * the square roots of the magnitudes rise in the bands around 30 to 120 Hz,
 * 140 to 550 Hz, 650 to 2200 Hz and 2.5 to 14 kHz, less their mean over the
 * last second.
 *
 * The tempo: the autocorrelations of the four, and the cross-correlations of
 * the lowest three, over about the last 1.5 s. Each of 75 tempos is scored by a
 * weighted sum of them at 21 multiples of its period, from an eighth to four,
 * plus a preference for the tempo that depends on how the sound spreads over
 * the bands. A kick and a snare that take turns answer each other after one
 * beat but repeat after two: this is what tells the beat from its half and its
 * double, which no comb with fixed teeth did. A tempo at whose half period all
 * bands repeat as well scores less: each hit is a beat, of twice the tempo.
 *
 * The phase: each signal's DFT bins at 1 to 4 times the beat frequency, over
 * about the last second, matched with a shape over the beat for each band. The
 * match, with a little more for the lowest band while it pulses steadily as a
 * kick does, is evidence that is added up over the hops, for each of 48
 * phases, as the phases move on at the period: a fill or a break is too little
 * of it to turn the beat.
 *
 * The weights of the sums are in bandtracker_weights.h, fitted by
 * scripts/tempo/train.py on recordings with marked beats. */
#define BANDS BANDTRACKER_BANDS
#define LAGGED BANDTRACKER_LAGGED
#define MULTIPLES BANDTRACKER_MULTIPLES
#define TEMPOS BANDTRACKER_TEMPOS
#define KNOTS BANDTRACKER_KNOTS
#define TRAITS BANDTRACKER_TRAITS
#define HARMONICS BANDTRACKER_HARMONICS
#define PHASES 48

/* filters, triangles evenly spaced over the logarithm of the frequency */
#define PER_BAND 10
#define FILTERS (BANDS * PER_BAND)
#define LOWEST_HZ 30.
#define HIGHEST_HZ 14000.

/* times, in seconds */
#define RISE_TIME (1. / 30.) /* over which the magnitudes rise */
#define MEAN_TIME 1.         /* of the mean taken off the flux */
#define TRAIT_TIME 4.        /* of how the sound spreads over the bands */
#define TEMPO_TIME 1.5       /* of the correlations, twice that if not fast */
#define PHASE_TIME 1.        /* of the DFT bins */
#define ESTIMATE_TIME .25    /* from one estimate of the tempo to the next */
#define FIRST_TIME 1.        /* from the first sound to the first estimate */
/* after this long without a rise of a thousandth of the level there is no beat */
#define STILL_TIME 6.
#define STILL_RISE 1e-3

/* The tempos are 2 % apart. Before each estimate, the probabilities spread to
 * their neighbors as a normal distribution of half a step does, and a tenth
 * goes to all tempos alike, so that a new song is found at once. */
#define TEMPO_STEP .02
/* the period is then looked for around the best of them, in steps of 0.2 % */
#define REFINE_STEP .002
#define REFINE_STEPS 25
#define TEMPO_JUMP .1
/* a tempo is even if every band repeats after half its period, this well: then
 * each hit is a beat of twice the tempo. What that costs it, and the share of
 * the strongest band's power from which a band has a say */
#define EVEN_REPEATS .7
#define EVEN_COST 2.
#define EVEN_NEAR 3
#define EVEN_POWER .01
/* How much of the evidence for the phase counts, a second: the DFT bins of two
 * hops in a row hold nearly the same sound. A period that changes by more than
 * PERIOD_CHANGE starts the phase again, with all of the evidence at once. */
#define PHASE_EVIDENCE .9
#define PHASE_JUMP 1e-6
/* more for the phase of the lowest band, the kick's, while it pulses this
 * steadily */
#define LOW_WEIGHT 1.
#define LOW_STEADY .75
#define PERIOD_CHANGE .06

/* the flux shows a hit a quarter of the window and about half of the time that
 * it rises over after it */
#define LATENCY_WINDOW .25
#define LATENCY_RISE .475
/* how much the prior set by the caller counts, next to the evidence */
#define PRIOR_SCALE 4.
/* a beat is reported where the phase falls by more than half, which it can't
 * where a beat is 2 hops or less: the shortest that is looked for, in hops */
#define SHORTEST 2.2

/* A band whose power is below this has had no flux for minutes. It is taken for
 * 0, as the processor is slow with the numbers near the smallest float. */
#define NOTHING ((smpl_t)1e-30)

/* the pairs of bands that are correlated, LAGGED of them */
static const uint_t lagged[LAGGED][2] = {{0, 0}, {1, 1}, {2, 2}, {3, 3},
                                         {0, 1}, {0, 2}, {1, 2}};

struct _aubio_bandtracker_t {
  double rate;    /* hops a second */
  double latency; /* of the flux, in hops */
  /* the filters: the bins from first to last, their weights from offset on */
  uint_t nbins;
  uint_t first[FILTERS];
  uint_t last[FILTERS];
  uint_t offset[FILTERS];
  fvec_t *filters;
  /* the flux */
  uint_t rise;     /* RISE_TIME in hops */
  uint_t past_pos; /* the newest of past */
  fmat_t *past;    /* the last rise + 1 square roots of each filter */
  uint_t hops;     /* since the start, up to rise */
  smpl_t mean_pole;
  double trait_pole;
  smpl_t mean[BANDS];
  smpl_t flux[BANDS]; /* of this hop */
  uint_t maxlag;
  uint_t pos;            /* of the newest flux in recent */
  fvec_t *recent[BANDS]; /* newest first, twice, so that it is in one piece
                            from pos on */
  /* the tempo */
  double levels[BANDS]; /* running means: of the square roots, */
  double fluxes[BANDS]; /* the flux */
  double powers[BANDS]; /* and its square */
  smpl_t forget;        /* the correlations' pole */
  fvec_t *lags[LAGGED]; /* the correlations at 0 to maxlag hops */
  double *sums;         /* sums of one of them up to each lag */
  uint_t every;         /* hops between two estimates */
  uint_t first_after;   /* hops from the first sound to the first one */
  uint_t until;         /* hops to the next one */
  uint_t rose;          /* a band rose since the last one */
  uint_t still;         /* hops without a rise to speak of */
  uint_t still_after;   /* more of them than STILL_TIME has: no beat */
  uint_t shortest;      /* the first tempo with a beat of SHORTEST */
  double preference[TEMPOS];
  double tempos[TEMPOS]; /* the probability of each */
  double period;         /* in hops, 0: none */
  double confidence;
  /* the phase */
  double fade;   /* the DFT bins' pole */
  double turned; /* the period they are at, 0: none */
  double re[BANDS][HARMONICS + 1];
  double im[BANDS][HARMONICS + 1];
  double turn_re[HARMONICS + 1]; /* what they turn by in a hop, faded */
  double turn_im[HARMONICS + 1];
  double phases[PHASES]; /* the probability of each */
  double wave_re[HARMONICS + 1][PHASES];
  double wave_im[HARMONICS + 1][PHASES];
  double phase;
};

/* the period of tempo i, in seconds: the first is the fastest */
static double tempo_period(uint_t i) {
  return 60. / BANDTRACKER_FASTEST * exp(TEMPO_STEP * i);
}

static double pole(const aubio_bandtracker_t *o, double seconds) {
  return exp(-1. / (seconds * o->rate));
}

aubio_bandtracker_t *new_aubio_bandtracker(uint_t buf_size, uint_t hop_size,
                                           uint_t samplerate) {
  aubio_bandtracker_t *o = AUBIO_NEW(aubio_bandtracker_t);
  const double bin = (double)samplerate / buf_size;
  const double ratio = pow(HIGHEST_HZ / LOWEST_HZ, 1. / FILTERS);
  uint_t b, f, h, i, j, n;
  if (!o)
    return NULL;
  o->rate = (double)samplerate / hop_size;
  o->mean_pole = (smpl_t)pole(o, MEAN_TIME);
  o->trait_pole = pole(o, TRAIT_TIME);
  o->fade = pole(o, PHASE_TIME);
  o->nbins = buf_size / 2 + 1;
  o->rise = (uint_t)MAX(floor(RISE_TIME * o->rate + .5), 1.);
  o->latency = LATENCY_WINDOW * buf_size / hop_size + LATENCY_RISE * o->rise;
  o->every = (uint_t)MAX(floor(ESTIMATE_TIME * o->rate + .5), 1.);
  o->first_after = (uint_t)(FIRST_TIME * o->rate) + 1;
  o->still_after = (uint_t)(STILL_TIME * o->rate);
  /* room for the lags around 4 of the longest periods, up to 6 % longer */
  o->maxlag = (uint_t)(4.3 * tempo_period(TEMPOS - 1) * o->rate) + 2;
  /* first the lengths of the filters, then the filters */
  for (n = 0, f = 0; f < FILTERS; f++) {
    const double low = LOWEST_HZ * pow(ratio, f - 1.);
    const double high = LOWEST_HZ * pow(ratio, f + 1.);
    const double mid = LOWEST_HZ * pow(ratio, f);
    /* at least a bin to each side, and never the constant */
    o->first[f] =
        (uint_t)MIN(MAX(ceil(MIN(low, mid - bin) / bin), 1.), o->nbins);
    o->last[f] = (uint_t)MIN(floor(MAX(high, mid + bin) / bin) + 1., o->nbins);
    o->last[f] = MAX(o->last[f], o->first[f]);
    o->offset[f] = n;
    n += o->last[f] - o->first[f];
  }
  o->filters = new_fvec(n + 1);
  o->past = new_fmat(o->rise + 1, FILTERS);
  o->sums = AUBIO_ARRAY(double, o->maxlag + 2);
  if (!o->filters || !o->past || !o->sums)
    goto beach;
  for (b = 0; b < BANDS; b++) {
    o->recent[b] = new_fvec(2 * (o->maxlag + 1));
    if (!o->recent[b])
      goto beach;
  }
  for (i = 0; i < LAGGED; i++) {
    o->lags[i] = new_fvec(o->maxlag + 1);
    if (!o->lags[i])
      goto beach;
  }
  for (f = 0; f < FILTERS; f++) {
    const double mid = LOWEST_HZ * pow(ratio, f);
    const double low = MIN(LOWEST_HZ * pow(ratio, f - 1.), mid - bin);
    const double high = MAX(LOWEST_HZ * pow(ratio, f + 1.), mid + bin);
    smpl_t *w = o->filters->data + o->offset[f];
    double sum = 0.;
    n = o->last[f] - o->first[f];
    for (j = 0; j < n; j++) {
      const double hz = (o->first[f] + j) * bin;
      const double v =
          hz < mid ? (hz - low) / (mid - low) : (high - hz) / (high - mid);
      w[j] = (smpl_t)MAX(v, 0.);
      sum += MAX(v, 0.);
    }
    for (j = 0; j < n && sum > 0.; j++)
      w[j] = (smpl_t)((double)w[j] / sum);
  }
  for (o->shortest = 0;
       o->shortest < TEMPOS && tempo_period(o->shortest) * o->rate < SHORTEST;)
    o->shortest++;
  for (h = 1; h <= HARMONICS; h++) {
    for (i = 0; i < PHASES; i++) {
      o->wave_re[h][i] = cos(2. * PI * h * i / PHASES);
      o->wave_im[h][i] = sin(2. * PI * h * i / PHASES);
    }
  }
  aubio_bandtracker_set_fast(o, 1);
  aubio_bandtracker_set_prior(o, 120, 1);
  aubio_bandtracker_reset(o);
  return o;

beach:
  del_aubio_bandtracker(o);
  return NULL;
}

void aubio_bandtracker_set_fast(aubio_bandtracker_t *o, uint_t fast) {
  o->forget = (smpl_t)pole(o, fast ? TEMPO_TIME : 2. * TEMPO_TIME);
}

/* The logarithm of the Rayleigh curve that has its peak at x = 1 */
static double rayleigh(double x) { return log(x) - .5 * SQR(x); }

/* The preference that was fitted, moved as the Rayleigh curve over the period
 * is from its peak at 120 bpm to centre_bpm, and narrowed as that is there. A wide
 * one only moves it less: to flatten it as well left the slowest tempos preferred.
 * So did the move to a slow centre, which grows with the period: past the
 * centre it stays as it is there. */
void aubio_bandtracker_set_prior(aubio_bandtracker_t *o, smpl_t centre_bpm,
                                 smpl_t width) {
  const double centre = (double)centre_bpm;
  const double narrow = 1. / SQR((double)width);
  uint_t i;
  for (i = 0; i < TEMPOS; i++) {
    const double period = tempo_period(i);
    const double upto = centre_bpm < 120 ? MIN(period, 60. / centre) : period;
    const double move = rayleigh(upto * centre / 60.) - rayleigh(upto * 2.);
    const double there = rayleigh(period * centre / 60.);
    o->preference[i] =
        PRIOR_SCALE * (MIN(narrow, 1.) * move + MAX(narrow - 1., 0.) * there);
  }
}

static void forget_phase(aubio_bandtracker_t *o) {
  uint_t i;
  for (i = 0; i < PHASES; i++)
    o->phases[i] = 1. / PHASES;
}

void aubio_bandtracker_reset(aubio_bandtracker_t *o) {
  uint_t b, i;
  fmat_zeros(o->past);
  for (b = 0; b < BANDS; b++) {
    fvec_zeros(o->recent[b]);
    o->mean[b] = 0;
    o->flux[b] = 0;
    o->levels[b] = o->fluxes[b] = o->powers[b] = 0.;
  }
  for (i = 0; i < LAGGED; i++)
    fvec_zeros(o->lags[i]);
  for (i = 0; i < TEMPOS; i++)
    o->tempos[i] = 1. / TEMPOS;
  o->past_pos = 0;
  o->hops = 0;
  o->pos = 0;
  o->until = o->first_after;
  o->rose = 0;
  o->still = 0;
  o->period = 0.;
  o->confidence = 0.;
  o->turned = 0.;
  o->phase = 0.;
  forget_phase(o);
}

void del_aubio_bandtracker(aubio_bandtracker_t *o) {
  uint_t i;
  if (!o)
    return;
  if (o->filters)
    del_fvec(o->filters);
  if (o->past)
    del_fmat(o->past);
  if (o->sums)
    AUBIO_FREE(o->sums);
  for (i = 0; i < BANDS; i++)
    if (o->recent[i])
      del_fvec(o->recent[i]);
  for (i = 0; i < LAGGED; i++)
    if (o->lags[i])
      del_fvec(o->lags[i]);
  AUBIO_FREE(o);
}

/* The flux of the four bands in this hop */
static void band_flux(aubio_bandtracker_t *o, const cvec_t *grain) {
  const smpl_t mean_pole = o->mean_pole;
  const double trait_pole = o->trait_pole;
  uint_t b, f, j;
  smpl_t *now, *before;
  o->past_pos = (o->past_pos + 1) % (o->rise + 1);
  now = o->past->data[o->past_pos];
  before = o->past->data[(o->past_pos + 1) % (o->rise + 1)];
  for (b = 0; b < BANDS; b++) {
    smpl_t flux = 0, level = 0;
    for (f = b * PER_BAND; f < (b + 1) * PER_BAND; f++) {
      const smpl_t *w = o->filters->data + o->offset[f];
      const smpl_t *norm = grain->norm + o->first[f];
      const uint_t n = o->last[f] - o->first[f];
      smpl_t sum = 0;
      for (j = 0; j < n; j++)
        sum += w[j] * norm[j];
      now[f] = SQRT(sum);
      level += now[f];
      if (o->hops >= o->rise && now[f] > before[f])
        flux += now[f] - before[f];
    }
    level /= PER_BAND;
    flux /= PER_BAND;
    o->mean[b] = mean_pole * o->mean[b] + (1 - mean_pole) * flux;
    flux = MAX(flux - o->mean[b], 0);
    o->flux[b] = flux;
    o->levels[b] += (1. - trait_pole) * ((double)level - o->levels[b]);
    o->fluxes[b] += (1. - trait_pole) * ((double)flux - o->fluxes[b]);
    o->powers[b] += (1. - trait_pole) * (SQR((double)flux) - o->powers[b]);
  }
  if (o->hops < o->rise)
    o->hops++;
}

/* The correlations, each hop's products added to what is left of the last */
static void correlate(aubio_bandtracker_t *o) {
  const uint_t n = o->maxlag + 1;
  const smpl_t forget = o->forget;
  uint_t still[BANDS];
  uint_t b, i, j;
  o->pos = o->pos ? o->pos - 1 : n - 1;
  for (b = 0; b < BANDS; b++) {
    o->recent[b]->data[o->pos] = o->recent[b]->data[o->pos + n] = o->flux[b];
    still[b] = o->flux[b] == 0 && o->lags[b]->data[0] < NOTHING;
  }
  for (i = 0; i < LAGGED; i++) {
    const uint_t p = lagged[i][0], q = lagged[i][1];
    const smpl_t x = o->flux[p] / 2, y = o->flux[q] / 2;
    const smpl_t *older_p = o->recent[p]->data + o->pos;
    const smpl_t *older_q = o->recent[q]->data + o->pos;
    smpl_t *lags = o->lags[i]->data;
    if (still[p] || still[q]) {
      fvec_zeros(o->lags[i]);
      continue;
    }
    for (j = 0; j < n; j++)
      lags[j] = forget * lags[j] + x * older_q[j] + y * older_p[j];
  }
}

/* the correlation at a lag between two hops, on the parabola through the three
 * nearest: straight lines would have their tops at whole hops only */
static double at_lag(const fvec_t *lags, double lag) {
  const uint_t i = (uint_t)(lag + .5);
  const double left = (double)lags->data[i - 1], mid = (double)lags->data[i];
  const double right = (double)lags->data[i + 1], part = lag - i;
  return mid + .5 * part * (right - left + part * (left - 2. * mid + right));
}

/* The period near that of tempo i whose first four multiples correlate most */
static double refine_period(const aubio_bandtracker_t *o, uint_t i) {
  const double middle = tempo_period(i) * o->rate;
  double best = middle, most = 0.;
  sint_t k;
  uint_t b, m, found = 0;
  for (k = -REFINE_STEPS; k <= REFINE_STEPS; k++) {
    const double period = middle * (1. + k * REFINE_STEP);
    double sum = 0.;
    for (b = 0; b < BANDS; b++) {
      const double power = (double)o->lags[b]->data[0];
      for (m = 1; m <= 4 && power > 0.; m++)
        sum += at_lag(o->lags[b], m * period) / power;
    }
    if (!found || sum > most) {
      most = sum;
      best = period;
      found = 1;
    }
  }
  return best;
}

/* How well the band that does it least repeats after a lag, 1 if exactly. Over
 * the three nearest lags, as a hit can fall between two hops. */
static double repeats(const aubio_bandtracker_t *o, double lag) {
  const uint_t at = (uint_t)(lag + .5);
  double most = 0., least = 1.;
  uint_t b;
  for (b = 0; b < BANDS; b++)
    most = MAX(most, (double)o->lags[b]->data[0]);
  for (b = 0; b < BANDS; b++) {
    const smpl_t *lags = o->lags[b]->data;
    if ((double)lags[0] >= EVEN_POWER * most) {
      const double near =
          (double)lags[at - 1] + (double)lags[at] + (double)lags[at + 1];
      least = MIN(least, near / ((double)lags[0] + 2. * (double)lags[1]));
    }
  }
  return least;
}

/* The evidence for each tempo. Returns 0 if there is nothing to go by. */
static uint_t score_tempos(aubio_bandtracker_t *o, double *score) {
  double traits[TRAITS], level = 1e-9;
  uint_t even[TEMPOS] = {0};
  uint_t b, i, k, m, any = 0;
  for (i = 0; i < TEMPOS; i++)
    score[i] = o->preference[i];
  for (k = 0; k < LAGGED; k++) {
    const smpl_t *lags = o->lags[k]->data;
    const double power = sqrt((double)o->lags[lagged[k][0]]->data[0] *
                              (double)o->lags[lagged[k][1]]->data[0]);
    if (!(power > 0.))
      continue;
    any = 1;
    o->sums[0] = 0.;
    for (i = 0; i <= o->maxlag; i++)
      o->sums[i + 1] = o->sums[i] + (double)lags[i];
    for (i = o->shortest; i < TEMPOS; i++) {
      const double period = tempo_period(i) * o->rate;
      double sum = 0.;
      for (m = 0; m < MULTIPLES; m++) {
        /* the mean over the lags near this multiple */
        const double lag = (double)bandtracker_multiples[m] * period;
        const double around = .5 + BANDTRACKER_AROUND * lag;
        const uint_t low = (uint_t)MAX(ceil(lag - around), 1.);
        const uint_t high = (uint_t)MIN(floor(lag + around), o->maxlag);
        if (low <= high)
          sum += (double)bandtracker_lag_weights[k][m] *
                 (o->sums[high + 1] - o->sums[low]) / (high - low + 1.);
      }
      score[i] += sum / power;
    }
  }
  /* No weighted sum tells a metronome from a groove with steady hi-hats. The
   * means above are as high for a tempo that is a little off, so it is even if
   * one next to it is. */
  for (i = o->shortest; i < TEMPOS && any; i++) {
    const double half = .5 * tempo_period(i);
    even[i] = half >= tempo_period(0) && half * o->rate >= 2. &&
              repeats(o, half * o->rate) >= EVEN_REPEATS;
  }
  for (i = o->shortest; i < TEMPOS && any; i++) {
    uint_t near = 0;
    for (k = MAX(i, o->shortest + EVEN_NEAR) - EVEN_NEAR;
         k <= MIN(i + EVEN_NEAR, TEMPOS - 1); k++)
      near |= even[k];
    if (near)
      score[i] -= EVEN_COST;
  }
  for (b = 0; b < BANDS; b++)
    level += o->levels[b];
  for (b = 0; b < BANDS; b++) {
    traits[b] = 4. * o->levels[b] / level - 1.;
    traits[BANDS + b] = 20. * o->fluxes[b] / level - .5;
    traits[2 * BANDS + b] =
        .5 * sqrt(o->powers[b]) / (o->fluxes[b] + 1e-9) - .75;
  }
  for (i = o->shortest; i < TEMPOS; i++) {
    /* between two knots of the preference, evenly spaced over the tempos,
     * the first of them at the slowest */
    const double place = (TEMPOS - 1. - i) * (KNOTS - 1.) / (TEMPOS - 1.);
    const uint_t knot = (uint_t)MIN(place, KNOTS - 2.);
    const double part = place - knot;
    const double octaves =
        log(60. / BANDTRACKER_TRAIT_BPM / tempo_period(i)) / log(2.);
    score[i] += (1. - part) * (double)bandtracker_knots[knot] +
                part * (double)bandtracker_knots[knot + 1];
    for (k = 0; k < TRAITS; k++)
      score[i] += traits[k] * octaves *
                  ((double)bandtracker_traits[0][k] +
                   octaves * (double)bandtracker_traits[1][k]);
  }
  return any;
}

/* The tempo: the probabilities so far, spread, times those of the evidence */
static void estimate_tempo(aubio_bandtracker_t *o) {
  static const double spread[5] = {3.3546262790251185e-4, .1353352832366127, 1.,
                                   .1353352832366127, 3.3546262790251185e-4};
  double score[TEMPOS], next[TEMPOS], most = 0., sum = 0., near;
  const uint_t from = o->shortest;
  uint_t i, j, best = from;
  if (from >= TEMPOS || !score_tempos(o, score))
    return;
  for (i = from; i < TEMPOS; i++)
    if (i == from || score[i] > most)
      most = score[i];
  for (i = from; i < TEMPOS; i++) {
    near = 0.;
    for (j = 0; j < 5; j++)
      if (i + j >= from + 2 && i + j < TEMPOS + 2)
        near += spread[j] * o->tempos[i + j - 2];
    near /= 1. + 2. * (spread[0] + spread[1]);
    next[i] =
        ((1. - TEMPO_JUMP) * near + TEMPO_JUMP / TEMPOS) * exp(score[i] - most);
    sum += next[i];
    if (next[i] > next[best])
      best = i;
  }
  if (!(sum > 0.))
    return;
  near = 0.;
  for (i = from; i < TEMPOS; i++) {
    o->tempos[i] = next[i] / sum;
    if (i + 2 >= best && i <= best + 2)
      near += o->tempos[i];
  }
  o->confidence = MIN(near, 1.);
  o->period = refine_period(o, best);
}

/* The DFT bins of the flux at the beat frequency and its multiples. An age of a
 * hops turns by a / period, so the angle of a pulse is how long ago it was. */
static void turn_bins(aubio_bandtracker_t *o) {
  uint_t b, h, i;
  if (o->turned == o->period) {
    /* a hop on, and the new one */
    for (h = 0; h <= HARMONICS; h++) {
      for (b = 0; b < BANDS; b++) {
        const double re = o->re[b][h], im = o->im[b][h];
        o->re[b][h] =
            re * o->turn_re[h] - im * o->turn_im[h] + (double)o->flux[b];
        o->im[b][h] = re * o->turn_im[h] + im * o->turn_re[h];
      }
    }
    return;
  }
  /* another period: from the flux that is kept, which is over 5 PHASE_TIME */
  for (h = 0; h <= HARMONICS; h++) {
    const double c = o->turn_re[h] = o->fade * cos(2. * PI * h / o->period);
    const double s = o->turn_im[h] = o->fade * sin(2. * PI * h / o->period);
    double wre = 1., wim = 0.;
    for (b = 0; b < BANDS; b++)
      o->re[b][h] = o->im[b][h] = 0.;
    for (i = 0; i <= o->maxlag; i++) {
      const double next = wre * c - wim * s;
      for (b = 0; b < BANDS; b++) {
        const double x = (double)o->recent[b]->data[o->pos + i];
        o->re[b][h] += x * wre;
        o->im[b][h] += x * wim;
      }
      wim = wre * s + wim * c;
      wre = next;
    }
  }
  o->turned = o->period;
}

/* The evidence for each phase: how well the bands match their shapes if the
 * beat is there. The same for all in a silence, where the beat goes on. */
static void score_phases(const aubio_bandtracker_t *o, double *score) {
  uint_t b, h, i;
  for (i = 0; i < PHASES; i++)
    score[i] = 0.;
  for (h = 1; h <= HARMONICS; h++) {
    const double angle = 2. * PI * h * o->latency / o->period;
    const double lre = cos(angle), lim = sin(angle);
    double re = 0., im = 0.;
    for (b = 0; b < BANDS; b++) {
      const double sum = o->re[b][0];
      const double wre = (double)bandtracker_shapes_re[b][h - 1];
      const double wim = (double)bandtracker_shapes_im[b][h - 1];
      if (sum > (double)NOTHING) {
        const double zre = (o->re[b][h] * lre - o->im[b][h] * lim) / sum;
        const double zim = (o->re[b][h] * lim + o->im[b][h] * lre) / sum;
        if (h == 1 && b == 0 && SQR(zre) + SQR(zim) >= SQR(LOW_STEADY)) {
          re += LOW_WEIGHT * zre;
          im += LOW_WEIGHT * zim;
        }
        re += zre * wre + zim * wim;
        im += zim * wre - zre * wim;
      }
    }
    for (i = 0; i < PHASES; i++)
      score[i] += re * o->wave_re[h][i] + im * o->wave_im[h][i];
  }
}

/* The most probable phase, 0 to 1: the top of the parabola through the
 * logarithms of its probability and its neighbors' */
static double top_phase(const aubio_bandtracker_t *o, uint_t best) {
  const double left = log(o->phases[(best + PHASES - 1) % PHASES]);
  const double mid = log(o->phases[best]);
  const double right = log(o->phases[(best + 1) % PHASES]);
  const double bend = left - 2. * mid + right;
  double at = best;
  if (bend < 0.)
    at += .5 * (left - right) / bend;
  at /= PHASES;
  at -= floor(at);
  /* 0 is no phase */
  return at > 0. && at < 1. ? at : 1e-6;
}

/* The phase: the probabilities so far, a hop on, times those of the evidence */
static void follow_phase(aubio_bandtracker_t *o, uint_t afresh) {
  double score[PHASES], next[PHASES], most, sum = 0., weight, move, part;
  uint_t i, best = 0, whole;
  turn_bins(o);
  score_phases(o, score);
  /* a new period: all that the bins hold is new */
  weight = afresh ? 1. : PHASE_EVIDENCE / o->rate;
  most = score[0];
  for (i = 1; i < PHASES; i++)
    most = MAX(most, score[i]);
  move = PHASES / o->period;
  whole = (uint_t)move;
  part = move - whole;
  for (i = 0; i < PHASES; i++) {
    const uint_t from = i + PHASES - whole % PHASES;
    next[i] = (1. - part) * o->phases[from % PHASES] +
              part * o->phases[(from + PHASES - 1) % PHASES];
    next[i] = ((1. - PHASE_JUMP) * next[i] + PHASE_JUMP / PHASES) *
              exp(weight * (score[i] - most));
    sum += next[i];
    if (next[i] > next[best])
      best = i;
  }
  for (i = 0; i < PHASES; i++)
    o->phases[i] = next[i] / sum;
  o->phase = top_phase(o, best);
}

void aubio_bandtracker_do(aubio_bandtracker_t *o, const cvec_t *grain) {
  const double period = o->period;
  const uint_t was_still = o->still > o->still_after;
  double level = 0.;
  uint_t b, afresh = 0;
  band_flux(o, grain);
  correlate(o);
  for (b = 0; b < BANDS; b++)
    level += o->levels[b];
  if ((double)aubio_bandtracker_get_flux(o) > STILL_RISE * level)
    o->still = 0;
  else if (!was_still)
    o->still++;
  if (aubio_bandtracker_get_flux(o) > 0)
    o->rose = 1;
  if (o->rose || o->until < o->first_after)
    o->until--;
  if (o->until == 0) {
    /* in digital silence the correlations only fade: nothing new to go by */
    if (o->rose)
      estimate_tempo(o);
    o->rose = 0;
    o->until = o->every;
  }
  if (o->still > o->still_after)
    o->phase = 0.;
  if (o->period <= 0. || o->still > o->still_after)
    return;
  if (was_still || period <= 0. ||
      fabs(o->period / period - 1.) > PERIOD_CHANGE) {
    /* and the bins again from the flux that is kept */
    o->turned = 0.;
    forget_phase(o);
    afresh = 1;
  }
  follow_phase(o, afresh);
}

smpl_t aubio_bandtracker_get_flux(const aubio_bandtracker_t *o) {
  return o->flux[0] + o->flux[1] + o->flux[2] + o->flux[3];
}

smpl_t aubio_bandtracker_get_period(const aubio_bandtracker_t *o) {
  return (smpl_t)o->period;
}

smpl_t aubio_bandtracker_get_phase(const aubio_bandtracker_t *o) {
  /* rounded to a float, just under 1 can be 1 */
  const smpl_t phase = (smpl_t)o->phase;
  return phase < 1 ? phase : (smpl_t)1e-6;
}

smpl_t aubio_bandtracker_get_confidence(const aubio_bandtracker_t *o) {
  return o->still > o->still_after ? 0 : (smpl_t)o->confidence;
}
