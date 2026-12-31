/*
  Copyright (C) 2006-2009 Paul Brossier <piem@aubio.org>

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
#include "spectral/specdesc.h"
#include "tempo/beattracking.h"
#include "spectral/phasevoc.h"
#include "spectral/spectral_priv.h"
#include "onset/peakpicker.h"
#include "mathutils.h"
#include "tempo/tempo.h"
#include "tempo/tempo_priv.h"
#include "tempo/beatnn.h"
#include "tempo/bandtracker.h"

/* bands of the flux that choose between the beat and the off-beat */
#define AUBIO_TEMPO_PHASE_BANDS 3
/* the bar tracker: band edges in Hz, the slots' memory per beat, the
   longest bar (tuned on Raveform, 2026-12-18) */
#define AUBIO_TEMPO_BAR_BANDS 9
#define AUBIO_TEMPO_BAR_DECAY 0.99
#define AUBIO_TEMPO_BAR_MAX 16
static const double aubio_tempo_bar_edges[AUBIO_TEMPO_BAR_BANDS + 1] = {
    20., 60., 120., 250., 500., 1000., 2000., 4000., 8000., 15000.};

/* "beatnn": the weight of the spectral flux in the mix with the network's
 * activation, and the most hops the activation can be delayed by */
#define AUBIO_TEMPO_NN_FLUX ((smpl_t)0.3)
#define AUBIO_TEMPO_NN_DELAY_MAX 8

/* The most the peak picker is given of a threshold, 2^64. Long before it, the
 * detection function is lost in the rounding next to the threshold times its
 * mean, and every larger threshold gives the same tempo; near the largest
 * float, that product overflows and takes the beat with it. */
#define AUBIO_TEMPO_THRESHOLD_MAX ((smpl_t)18446744073709551616.)

/* for how long the beat goes on in silence, in seconds, and the longest */
#define AUBIO_TEMPO_HOLD 2
#define AUBIO_TEMPO_HOLD_MAX 10

/* what a phase that runs on evenly gives: the beats, and their rest in silence */
typedef struct {
  smpl_t phase;       /** beat phase at the end of the hop, [0, 1), 0: none */
  smpl_t period;      /** the beat period, in samples, 0: none */
  smpl_t out_phase;   /** the phase with the advance, [0, 1) */
  smpl_t out_pulse;   /** max (cos (2 pi out_phase), 0) */
  uint64_t last_beat; /** time of its latest beat, in samples */
  uint64_t last_out;  /** time of its latest beat with the advance */
  uint_t dropped;     /** this hop: a beat was left out in silence */
  uint_t was_beat;    /** the last call reported a beat; 0 if refused */
  uint_t resting;     /** 1 while silence has stopped the beats */
  smpl_t rest_period; /** the period before it did, in samples */
} aubio_tempo_beats_t;

/* structure to store object state */
struct _aubio_tempo_t {
  aubio_specdesc_t *od;     /** onset detection */
  aubio_pvoc_t *pv;         /** phase vocoder */
  aubio_peakpicker_t *pp;   /** peak picker */
  aubio_beattracking_t *bt; /** beat tracking */
  cvec_t *fftgrain;         /** spectral frame */
  fvec_t *of;               /** onset detection function value */
  fvec_t *dfframe;          /** peak picked detection function buffer */
  fvec_t *out;              /** beat tactus candidates */
  fvec_t *onset;            /** onset results */
  smpl_t silence;           /** silence parameter */
  smpl_t threshold;         /** peak picking threshold */
  sint_t blockpos;          /** current position in dfframe */
  uint_t winlen;            /** dfframe bufsize */
  uint_t step;              /** dfframe hopsize */
  uint_t samplerate;        /** sampling rate of the signal */
  uint_t hop_size;          /** get hop_size */
  /* sample counts are 64 bit, so that they do not wrap after 2^32 samples
   * (39.8 hours at 30000 Hz) */
  uint64_t total_frames;  /** total samples since beginning */
  sint_t delay;           /** delay to remove to last beat, in samples */
  smpl_t latency;         /** analysis latency taken back, in frames */
  uint64_t last_tatum;    /** time of latest detected tatum, in samples */
  uint64_t tatum_beat;    /** the beat they are counted from, 0: none */
  uint_t tatum;           /** this hop: 2 a beat, 1 a tatum, 0 neither */
  uint_t tatum_signature; /** number of tatum between each beats */
  uint_t reads_phase;     /** the descriptor reads fftgrain->phas */
  uint_t silent_hops;     /** hops in a row below the silence threshold */
  /* see aubio_tempo_run_on */
  aubio_tempo_beats_t heard; /** the tracker's beats */
  aubio_tempo_beats_t told;  /** those reported, which go on in silence */
  double hold;               /** for how long, in seconds */
  uint_t holding;            /** 1 while they do */
  uint_t held;               /** 1 after it, until the silence ends */
  double hold_phase;         /** the phase before the silence */
  smpl_t hold_period;        /** and the period, in samples */
  uint_t hold_waits;         /** 1 while the phase waits for that one */
  double hold_baracc[AUBIO_TEMPO_BAR_MAX]; /** baracc before the silence */
  uint_t rest_bar_beat;  /** the last beat's place in the bar, at rest */
  uint_t fast_response;  /** see aubio_tempo_set_fast_response */
  fvec_t *phdf;          /** detection function for the phase, by age */
  fvec_t *phwin;         /** half-Hann weighting of phdf, by age */
  uint_t phpos;          /** where the newest frame of phdf is */
  smpl_t phmean;         /** running mean of the detection function */
  smpl_t phalpha;        /** its smoothing, a time constant of 1 s */
  smpl_t kick_latency;   /** extra latency of the low band, in frames */
  double kick_lag;       /** the low band's phase less the phase, in
                             periods, averaged: below 0, it lags */
  double kick_lag_alpha; /** its smoothing per hop */
  fvec_t *phbdf[AUBIO_TEMPO_PHASE_BANDS];     /** each band's flux, by age */
  smpl_t phbmean[AUBIO_TEMPO_PHASE_BANDS];    /** running mean of each */
  smpl_t phflux[AUBIO_TEMPO_PHASE_BANDS];     /** each band's flux this hop */
  uint_t phedge[AUBIO_TEMPO_PHASE_BANDS + 1]; /** each band's first bin */
  fvec_t *phmag;        /** the magnitudes of the last hop */
  double phpeak;        /** recent peak of the phase's strength */
  double phdecay;       /** its decay per hop */
  smpl_t phase;         /** beat phase at the end of the hop, [0, 1) */
  smpl_t pulse;         /** max (cos (2 pi phase), 0) */
  double anchor;        /** the phase held through fills, [0, 1) */
  double anchor_period; /** the period it follows, in hops, 0: none */
  double strayed;       /** beats the phase has been far from it */
  /* the bar: see aubio_tempo_get_bar_beat */
  uint_t baredge[AUBIO_TEMPO_BAR_BANDS + 1]; /** each band's first bin */
  double barsum[AUBIO_TEMPO_BAR_BANDS];      /** band power summed this beat */
  uint_t barhops;                            /** hops summed in barsum */
  double barprev[AUBIO_TEMPO_BAR_BANDS]; /** band levels of the last beat, dB */
  uint_t barprev_ok;                     /** barprev holds a beat */
  double baracc[AUBIO_TEMPO_BAR_MAX];    /** downbeat evidence of each slot */
  uint_t barlen;                         /** beats in a bar */
  uint64_t nbeats;                       /** beats so far */
  uint_t bar_counted; /** bar_beat moved on with the last beat of the phase */
  uint_t bar_back;    /** 1 while the phase is back before that beat */
  uint_t bar_beat;    /** position of the last beat in the bar */
  uint_t bar_cut;     /** 1 from a silence to the first beat after it */
  /* the output: see aubio_tempo_set_phase_advance_s */
  smpl_t advance;             /** phase advance, in seconds */
  aubio_bandtracker_t *bands; /** finds the period and the phase, "default" */
  aubio_beatnn_t *nn;         /** the beat activation network, "beatnn" */
  fvec_t *flux;               /** the spectral flux, "beatnn" */
  smpl_t fluxmean;            /** its slow running mean */
  smpl_t nnhist[AUBIO_TEMPO_NN_DELAY_MAX + 1];   /** the activation, delayed */
  uint_t nndelay;                                /** by this many hops */
  smpl_t fluxhist[AUBIO_TEMPO_NN_DELAY_MAX + 1]; /** the flux, delayed */
  uint_t fluxdelay;                              /** by this many hops */
};

/* The beat period, in samples, 0 before the first estimate */
static smpl_t aubio_tempo_tracked_period(const aubio_tempo_t *o) {
  return o->bands ? aubio_bandtracker_get_period(o->bands) * (smpl_t)o->hop_size
                  : aubio_beattracking_get_period(o->bt);
}

/* The period of beats, in samples, which stays at rest */
static smpl_t aubio_tempo_period_of(const aubio_tempo_beats_t *b) {
  return b->resting ? b->rest_period : b->period;
}

static smpl_t aubio_tempo_bpm_of(const aubio_tempo_t *o,
                                 const aubio_tempo_beats_t *b) {
  const smpl_t period_s = aubio_tempo_period_of(b) / (smpl_t)o->samplerate;
  return period_s != 0 ? 60 / period_s : 0;
}

/* Latency of the detection function, in samples, as
 *   window * min(buf_size / 4, 6 * hop_size) + hop * hop_size
 * A spectral frame scores an attack highest about a quarter of the window
 * after it, but the peak picker smooths over a fixed number of frames, so
 * with a window of more than 24 hops the peak comes about 6 hops in. How
 * sharply each function rises sets the two weights. Fitted, per function,
 * on drums at 100 to 160 bpm, 22050 to 48000Hz, hops of 64 to 1024 and
 * windows of 2 to 64 hops; checked at 110 to 170 bpm. Up to windows of
 * 250 ms and hops of 30 ms, beats are within 2 ms on average, 6 ms for 95%
 * of the settings. Longer windows hold several hits, and the latency
 * depends on the music more than on the analysis. wphase was fitted when it
 * still used the histogram of phase. Without it, and with the tracker of that
 * fit, the same weights are as close. */
typedef struct {
  const char_t *method;
  double window;
  double hop;
} aubio_tempo_latency_t;

/* clang-format off */
static const aubio_tempo_latency_t aubio_tempo_latencies[] = {
  { "specflux", 1.01, 0.69 },   /* also any other */
  { "energy",   2.02, 0.60 },
  { "hfc",      1.37, 0.94 },
  { "complex",  0.68, 1.55 },
  { "complexdomain", 0.68, 1.55 }, /* another name of "complex" */
  { "phase",    0.29, 1.37 },
  { "wphase",   0.42, 1.45 },
  { "specdiff", 1.14, 1.32 },
  { "kl",       1.32, 0.61 },
  { "mkl",      0.67, 0.84 },
};
/* clang-format on */

static smpl_t aubio_tempo_latency(const char_t *method, uint_t buf_size,
                                  uint_t hop_size) {
  const aubio_tempo_latency_t *l = &aubio_tempo_latencies[0];
  uint_t i;
  for (i = 0;
       i < sizeof(aubio_tempo_latencies) / sizeof(aubio_tempo_latencies[0]);
       i++) {
    if (strcmp(method, aubio_tempo_latencies[i].method) == 0) {
      l = &aubio_tempo_latencies[i];
    }
  }
  return (smpl_t)(l->window * MIN(buf_size / 4., 6. * hop_size) +
                  l->hop * hop_size);
}

/* The silence gate. A beat is predicted from the past, and comes out a few
 * milliseconds before its hit on average: when the hit starts early in a
 * hop, the beat falls in the hop before it, which on a click track, or any
 * input with digital silence between its hits, is silent. Testing only the
 * hop of the beat dropped every beat of such a track (0 of 23 clicks at 120
 * bpm, whatever the threshold). A beat is now dropped once the input has
 * been silent for longer than a beat period: a beat that comes early is
 * less than a period after the previous hit, whereas of the beats predicted
 * on into silence after the input stops (for up to a step and the latency)
 * only the first one is. */
static uint_t aubio_tempo_beat_is_silent(const aubio_tempo_t *o, smpl_t period,
                                         smpl_t beat) {
  smpl_t silent;
  if (o->silent_hops == 0)
    return 0;
  /* from the start of the first silent hop to the beat, in samples */
  silent =
      ((smpl_t)(o->silent_hops - 1) + beat - FLOOR(beat)) * (smpl_t)o->hop_size;
  return silent > period;
}

/* In silence the phase and the tempo go on inside: the last 6 s of the detection
 * function still hold the music, and with "beatnn", or with noise below the
 * threshold, it is never 0. The getters report none of it from the hop at whose
 * end a beat would be dropped, until the silence ends. Only they do: the state
 * goes on, so that the beats that come after the silence don't depend on this.
 * A tempo that is found in the silence can be so slow that a beat isn't dropped
 * after all: with that beat the getters are back, until one would be dropped. */
static uint_t aubio_tempo_is_resting(const aubio_tempo_t *o,
                                     const aubio_tempo_beats_t *b) {
  return !b->was_beat && o->silent_hops > 0 &&
         (b->resting ||
          (smpl_t)o->silent_hops * (smpl_t)o->hop_size > b->period);
}

/* The beat phase, every hop. It is the phase of one DFT bin, at the beat
 * period the tracker holds, over the last 6 s of the detection function:
 * with its mean over the last second taken off, half-wave rectified, and
 * weighted from 0 for the oldest frame to 1 for the newest. This is the
 * idea of librosa's predominant local pulse (beat.plp), made causal: plp
 * centres its window on each frame, and so needs the frames after it. No
 * librosa code is used. Advanced by the latency of the detection function,
 * the phase is where the beat is now: 0 on the beat, 0.5 half way to the
 * next. */
/* The beat or the off-beat. In four-to-the-floor music the open hi-hat on
 * the off-beat spreads its flux over the thousands of bins above 2kHz, the
 * kick over the few dozen below 160Hz, and in most Techno and House drops
 * the detection function peaks on the off-beat: in the drops of 40 Techno,
 * Tech House, House and Deep House tracks of the Raveform dataset, the
 * phase was more than a third of a beat from the beat 69% of the time, and
 * on 22 of the tracks overall. The phase of the detection function is
 * kept, but the spectral flux is also read in three bands, below 160Hz,
 * from 160Hz to 2kHz and above 2kHz, each the same way, and each band's
 * DFT bin divided by its weighted sum, so that a band counts by how
 * regularly it pulses at the beat period, not by how loud it is. When the
 * three, added, point closer to the other half of the beat, the phase is
 * turned by half a beat. Below 160Hz the kick pulses on the beat, in the
 * middle band the claps and snares do, and only the top band follows the
 * hi-hat: 3 of the 40 tracks then stay on the off-beat. */
#define AUBIO_TEMPO_PHASE_EDGE_LOW 160.
#define AUBIO_TEMPO_PHASE_EDGE_HIGH 2000.

/* The top band counts half in the vote. Each band counts by how regularly it
 * pulses, and an open hi-hat on every off-beat pulses as regularly as
 * anything can, while a bass line between the kicks or a synth riff makes
 * the two lower bands less regular without moving their phase: in the
 * drops of a Techno track of Raveform the low band's DFT bin was a median
 * 0.50 of its weighted sum and on the beat, the middle band's 0.08, the top
 * band's 0.77 and on the off-beat, and the phase sat on the off-beat 64% of
 * the time. At half, the top band still turns the phase when the two lower
 * bands do not pulse at the beat period at all. */
#define AUBIO_TEMPO_PHASE_TOP_WEIGHT 0.5

/* The kick. The phase of the detection function's DFT bin is the centre of
 * everything that pulses at the beat period, and the hi-hats and claps of a
 * groove pull it off the kick: a closed hi-hat on the sixteenth before each
 * beat, as loud in the flux as the kick, puts it 0.2 to 0.3 beat early. In
 * the drops of the Raveform dataset (99 EDM tracks, human beats) the phase
 * was a median 0.05 beat from the beat, but more than 0.1 beat on 17
 * tracks, up to 0.3, which is more than the 70 ms a beat F-measure allows.
 * Where the kick is on every beat, the band below 160Hz pulses as steadily
 * as anything does: the length of its DFT bin over its weighted sum, which
 * the bands' vote already computes, has a median of 0.78 to 0.89 in the
 * four-to-the-floor genres of Raveform, against 0.13 for drum and bass, and
 * stays under 0.75 on most acoustic music, where a bass line or a kick that
 * is not on every beat moves the band's phase as much as the beat does.
 * While it is at least 0.75, and within 0.35 beat of the phase, the phase is
 * the low band's: farther, the bands' vote has put the beat on the other
 * half, and the phase stays where the vote put it. The flux of a kick
 * peaks later below 160Hz than over all bins, as its low partials take
 * longer to build up in the window: in the Raveform drops, a median 20, 25
 * and 30 ms later with windows of 2048, 4096 and 8192 at 30000Hz with a hop
 * of 500. A click's do not, so the low band's phase is advanced by only
 * 12 ms: with 20 ms the phase of clicks at 120 bpm came 0.108 beat late at
 * 48000Hz with a hop of 1024, and from 10 to 20 ms the beat F-measure on
 * Raveform changed by less than 0.002. On Raveform, run from 8 start points,
 * the beat F-measure rose from 0.780 to 0.816 and in drops from 0.797 to
 * 0.877. */
/* The strongest pulse, not the centre of all of them. Without a kick on
 * every beat the DFT bin's phase is still the centre of everything that
 * pulses at the beat period, and a swung eighth, a pickup or a shaker before
 * each beat, weaker than the beat, pulls it towards itself: on music none of
 * these changes was tuned on (Ballroom, GTZAN, Hainsworth and 105 Raveform
 * tracks new to aubio's tuning, 2026-12-19),
 * samba's beats came 0.15 beat early, 90 ms at 100 bpm, and swung hip-hop
 * and jazz up to 0.4 beat early, where 0.5.1's phase comb, which takes the
 * peak, had them on the beat. The phase is now the peak of the detection
 * function folded at the beat period, rebuilt from its first 4 harmonics
 * (DFT bins at 1 to 4 times the beat frequency, Fejer-weighted, 1 - h / 5),
 * searched within 0.2 beat of the fundamental's phase. The fundamental still
 * says which half of the beat the beat is on, and the bands' vote turns it
 * as before; within 0.2 beat, the peak cannot reach the off-beat the vote
 * turned away from, and where the folded function only rises or falls over
 * the whole range, towards a pulse farther away, the fundamental's phase is
 * kept. Four harmonics resolve two pulses about a quarter of a beat apart;
 * with 6 the beat F-measure was the same. Chosen on 40 % of each held-out
 * set and checked once on the other 60 % (1227 clips): the beat F-measure
 * rose from 0.718 to 0.736 (+0.014 to +0.021, 95 % CI, 326 clips up and 136
 * down), samba's from 0.658 to 0.743, and on the 99 Raveform tracks of the
 * kick phase below from 0.816 to 0.839; the share of beats on the off-beat
 * rose from 0.158 to 0.162. With a range of 0.15 or 0.25 the F-measure was
 * the same; 0.45 put more beats on the off-beat. */
#define AUBIO_TEMPO_PHASE_HARMONICS 4
#define AUBIO_TEMPO_PHASE_PEAK_RANGE 0.2
#define AUBIO_TEMPO_PHASE_PEAK_STEPS 64

#define AUBIO_TEMPO_PHASE_KICK_STEADY 0.75
#define AUBIO_TEMPO_PHASE_KICK_NEAR 0.35
#define AUBIO_TEMPO_PHASE_KICK_LATENCY 0.012

/* The kick's own lag. The low band's flux is how much its magnitudes rise
 * from one hop to the next, over a window of 4096 samples at 30000Hz, 137
 * ms: a short kick rises in it for about a quarter of the window, a long
 * one for as long as it lasts, up to the whole window. A trance kick has a
 * click, a pitch that falls from a few hundred Hz to 50Hz, and a sub-bass
 * body that rings for a third of a beat or more, so its energy reaches the
 * band below 160Hz late and stays there, and the centre of the low band's
 * flux comes late with it: 0.19 beat after the beat on a held-out trance
 * track of Raveform, 0.1 beat after the strongest pulse of #144, which is
 * on the click, and the beats came 80 ms late (beat F-measure 0.74 with
 * 0.5.1, 0.15 with #138; 0.87 and 0.11 on another). The low band is still
 * steadier from hop to hop than the strongest pulse, which is what #138
 * gained, so it is kept, but how far it lags the strongest pulse is
 * averaged, with a time constant of 8 s, over the hops where the two are
 * within AUBIO_TEMPO_PHASE_PEAK_RANGE of each other and the phase is sure,
 * and a lag is taken back. A kick comes before its own sub-bass, never
 * after it, so a low band ahead of the strongest pulse is left where it
 * is. Within that range, the strongest pulse pulled a quarter of a beat
 * early by a hi-hat, as #138 found it on some Raveform tracks, does not
 * count: averaged over the whole of AUBIO_TEMPO_PHASE_KICK_NEAR it moved
 * the kick early with it, and one of them fell from 0.81 to 0.70. Chosen on
 * the 40 % val split of the held-out sets of #144 and the 99 Raveform
 * tracks of #138 (16 s or 8 s, the same), and checked once on the other 60
 * % (1264 clips): the beat F-measure rose from 0.736 to 0.737 (+0.0003 to
 * +0.0025, 95 % CI, 13 clips up and 1 down), and on the 99 tracks it is
 * unchanged (0.839). */
#define AUBIO_TEMPO_PHASE_KICK_LAG_TIME 8.

/* The largest phase advance, in seconds: an output path, a sender and a
 * display add tens of milliseconds, and 200 ms is already more than a third
 * of a beat at 120 bpm. */
#define AUBIO_TEMPO_PHASE_ADVANCE_MAX 0.2

static void aubio_tempo_band_flux(aubio_tempo_t *o) {
  uint_t b, j;
  for (b = 0; b < AUBIO_TEMPO_PHASE_BANDS; b++) {
    smpl_t flux = 0.;
    for (j = o->phedge[b]; j < o->phedge[b + 1]; j++) {
      smpl_t d = o->fftgrain->norm[j] - o->phmag->data[j];
      if (d > 0)
        flux += d;
      o->phmag->data[j] = o->fftgrain->norm[j];
    }
    o->phflux[b] = flux;
  }
}

/* The phase through drum fills. On a fill the DFT bin follows the snare
 * rolls and tom runs between the beats: at 110 bpm with a 16th-note fill
 * every fourth bar, the phase at the beats read 0.2 to 0.43 beat late for
 * the bar of the fill and about two beats after it, 30 % of the beats, and
 * came back once the fill had left the most weighted part of the window.
 * An anchor phase runs on at the period instead, and follows the measured
 * phase by at most 0.02 beat per beat while they are within a quarter of a
 * beat of each other. The phase reported is the measured one while it is
 * within 0.15 beat of the anchor, the anchor otherwise. A phase that stays
 * more than a quarter of a beat away for 6 beats, a real change of phase,
 * becomes the anchor, as does any phase once the period changes by more
 * than 4 %. */
/* The bands can turn the phase on a fill too: their vote follows the
 * fill's 16th notes, and with the half-beat turn, the phase at the beats
 * read within 0.1 beat at 72 % of the beats of these fills. A fill shows
 * in the strength of the phase, the length of the detection function's
 * DFT bin over its weighted sum, from 0 to 1, which fell from about 0.6 to
 * 0.15 on these fills. While it is under 0.6 of its recent peak (a peak
 * envelope with a time constant of 4 s), the anchor runs on at the period,
 * and is what is reported. */
#define AUBIO_TEMPO_PHASE_SLEW 0.02
#define AUBIO_TEMPO_PHASE_FOLLOW 0.15
#define AUBIO_TEMPO_PHASE_JUMP 0.25
#define AUBIO_TEMPO_PHASE_HOLD 6.
#define AUBIO_TEMPO_PHASE_PERIOD_CHANGE 0.04
#define AUBIO_TEMPO_PHASE_UNSURE 0.6
#define AUBIO_TEMPO_PHASE_PEAK_DECAY 4.

/* x in periods, wrapped into [0, 1) */
static double aubio_tempo_wrap_phase(double x) {
  x -= floor(x);
  /* a tiny negative x rounds up to 1 */
  if (x >= 1.)
    x = 0.;
  return x;
}

static double aubio_tempo_hold_phase(aubio_tempo_t *o, double ph, double period,
                                     uint_t unsure) {
  double f = 1. / period, a, e, s;
  if (o->anchor_period <= 0. ||
      fabs(period - o->anchor_period) >
          AUBIO_TEMPO_PHASE_PERIOD_CHANGE * o->anchor_period) {
    o->anchor = ph;
    o->anchor_period = period;
    o->strayed = 0.;
    return ph;
  }
  /* the anchor one hop on, and how far the phase is from it, in beats */
  a = aubio_tempo_wrap_phase(o->anchor + f);
  if (unsure) {
    o->anchor = a;
    return a;
  }
  e = ph - a;
  e -= floor(e + .5);
  if (fabs(e) > AUBIO_TEMPO_PHASE_JUMP) {
    o->strayed += f;
    if (o->strayed > AUBIO_TEMPO_PHASE_HOLD) {
      a = ph;
      o->anchor_period = period;
      o->strayed = 0.;
    }
  } else {
    o->strayed = 0.;
    s = AUBIO_TEMPO_PHASE_SLEW * f;
    a += e > s ? s : (e < -s ? -s : e);
  }
  a = aubio_tempo_wrap_phase(a);
  o->anchor = a;
  e = ph - a;
  e -= floor(e + .5);
  return fabs(e) <= AUBIO_TEMPO_PHASE_FOLLOW ? ph : a;
}

/* The highest peak, within AUBIO_TEMPO_PHASE_PEAK_RANGE beat of phase, of the
 * detection function folded at the beat period, rebuilt from its harmonics
 * re[h] + j im[h], h = 1 .. AUBIO_TEMPO_PHASE_HARMONICS: the sum over h of
 * (1 - h / (H + 1)) Re ((re[h] + j im[h]) exp (-2 pi j h p)), at
 * 2 * AUBIO_TEMPO_PHASE_PEAK_STEPS + 1 points p; phase itself when it has
 * no peak inside the range. In periods, as phase. */
static double aubio_tempo_phase_peak(const double *re, const double *im,
                                     double phase) {
  const double range = AUBIO_TEMPO_PHASE_PEAK_RANGE;
  const int steps = AUBIO_TEMPO_PHASE_PEAK_STEPS;
  double c[AUBIO_TEMPO_PHASE_HARMONICS + 1], s[AUBIO_TEMPO_PHASE_HARMONICS + 1],
      dc[AUBIO_TEMPO_PHASE_HARMONICS + 1], ds[AUBIO_TEMPO_PHASE_HARMONICS + 1];
  double best = 0., at = phase, v, prev = 0., prev2 = 0., tmp;
  uint_t h, found = 0;
  int k;
  for (h = 1; h <= AUBIO_TEMPO_PHASE_HARMONICS; h++) {
    c[h] = cos(2. * PI * h * (phase - range));
    s[h] = sin(2. * PI * h * (phase - range));
    dc[h] = cos(2. * PI * h * range / steps);
    ds[h] = sin(2. * PI * h * range / steps);
  }
  for (k = -steps; k <= steps; k++) {
    v = 0.;
    for (h = 1; h <= AUBIO_TEMPO_PHASE_HARMONICS; h++) {
      v += (1. - h / (AUBIO_TEMPO_PHASE_HARMONICS + 1.)) *
           (re[h] * c[h] + im[h] * s[h]);
      tmp = c[h] * dc[h] - s[h] * ds[h];
      s[h] = s[h] * dc[h] + c[h] * ds[h];
      c[h] = tmp;
    }
    /* a peak at the point before this one: higher than both neighbours */
    if (k >= 2 - steps && prev > prev2 && prev >= v &&
        (!found || prev > best)) {
      best = prev;
      at = phase + range * (k - 1) / steps;
      found = 1;
    }
    prev2 = prev;
    prev = v;
  }
  /* none: the profile rises or falls through the whole range, towards a
   * pulse farther away, such as the off-beat the vote turned from */
  return at;
}

static void aubio_tempo_update_phase(aubio_tempo_t *o) {
  uint_t i, b, len = o->phdf->length, pos;
  smpl_t v = o->of->data[0], period;
  double f, re = 0., im = 0., sum = 0., cr, ci, sr, si, tmp, ph, strength;
  /* harmonics 2 .. AUBIO_TEMPO_PHASE_HARMONICS of the detection function,
   * and the phasors that turn them by one frame */
  double hre[AUBIO_TEMPO_PHASE_HARMONICS + 1],
      him[AUBIO_TEMPO_PHASE_HARMONICS + 1],
      hcr[AUBIO_TEMPO_PHASE_HARMONICS + 1],
      hci[AUBIO_TEMPO_PHASE_HARMONICS + 1],
      hsr[AUBIO_TEMPO_PHASE_HARMONICS + 1],
      hsi[AUBIO_TEMPO_PHASE_HARMONICS + 1];
  uint_t h;
  double bre[AUBIO_TEMPO_PHASE_BANDS], bim[AUBIO_TEMPO_PHASE_BANDS],
      bsum[AUBIO_TEMPO_PHASE_BANDS], vre = 0., vim = 0.;
  /* the newest frame */
  o->phmean = o->phalpha * o->phmean + (1 - o->phalpha) * v;
  o->phpos = (o->phpos + 1) % len;
  o->phdf->data[o->phpos] = v > o->phmean ? v - o->phmean : 0;
  for (b = 0; b < AUBIO_TEMPO_PHASE_BANDS; b++) {
    v = o->phflux[b];
    o->phbmean[b] = o->phalpha * o->phbmean[b] + (1 - o->phalpha) * v;
    o->phbdf[b]->data[o->phpos] = v > o->phbmean[b] ? v - o->phbmean[b] : 0;
  }
  period = aubio_tempo_tracked_period(o) / (smpl_t)o->hop_size;
  if (period <= 0) {
    o->phase = 0;
    o->pulse = 0;
    o->anchor_period = 0.;
    return;
  }
  /* sum of phdf[age] * phwin[age] * exp(2 pi j f age), the phasor turned
   * by one frame at each age, the same for each band, and the sums of
   * phdf[age] * phwin[age] */
  f = 1. / (double)period;
  cr = 1.;
  ci = 0.;
  sr = cos(2. * PI * f);
  si = sin(2. * PI * f);
  for (b = 0; b < AUBIO_TEMPO_PHASE_BANDS; b++) {
    bre[b] = bim[b] = bsum[b] = 0.;
  }
  for (h = 2; h <= AUBIO_TEMPO_PHASE_HARMONICS; h++) {
    hre[h] = him[h] = 0.;
    hcr[h] = 1.;
    hci[h] = 0.;
    hsr[h] = cos(2. * PI * f * h);
    hsi[h] = sin(2. * PI * f * h);
  }
  pos = o->phpos;
  for (i = 0; i < len; i++) {
    double w = (double)o->phwin->data[i], x = (double)o->phdf->data[pos] * w;
    re += x * cr;
    im += x * ci;
    sum += x;
    for (h = 2; h <= AUBIO_TEMPO_PHASE_HARMONICS; h++) {
      hre[h] += x * hcr[h];
      him[h] += x * hci[h];
      tmp = hcr[h] * hsr[h] - hci[h] * hsi[h];
      hci[h] = hcr[h] * hsi[h] + hci[h] * hsr[h];
      hcr[h] = tmp;
    }
    for (b = 0; b < AUBIO_TEMPO_PHASE_BANDS; b++) {
      x = (double)o->phbdf[b]->data[pos] * w;
      bre[b] += x * cr;
      bim[b] += x * ci;
      bsum[b] += x;
    }
    tmp = cr * sr - ci * si;
    ci = cr * si + ci * sr;
    cr = tmp;
    pos = pos ? pos - 1 : len - 1;
  }
  if (re == 0. && im == 0.) {
    o->phase = 0;
    o->pulse = 0;
    o->anchor_period = 0.;
    return;
  }
  /* the bands' vote: half a beat on when it is closer to the other half.
   * The beat activation network tells the beat from the off-beat itself. */
  for (b = 0; b < AUBIO_TEMPO_PHASE_BANDS && !o->nn; b++) {
    if (bsum[b] > 0.) {
      double w =
          b == AUBIO_TEMPO_PHASE_BANDS - 1 ? AUBIO_TEMPO_PHASE_TOP_WEIGHT : 1.;
      vre += w * bre[b] / bsum[b];
      vim += w * bim[b] / bsum[b];
    }
  }
  /* the fundamental before the vote turns it, for the folded peak */
  hre[1] = re;
  him[1] = im;
  if (re * vre + im * vim < 0.) {
    re = -re;
    im = -im;
  }
  /* the strength of the phase, against its recent peak */
  strength = sqrt(re * re + im * im) / sum;
  o->phpeak *= o->phdecay;
  if (strength > o->phpeak)
    o->phpeak = strength;
  /* the angle is how far, in periods, the newest pulse is behind the
   * newest frame; the beat was heard latency frames before the detection
   * function showed it */
  ph = aubio_tempo_phase_peak(hre, him, atan2(im, re) / (2. * PI)) +
       f * (double)o->latency;
  ph = aubio_tempo_wrap_phase(ph);
  /* on the kick, when the low band pulses steadily near the phase */
  if (!o->nn && bsum[0] > 0. &&
      sqrt(bre[0] * bre[0] + bim[0] * bim[0]) >=
          AUBIO_TEMPO_PHASE_KICK_STEADY * bsum[0]) {
    double kick = atan2(bim[0], bre[0]) / (2. * PI) +
                  f * (double)(o->latency + o->kick_latency),
           e;
    e = kick - ph;
    e -= floor(e + .5);
    /* how far the kick lags the strongest pulse, while they are close */
    if (fabs(e) <= AUBIO_TEMPO_PHASE_PEAK_RANGE &&
        strength >= AUBIO_TEMPO_PHASE_UNSURE * o->phpeak) {
      o->kick_lag =
          o->kick_lag_alpha * o->kick_lag + (1. - o->kick_lag_alpha) * e;
    }
    if (fabs(e) <= AUBIO_TEMPO_PHASE_KICK_NEAR) {
      if (o->kick_lag < 0.)
        kick -= o->kick_lag;
      ph = aubio_tempo_wrap_phase(kick);
    }
  }
  ph = aubio_tempo_hold_phase(o, ph, (double)period,
                              strength < AUBIO_TEMPO_PHASE_UNSURE * o->phpeak);
  o->phase = (smpl_t)ph;
  if (o->phase >= 1)
    o->phase = 0;
  tmp = cos(2. * PI * ph);
  o->pulse = (smpl_t)(tmp > 0. ? tmp : 0.);
}

/* The beats are where the beat phase wraps, from just under 1 to just over
 * 0, at the point in the hop where the phase, rising steadily from its value
 * at the end of the last hop, reached 1. The beat tracker's comb chooses its
 * phase every step, from the detection function after the peak picker, and
 * the beats used to be extrapolated from it. On house the beat and the
 * off-beat (kick against open hi-hat) scored within a percent of each
 * other, and the phase the comb took at the one step the context-dependent
 * model started on was kept for the rest of the track: with fast_response,
 * a third of house grooves at 128 bpm were tracked on the off-beat (#121).
 * Without it, which step that was depended on where the music fell on the
 * 1.5 s step grid, so a second of digital silence or noise before the music
 * decided between the beat and the off-beat, and 0.5.0 decided differently
 * from 0.4.12 (#128). The phase weighs the raw detection function over 6 s,
 * and the kick wins there. A phase that steps back over the wrap and forward
 * again within half a period counts once. b->dropped is whether there was a
 * beat, but in silence. */
static smpl_t aubio_tempo_phase_beat(const aubio_tempo_t *o,
                                     aubio_tempo_beats_t *b, smpl_t prev,
                                     smpl_t ph, uint64_t *last) {
  smpl_t pos;
  uint64_t at;
  b->dropped = 0;
  /* a phase of 0 is no phase */
  if (prev <= 0 || ph <= 0 || (double)(ph - prev) >= -.5)
    return 0;
  pos = (1 - prev) / (ph + 1 - prev);
  if (!(o->holding && b == &o->told) &&
      aubio_tempo_beat_is_silent(o, b->period, pos)) {
    b->dropped = 1;
    return 0;
  }
  at = o->total_frames + (uint64_t)ROUND(pos * (smpl_t)o->hop_size);
  if (at > *last && (smpl_t)(at - *last) < b->period / 2)
    return 0;
  *last = at;
  /* where the beat is in this hop, in hops: 0 means no beat */
  return MAX(pos, (smpl_t)1e-6);
}

/* The phase reported, advanced by the time set with
 * aubio_tempo_set_phase_advance_s, in beats at the period held now. It moves
 * only what aubio_tempo_get_phase, aubio_tempo_get_pulse,
 * aubio_tempo_get_bar_position and the beats show: the phase the tracker
 * keeps, holds through fills and votes on is untouched. A phase of 0 stays
 * 0, no phase. With no advance, the phase is the tracker's, bit for bit. */
static void aubio_tempo_advance_phase(const aubio_tempo_t *o,
                                      aubio_tempo_beats_t *b, smpl_t pulse) {
  double ph, tmp;
  b->out_phase = b->phase;
  b->out_pulse = pulse;
  if (o->advance <= 0 || b->phase <= 0 || b->period <= 0)
    return;
  ph = (double)b->phase +
       (double)o->advance * (double)o->samplerate / (double)b->period;
  ph -= floor(ph);
  if (ph >= 1. || ph <= 0.)
    ph = 1e-6;
  b->out_phase = (smpl_t)ph;
  tmp = cos(2. * PI * ph);
  b->out_pulse = (smpl_t)(tmp > 0. ? tmp : 0.);
}

/* The beats of this hop, whose phase is phase at its end: returns the one
 * reported, as aubio_tempo_do() does. *beat is the one without the advance, on
 * which the bar is counted. */
static smpl_t aubio_tempo_find_beat(const aubio_tempo_t *o,
                                    aubio_tempo_beats_t *b, smpl_t phase,
                                    smpl_t pulse, smpl_t period, smpl_t *beat) {
  const smpl_t prev = b->phase, prev_out = b->out_phase;
  smpl_t pos;
  if (!b->resting)
    /* what was reported last, for a rest that begins in this hop */
    b->rest_period = b->period;
  b->phase = phase;
  b->period = period;
  aubio_tempo_advance_phase(o, b, pulse);
  pos = *beat = aubio_tempo_phase_beat(o, b, prev, phase, &b->last_beat);
  /* the beats reported, where the advanced phase wraps */
  if (o->advance > 0)
    pos = aubio_tempo_phase_beat(o, b, prev_out, b->out_phase, &b->last_out);
  else
    b->last_out = b->last_beat;
  b->was_beat = pos != 0;
  b->resting = !(o->holding && b == &o->told) && aubio_tempo_is_resting(o, b);
  return pos;
}

/* the band power of this hop, summed over the beat */
static void aubio_tempo_bar_hop(aubio_tempo_t *o) {
  uint_t b, j;
  for (b = 0; b < AUBIO_TEMPO_BAR_BANDS; b++) {
    double s = 0.;
    for (j = o->baredge[b]; j < o->baredge[b + 1]; j++) {
      double m = (double)o->fftgrain->norm[j];
      if (m > 0)
        s += m * m; /* also skips NaN */
    }
    o->barsum[b] += s;
  }
  o->barhops++;
}

/* the place in the bar of the last of nbeats beats: the downbeats sit in the slot
   with the most evidence */
static void aubio_tempo_bar_place(aubio_tempo_t *o) {
  uint_t k, best = 0;
  for (k = 1; k < o->barlen; k++)
    if (o->baracc[k] > o->baracc[best])
      best = k;
  if (o->nbeats > 0)
    o->bar_beat = (uint_t)((o->nbeats - 1 + o->barlen - best) % o->barlen);
}

/* a beat: the change of the band levels from the beat before is evidence
   that the beat before started a bar (the new part shows in the beat that
   follows it) */
static void aubio_tempo_bar_beat(aubio_tempo_t *o) {
  uint_t b, k;
  double cur[AUBIO_TEMPO_BAR_BANDS];
  for (b = 0; b < AUBIO_TEMPO_BAR_BANDS; b++) {
    cur[b] = 10. * log10(o->barsum[b] / MAX(o->barhops, 1) + 1e-10);
    o->barsum[b] = 0.;
  }
  o->barhops = 0;
  if (o->bar_cut) {
    /* only the end of this beat was heard, and nothing can be compared to it */
    o->bar_cut = 0;
    o->nbeats++;
    aubio_tempo_bar_place(o);
    return;
  }
  if (o->barprev_ok && o->nbeats > 0) {
    double ev = 0.;
    for (b = 0; b < AUBIO_TEMPO_BAR_BANDS; b++)
      ev += fabs(cur[b] - o->barprev[b]);
    ev /= AUBIO_TEMPO_BAR_BANDS;
    for (k = 0; k < o->barlen; k++)
      o->baracc[k] *= AUBIO_TEMPO_BAR_DECAY;
    o->baracc[(o->nbeats - 1) % o->barlen] += ev;
  }
  for (b = 0; b < AUBIO_TEMPO_BAR_BANDS; b++)
    o->barprev[b] = cur[b];
  o->barprev_ok = 1;
  o->nbeats++;
  aubio_tempo_bar_place(o);
}

/* a silence of more than a beat says nothing about the bar: neither its level nor
   the change to it and from it. So the evidence is that from before it, and the
   beats in it are only counted */
static void aubio_tempo_bar_forget_silence(aubio_tempo_t *o) {
  uint_t b;
  for (b = 0; b < AUBIO_TEMPO_BAR_BANDS; b++)
    o->barsum[b] = 0.;
  o->barhops = 0;
  o->barprev_ok = 0;
  o->bar_cut = 1;
  memcpy(o->baracc, o->hold_baracc, sizeof(o->baracc));
  aubio_tempo_bar_place(o);
}

/* "beatnn": the network's beat activation, mixed with the spectral flux.
 * The flux is divided by 4 times its running mean (a time constant of 100
 * hops) and capped at 1, so that both run from 0 to 1, and the earlier of
 * the two is delayed by the whole hops between their latencies to line up
 * with the other: the activation by 1 hop at 30000Hz with a window of 4096
 * and a hop of 500, the flux by 1 hop at 44100Hz with 1024 and 512. The network
 * alone gives the beat on the activation's peaks, which are sharp where the
 * music has one clear pulse; the flux adds the onsets the network scores
 * low. On the validation clips of GTZAN, Ballroom and Hainsworth and on
 * 40 Slakh2100 songs (beats from their MIDI), 0.3 of the flux raised the
 * beat F-measure of GTZAN from 0.771 to 0.791 with the first network of
 * this method and kept the others within 0.01; 0.5 lowered it on 12
 * Raveform tracks from 0.90 to 0.77. With the second network, 0.2 and 0.4
 * were within noise of 0.3 on the same clips; the current one keeps 0.3. */
static smpl_t aubio_tempo_nn_mix(aubio_tempo_t *o, smpl_t act) {
  uint_t k;
  smpl_t s;
  for (k = o->nndelay; k > 0; k--)
    o->nnhist[k] = o->nnhist[k - 1];
  o->nnhist[0] = act;
  aubio_specdesc_do(o->od, o->fftgrain, o->flux);
  s = o->flux->data[0];
  o->fluxmean = (smpl_t).99 * o->fluxmean + (smpl_t).01 * s;
  s = o->fluxmean > 0 ? s / (4 * o->fluxmean) : 0;
  if (s > 1)
    s = 1;
  for (k = o->fluxdelay; k > 0; k--)
    o->fluxhist[k] = o->fluxhist[k - 1];
  o->fluxhist[0] = s;
  return (1 - AUBIO_TEMPO_NN_FLUX) * o->nnhist[o->nndelay] +
         AUBIO_TEMPO_NN_FLUX * o->fluxhist[o->fluxdelay];
}

/* The place in the bar moves on with a beat, and the phase can then step back
 * over that beat, for a hop or more: the count goes back with it, or the
 * position would be nearly a whole beat ahead. counted is whether
 * aubio_tempo_bar_beat() counted a beat on this hop. */
static void aubio_tempo_bar_step_back(aubio_tempo_t *o, smpl_t prev,
                                      uint_t counted) {
  const double step = (double)(o->told.phase - prev);
  if (prev <= 0 || o->told.phase <= 0) {
    /* no phase before, or none now */
    o->bar_counted = 0;
    o->bar_back = 0;
  } else if (step > .5) {
    /* back over a beat. One that wasn't counted didn't move the bar on */
    o->bar_back = o->bar_counted;
  } else if (step < -.5) {
    /* over the next beat, or over the same one again */
    if (!o->bar_back)
      o->bar_counted = counted;
    o->bar_back = 0;
  }
}

/* The detection function of this hop and, every step hops, the period. Of every
 * method but "default", whose band tracker finds the period and the phase. */
static void aubio_tempo_detect(aubio_tempo_t *o, const fvec_t *input) {
  const uint_t winlen = o->winlen;
  const uint_t step = o->step;
  uint_t i;
  fvec_t *thresholded;
  if (!o->nn)
    aubio_tempo_band_flux(o);
  if (o->nn) {
    aubio_beatnn_do(o->nn, input);
    o->of->data[0] = aubio_tempo_nn_mix(o, aubio_beatnn_get_beat(o->nn));
  } else {
    aubio_specdesc_do(o->od, o->fftgrain, o->of);
  }
  /* execute every step hops */
  if (o->blockpos == (signed)step - 1) {
    /* check dfframe */
    aubio_beattracking_do(o->bt, o->dfframe, o->out);
    /* rotate dfframe */
    for (i = 0; i < winlen - step; i++)
      o->dfframe->data[i] = o->dfframe->data[i + step];
    for (i = winlen - step; i < winlen; i++)
      o->dfframe->data[i] = 0.;
    o->blockpos = -1;
  }
  o->blockpos++;
  aubio_peakpicker_do(o->pp, o->of, o->onset);
  thresholded = aubio_peakpicker_get_thresholded_input(o->pp);
  /* a huge threshold times the mean of very loud input still overflows: keep
   * the frame finite, as one infinity in it would fill the tracker's sums with
   * NaN for 6 s */
  o->dfframe->data[winlen - step + (uint_t)o->blockpos] =
      isfinite(thresholded->data[0]) ? thresholded->data[0] : 0;
}

/* The beat goes on in silence. A short stop in a song is part of its beat, and
 * after a long one the music is over. For the first beat of a silence what is
 * reported is the tracker's, as in music with silence between its sounds. Then,
 * where the beats would rest, they follow the phase and the period from before
 * the silence instead, until it has lasted for the time of
 * aubio_tempo_set_hold_s, and rest after that until it ends. The tracker may have
 * found another tempo or phase in the first beat: when it is ahead then, the
 * phase waits until the other has come to it, and never goes back. The tracker
 * goes on inside as if there were no hold, and its own beats, o->heard, are those that
 * aubio_sections_do() takes. With the sound, o->told is the tracker's again: a
 * beat within half a period of one that was assumed is the same one. */
static smpl_t aubio_tempo_run_on(aubio_tempo_t *o, smpl_t *beat) {
  const smpl_t period = aubio_tempo_tracked_period(o);
  const double silent = (double)o->silent_hops * o->hop_size;
  double phase, ahead;
  if (o->silent_hops <= 1) {
    o->holding = 0;
    o->held = 0;
    /* on the first silent hop o->told still is that of the hop before */
    o->hold_phase = (double)o->told.phase;
    o->hold_period = o->told.phase > 0 ? o->told.period : 0;
  }
  if (o->holding) {
    o->holding = silent <= o->hold * o->samplerate;
    o->held = !o->holding;
  } else if (!o->held && o->hold_period > 0 && silent > (double)period) {
    o->holding = silent <= o->hold * o->samplerate;
    o->hold_waits = o->told.phase > 0;
    if (!o->holding)
      /* they rest, and a longer hold doesn't start them again */
      o->hold_period = 0;
  }
  if (o->holding) {
    phase = o->hold_phase + silent / (double)o->hold_period;
    phase -= floor(phase);
    /* how far the phase was ahead of it */
    ahead = (double)o->told.phase - phase;
    ahead -= floor(ahead + .5);
    if (o->hold_waits && ahead > 0.)
      phase = (double)o->told.phase;
    else
      o->hold_waits = 0;
    if (phase <= 0. || (smpl_t)phase >= 1)
      phase = 1e-6; /* a phase of 0 is no phase */
    return aubio_tempo_find_beat(o, &o->told, (smpl_t)phase,
                                 (smpl_t)MAX(cos(2. * PI * phase), 0.),
                                 o->hold_period, beat);
  }
  if (o->held) {
    /* at rest, and ready for the tracker's phase of the next hop */
    o->told.phase = o->phase;
    o->told.period = period;
    aubio_tempo_advance_phase(o, &o->told, o->pulse);
    o->told.dropped = 1;
    o->told.was_beat = 0;
    o->told.resting = 1;
    o->told.rest_period = o->hold_period;
    *beat = 0;
    return 0;
  }
  return aubio_tempo_find_beat(o, &o->told, o->phase, o->pulse, period, beat);
}

/* The place in the bar at the beats reported. beat isn't 0 if one is in this hop,
 * without the advance; prev is their phase before it. */
static void aubio_tempo_follow_bar(aubio_tempo_t *o, smpl_t beat, smpl_t prev) {
  const uint_t learns = !o->holding && !o->held;
  uint_t counted = beat != 0;
  if (o->silent_hops == 1)
    memcpy(o->hold_baracc, o->baracc, sizeof(o->baracc));
  /* the bar has counted the beat that the phase is back before, also when it
   * comes to it more than half a period later, and it is reported again */
  if (o->bar_back)
    counted = 0;
  if (counted && learns)
    aubio_tempo_bar_beat(o);
  else if (counted)
    o->nbeats++;
  if (!learns)
    aubio_tempo_bar_forget_silence(o);
  if (o->held) {
    /* the next beat is a new one, wherever the phase is until then */
    o->bar_counted = 0;
    o->bar_back = 0;
  } else {
    aubio_tempo_bar_step_back(o, prev, counted);
  }
}

/* execute tempo detection function on iput buffer */
void aubio_tempo_do(aubio_tempo_t *o, const fvec_t *input, fvec_t *tempo) {
  const smpl_t prev_phase = o->told.phase;
  smpl_t pos, beat;
  o->heard.was_beat = 0;
  if (input->length < o->hop_size) {
    AUBIO_ERR("tempo: expected a block of at least %d samples, got %d\n",
              o->hop_size, input->length);
    tempo->data[0] = 0;
    return;
  }
  if (!o->told.resting)
    /* what was reported last, for a rest that begins in this hop */
    o->rest_bar_beat = aubio_tempo_get_bar_beat(o);
  if (o->reads_phase) {
    aubio_pvoc_do(o->pv, input, o->fftgrain);
  } else {
    aubio_pvoc_do_norm(o->pv, input, o->fftgrain);
  }
  aubio_tempo_bar_hop(o);
  /* a block with a value that no sound has is silence */
  if (!aubio_pvoc_is_valid(input->data, input->length) ||
      aubio_silence_detection(input, o->silence) == 1) {
    if (o->silent_hops < UINT_MAX)
      o->silent_hops++;
  } else {
    o->silent_hops = 0;
  }
  if (o->bands) {
    aubio_bandtracker_do(o->bands, o->fftgrain);
    o->of->data[0] = aubio_bandtracker_get_flux(o->bands);
    o->phase = aubio_bandtracker_get_phase(o->bands);
    o->pulse =
        o->phase > 0 ? (smpl_t)MAX(cos(2. * PI * (double)o->phase), 0.) : 0;
  } else {
    aubio_tempo_detect(o, input);
    /* with the period of this step, when it was just estimated */
    aubio_tempo_update_phase(o);
  }
  aubio_tempo_find_beat(o, &o->heard, o->phase, o->pulse,
                        aubio_tempo_tracked_period(o), &beat);
  pos = aubio_tempo_run_on(o, &beat);
  aubio_tempo_follow_bar(o, beat, prev_phase);
  if (pos != 0)
    o->tatum_beat = o->last_tatum = o->told.last_out;
  else if (o->told.dropped || o->told.out_phase <= 0)
    /* the beats have stopped, and the tatums wait for the next one */
    o->tatum_beat = 0;
  o->tatum = pos != 0 ? 2 : 0;
  tempo->data[0] = pos;
  o->total_frames += o->hop_size;
  return;
}

smpl_t aubio_tempo_get_activation(aubio_tempo_t *o) {
  return o->nn ? aubio_beatnn_get_beat(o->nn) : o->of->data[0];
}

smpl_t aubio_tempo_get_downbeat_activation(aubio_tempo_t *o) {
  return o->nn ? aubio_beatnn_get_downbeat(o->nn) : (smpl_t)0.;
}

uint_t aubio_tempo_get_bar_beat(aubio_tempo_t *o) {
  if (o->told.resting)
    return o->rest_bar_beat;
  if (o->advance > 0 && o->told.phase > 0)
    return (uint_t)FLOOR(aubio_tempo_get_bar_position(o));
  return (o->bar_beat + o->barlen - o->bar_back) % o->barlen;
}

smpl_t aubio_tempo_get_bar_position(aubio_tempo_t *o) {
  double pos, period;
  /* the beat that the phase is in */
  const uint_t beat = (o->bar_beat + o->barlen - o->bar_back) % o->barlen;
  if (o->told.resting)
    return (smpl_t)o->rest_bar_beat;
  /* the tracker's bar, at the advanced phase */
  if (o->advance > 0 && o->told.phase > 0) {
    period = (double)o->told.period;
    if (period > 0) {
      pos = (double)beat + (double)o->told.phase +
            (double)o->advance * (double)o->samplerate / period;
      pos = fmod(pos, (double)o->barlen);
      if (pos < 0 || pos >= (double)o->barlen)
        pos = 0;
      return (smpl_t)pos;
    }
  }
  return (smpl_t)beat + o->told.out_phase;
}

smpl_t aubio_tempo_get_bar_confidence(aubio_tempo_t *o) {
  uint_t k;
  double first = 0., second = 0.;
  for (k = 0; k < o->barlen; k++) {
    double a = o->baracc[k];
    if (a > first) {
      second = first;
      first = a;
    } else if (a > second)
      second = a;
  }
  return first > 0 ? (smpl_t)((first - second) / first) : (smpl_t)0.;
}

uint_t aubio_tempo_set_bar_length(aubio_tempo_t *o, uint_t beats) {
  uint_t k;
  if (beats < 2 || beats > AUBIO_TEMPO_BAR_MAX) {
    AUBIO_ERR("tempo: bar length %d is not between 2 and %d\n", beats,
              AUBIO_TEMPO_BAR_MAX);
    return AUBIO_FAIL;
  }
  o->barlen = beats;
  for (k = 0; k < AUBIO_TEMPO_BAR_MAX; k++)
    o->baracc[k] = o->hold_baracc[k] = 0.;
  o->bar_beat = 0;
  o->rest_bar_beat = 0;
  o->bar_counted = 0;
  o->bar_back = 0;
  o->nbeats = 0;
  return AUBIO_OK;
}

uint_t aubio_tempo_get_bar_length(aubio_tempo_t *o) { return o->barlen; }

/* the beats are reported the phase advance early: the time of the beat
 * itself is that much after the hop that reported it */
static sint_t aubio_tempo_advance_samples(aubio_tempo_t *o) {
  return (sint_t)ROUND(o->advance * (smpl_t)o->samplerate);
}

/* the time of the last beat reported, in samples: 0 when a negative delay
 * would put it before the start */
static int64_t aubio_tempo_last_time(aubio_tempo_t *o) {
  int64_t last = (int64_t)o->told.last_out + o->delay +
                 (int64_t)aubio_tempo_advance_samples(o);
  return MAX(last, 0);
}

uint_t aubio_tempo_get_last(aubio_tempo_t *o) {
  /* modulo 2^32, as the return type is 32 bit */
  return (uint_t)aubio_tempo_last_time(o);
}

smpl_t aubio_tempo_get_last_s(aubio_tempo_t *o) {
  /* from the 64-bit count, so it stays right past 2^32 samples */
  return (smpl_t)((double)aubio_tempo_last_time(o) / (double)o->samplerate);
}

uint_t aubio_tempo_heard_beat(const aubio_tempo_t *o) {
  return o->heard.was_beat;
}

smpl_t aubio_tempo_heard_bpm(const aubio_tempo_t *o) {
  return aubio_tempo_bpm_of(o, &o->heard);
}

void aubio_tempo_skip(aubio_tempo_t *o, uint64_t samples) {
  o->total_frames += samples;
}

smpl_t aubio_tempo_get_last_ms(aubio_tempo_t *o) {
  return aubio_tempo_get_last_s(o) * 1000;
}

uint_t aubio_tempo_set_delay(aubio_tempo_t *o, sint_t delay) {
  o->delay = delay;
  return AUBIO_OK;
}

/* delay is a time of which a second has per_s, called unit in the error */
static uint_t aubio_tempo_set_delay_time(aubio_tempo_t *o, smpl_t delay,
                                         smpl_t per_s, const char_t *unit) {
  smpl_t samples = ROUND(delay / per_s * (smpl_t)o->samplerate);
  /* NaN fails both comparisons. -INT_MIN is INT_MAX + 1, which, unlike
   * INT_MAX, a float holds exactly */
  if (!(samples >= (smpl_t)INT_MIN && samples < -(smpl_t)INT_MIN)) {
    AUBIO_ERR("tempo: delay should be finite and fit in 32 bits as samples,"
              " got %g %s\n",
              (double)delay, unit);
    return AUBIO_FAIL;
  }
  o->delay = (sint_t)samples;
  return AUBIO_OK;
}

uint_t aubio_tempo_set_delay_s(aubio_tempo_t *o, smpl_t delay) {
  return aubio_tempo_set_delay_time(o, delay, 1, "s");
}

uint_t aubio_tempo_set_delay_ms(aubio_tempo_t *o, smpl_t delay) {
  return aubio_tempo_set_delay_time(o, delay, 1000, "ms");
}

sint_t aubio_tempo_get_delay(aubio_tempo_t *o) { return o->delay; }

smpl_t aubio_tempo_get_delay_s(aubio_tempo_t *o) {
  return (smpl_t)o->delay / (smpl_t)o->samplerate;
}

smpl_t aubio_tempo_get_delay_ms(aubio_tempo_t *o) {
  return aubio_tempo_get_delay_s(o) * 1000;
}

uint_t aubio_tempo_set_silence(aubio_tempo_t *o, smpl_t silence) {
  if (!isfinite(silence)) {
    AUBIO_ERR("tempo: silence threshold should be finite, got %f\n",
              (double)silence);
    return AUBIO_FAIL;
  }
  o->silence = silence;
  return AUBIO_OK;
}

smpl_t aubio_tempo_get_silence(aubio_tempo_t *o) { return o->silence; }

uint_t aubio_tempo_set_threshold(aubio_tempo_t *o, smpl_t threshold) {
  if (!isfinite(threshold)) {
    AUBIO_ERR("tempo: peak-picking threshold should be finite, got %f\n",
              (double)threshold);
    return AUBIO_FAIL;
  }
  o->threshold = threshold;
  aubio_peakpicker_set_threshold(
      o->pp, MAX(-AUBIO_TEMPO_THRESHOLD_MAX,
                 MIN(o->threshold, AUBIO_TEMPO_THRESHOLD_MAX)));
  return AUBIO_OK;
}

smpl_t aubio_tempo_get_threshold(aubio_tempo_t *o) { return o->threshold; }

/* (Re)allocate the beat tracker and its buffers, which depend on the step:
 * 1 s with fast, 1.5 s without, see aubio_beattracking_set_fast_response.
 * On failure, also when the prior doesn't fit the length of the new window, the
 * tracker in place is kept. */
static uint_t aubio_tempo_new_tracker(aubio_tempo_t *o, uint_t fast) {
  /* length of observations, worth about 6 seconds: 512 frames at 44100Hz
   * with a hop of 512, the setting the beat tracker was tuned at, and the
   * same time at any other. It was the next power of two of 5.8 s, which
   * is anything from 5.8 to 11.6 s: 8.5 s at 30000/500, and a tempo change
   * was followed more slowly. A multiple of the number of steps in it, 6,
   * or 4 without fast. */
  uint_t div = fast ? 6 : 4;
  uint_t winlen =
      div * (uint_t)floor(
                512. / div * 512. / 44100. * o->samplerate / o->hop_size + .5);
  fvec_t *dfframe, *out;
  aubio_beattracking_t *bt;
  if (winlen < div)
    winlen = div;
  dfframe = new_fvec(winlen);
  out = new_fvec(winlen / div);
  bt = new_aubio_beattracking(winlen, o->hop_size, o->samplerate);
  if (!dfframe || !out || !bt ||
      (o->bt && aubio_beattracking_set_prior(
                    bt, aubio_beattracking_get_prior(o->bt),
                    aubio_beattracking_get_prior_width(o->bt)))) {
    if (dfframe)
      del_fvec(dfframe);
    if (out)
      del_fvec(out);
    if (bt)
      del_aubio_beattracking(bt);
    return AUBIO_FAIL;
  }
  aubio_beattracking_set_fast_response(bt, fast);
  if (o->bt)
    del_aubio_beattracking(o->bt);
  if (o->dfframe)
    del_fvec(o->dfframe);
  if (o->out)
    del_fvec(o->out);
  o->bt = bt;
  o->dfframe = dfframe;
  o->out = out;
  o->winlen = winlen;
  o->step = winlen / div;
  o->fast_response = fast;
  return AUBIO_OK;
}

uint_t aubio_tempo_set_hold_s(aubio_tempo_t *o, smpl_t seconds) {
  /* NaN fails both comparisons */
  if (!(seconds >= 0 && seconds <= AUBIO_TEMPO_HOLD_MAX)) {
    AUBIO_ERR("tempo: hold should be from 0 to %d s, got %g\n",
              AUBIO_TEMPO_HOLD_MAX, (double)seconds);
    return AUBIO_FAIL;
  }
  o->hold = (double)seconds;
  return AUBIO_OK;
}

smpl_t aubio_tempo_get_hold_s(const aubio_tempo_t *o) {
  return (smpl_t)o->hold;
}

uint_t aubio_tempo_is_holding(const aubio_tempo_t *o) { return o->holding; }

smpl_t aubio_tempo_get_phase(aubio_tempo_t *o) {
  return o->told.resting ? 0 : o->told.out_phase;
}

smpl_t aubio_tempo_get_pulse(aubio_tempo_t *o) {
  return o->told.resting ? 0 : o->told.out_pulse;
}

/* advance is a time of which a second has per_s, called unit in the error */
static uint_t aubio_tempo_set_phase_advance_time(aubio_tempo_t *o,
                                                 smpl_t advance, smpl_t per_s,
                                                 const char_t *unit) {
  smpl_t seconds = advance / per_s;
  if (!(seconds >= 0 &&
        (double)seconds <= AUBIO_TEMPO_PHASE_ADVANCE_MAX + 1e-6)) {
    AUBIO_ERR("tempo: phase advance %g %s is not between 0 and %g %s\n",
              (double)advance, unit,
              AUBIO_TEMPO_PHASE_ADVANCE_MAX * (double)per_s, unit);
    return AUBIO_FAIL;
  }
  o->advance = seconds;
  return AUBIO_OK;
}

uint_t aubio_tempo_set_phase_advance_s(aubio_tempo_t *o, smpl_t advance) {
  return aubio_tempo_set_phase_advance_time(o, advance, 1, "s");
}

uint_t aubio_tempo_set_phase_advance_ms(aubio_tempo_t *o, smpl_t advance) {
  return aubio_tempo_set_phase_advance_time(o, advance, 1000, "ms");
}

smpl_t aubio_tempo_get_phase_advance_s(aubio_tempo_t *o) { return o->advance; }

smpl_t aubio_tempo_get_phase_advance_ms(aubio_tempo_t *o) {
  return o->advance * 1000;
}

uint_t aubio_tempo_set_fast_response(aubio_tempo_t *o, uint_t fast) {
  fast = fast ? 1 : 0;
  if (fast == o->fast_response)
    return AUBIO_OK;
  /* the buffers depend on the step: only before the first hop */
  if (o->total_frames != 0) {
    AUBIO_ERR("tempo: fast response can only be changed before the first block"
              " of input\n");
    return AUBIO_FAIL;
  }
  if (aubio_tempo_new_tracker(o, fast) != AUBIO_OK)
    return AUBIO_FAIL;
  if (o->bands)
    aubio_bandtracker_set_fast(o->bands, fast);
  return AUBIO_OK;
}

uint_t aubio_tempo_get_fast_response(aubio_tempo_t *o) {
  return o->fast_response;
}

/* Allocate memory for an tempo detection */
aubio_tempo_t *new_aubio_tempo(const char_t *tempo_mode, uint_t buf_size,
                               uint_t hop_size, uint_t samplerate) {
  aubio_tempo_t *o = AUBIO_NEW(aubio_tempo_t);
  const char_t *specdesc_func;

  if (!o) {
    return NULL;
  }

  o->samplerate = samplerate;
  // check parameters are valid
  if (tempo_mode == NULL) {
    AUBIO_ERR("tempo: can not use NULL for the tempo method\n");
    goto beach;
  } else if ((sint_t)hop_size < 1) {
    AUBIO_ERR("tempo: got hop size %d, but can not be < 1\n", hop_size);
    goto beach;
  } else if ((sint_t)buf_size < 2) {
    AUBIO_ERR("tempo: got window size %d, but can not be < 2\n", buf_size);
    goto beach;
  } else if (buf_size < hop_size) {
    AUBIO_ERR("tempo: hop size (%d) is larger than window size (%d)\n",
              hop_size, buf_size);
    goto beach;
  } else if ((sint_t)samplerate < 1) {
    AUBIO_ERR("tempo: samplerate (%d) can not be < 1\n", samplerate);
    goto beach;
  } else if (6. * samplerate / hop_size > INT_MAX) {
    // the longest vectors below hold 6 s of hops
    AUBIO_ERR("tempo: samplerate (%d) is too high for hop size %d\n",
              samplerate, hop_size);
    goto beach;
  }

  o->threshold = (smpl_t)0.3;
  o->silence = -90.;
  o->delay = 0;
  o->hold = AUBIO_TEMPO_HOLD;
  o->hop_size = hop_size;
  o->fftgrain = new_cvec(buf_size);
  o->pv = new_aubio_pvoc(buf_size, hop_size);
  o->pp = new_aubio_peakpicker();
  if (!o->pp)
    goto beach;
  aubio_peakpicker_set_threshold(o->pp, o->threshold);
  specdesc_func = tempo_mode;
  if (strcmp(tempo_mode, "default") == 0 || strcmp(tempo_mode, "beatnn") == 0)
    specdesc_func = "specflux";
  if (strcmp(tempo_mode, "default") == 0) {
    o->bands = new_aubio_bandtracker(buf_size, hop_size, samplerate);
    if (!o->bands)
      goto beach;
  }
  if (strcmp(tempo_mode, "beatnn") == 0) {
    /* the beat activation network, mixed with the spectral flux */
    o->nn = new_aubio_beatnn(hop_size, samplerate);
    if (!o->nn)
      goto beach;
  }
  o->od = new_aubio_specdesc(specdesc_func, buf_size);
  o->latency =
      aubio_tempo_latency(specdesc_func, buf_size, hop_size) / (smpl_t)hop_size;
  if (o->nn) {
    /* whichever of the activation and the flux comes earlier is delayed
     * by the whole hops between their latencies, to line up with the
     * other */
    smpl_t nnlat = aubio_beatnn_get_latency(o->nn);
    smpl_t d = FLOOR(o->latency - nnlat + (smpl_t).5);
    if (d > AUBIO_TEMPO_NN_DELAY_MAX)
      d = AUBIO_TEMPO_NN_DELAY_MAX;
    if (d < -AUBIO_TEMPO_NN_DELAY_MAX)
      d = -AUBIO_TEMPO_NN_DELAY_MAX;
    o->nndelay = d > 0 ? (uint_t)d : 0;
    o->fluxdelay = d < 0 ? (uint_t)(-d) : 0;
    o->latency = nnlat + (smpl_t)o->nndelay;
    o->flux = new_fvec(1);
    if (!o->flux)
      goto beach;
  }
  o->of = new_fvec(1);
  o->onset = new_fvec(1);
  {
    /* 6 s of detection function for the phase */
    uint_t phlen = (uint_t)floor(6. * samplerate / hop_size + .5), i;
    if (phlen < 2)
      phlen = 2;
    o->phdf = new_fvec(phlen);
    o->phwin = new_fvec(phlen);
    if (!o->phdf || !o->phwin)
      goto beach;
    for (i = 0; i < phlen; i++) {
      double s = sin(.5 * PI * (phlen - 1. - i) / (phlen - 1.));
      o->phwin->data[i] = (smpl_t)(s * s);
    }
    o->phalpha = (smpl_t)exp(-(double)hop_size / samplerate);
    o->kick_latency =
        (smpl_t)(AUBIO_TEMPO_PHASE_KICK_LATENCY * samplerate / hop_size);
    o->kick_lag_alpha =
        exp(-(double)hop_size / (AUBIO_TEMPO_PHASE_KICK_LAG_TIME * samplerate));
    o->phdecay =
        exp(-(double)hop_size / (AUBIO_TEMPO_PHASE_PEAK_DECAY * samplerate));
    for (i = 0; i < AUBIO_TEMPO_PHASE_BANDS; i++) {
      o->phbdf[i] = new_fvec(phlen);
      if (!o->phbdf[i])
        goto beach;
    }
    o->phmag = new_fvec(buf_size / 2 + 1);
    if (!o->phmag)
      goto beach;
    /* the first bin of each band, then the number of bins */
    o->phedge[0] = 0;
    o->phedge[3] = buf_size / 2 + 1;
    /* limited before the conversion: with a window of many seconds an edge
     * does not fit a uint_t */
    o->phedge[1] = (uint_t)MIN(
        floor(AUBIO_TEMPO_PHASE_EDGE_LOW * buf_size / samplerate + .5),
        (double)o->phedge[3]);
    o->phedge[2] = (uint_t)MIN(
        floor(AUBIO_TEMPO_PHASE_EDGE_HIGH * buf_size / samplerate + .5),
        (double)o->phedge[3]);
  }
  /* fast_response is on by default: see aubio_tempo_set_fast_response */
  if (aubio_tempo_new_tracker(o, 1) != AUBIO_OK)
    goto beach;
  if (!o->dfframe || !o->fftgrain || !o->out || !o->pv || !o->pp || !o->od ||
      !o->of || !o->bt || !o->onset)
    goto beach;
  o->reads_phase = aubio_specdesc_reads_phase(o->od);
  o->tatum_signature = 4;
  {
    uint_t b, nbins = buf_size / 2 + 1;
    for (b = 0; b <= AUBIO_TEMPO_BAR_BANDS; b++) {
      o->baredge[b] = (uint_t)MIN(
          floor(aubio_tempo_bar_edges[b] * buf_size / samplerate + .5),
          (double)nbins);
    }
    o->barlen = 4;
  }
  aubio_tempo_reset(o);
  return o;

beach:
  del_aubio_tempo(o);
  return NULL;
}

smpl_t aubio_tempo_get_bpm(aubio_tempo_t *o) {
  return aubio_tempo_bpm_of(o, &o->told);
}

smpl_t aubio_tempo_get_period(aubio_tempo_t *o) {
  return aubio_tempo_period_of(&o->told);
}

smpl_t aubio_tempo_get_period_s(aubio_tempo_t *o) {
  return aubio_tempo_get_period(o) / (smpl_t)o->samplerate;
}

uint_t aubio_tempo_set_prior(aubio_tempo_t *o, smpl_t centre_bpm,
                             smpl_t width) {
  if (aubio_beattracking_set_prior(o->bt, centre_bpm, width) != AUBIO_OK)
    return AUBIO_FAIL;
  if (o->bands)
    aubio_bandtracker_set_prior(o->bands, centre_bpm, width);
  return AUBIO_OK;
}

smpl_t aubio_tempo_get_prior(aubio_tempo_t *o) {
  return aubio_beattracking_get_prior(o->bt);
}

smpl_t aubio_tempo_get_prior_width(aubio_tempo_t *o) {
  return aubio_beattracking_get_prior_width(o->bt);
}

smpl_t aubio_tempo_get_confidence(aubio_tempo_t *o) {
  if (o->holding || o->told.resting)
    return 0;
  return o->bands ? aubio_bandtracker_get_confidence(o->bands)
                  : aubio_beattracking_get_confidence(o->bt);
}

uint_t aubio_tempo_was_tatum(aubio_tempo_t *o) {
  double tatum, n, since;
  const smpl_t period = o->told.period;
  /* already answered for this hop */
  if (o->tatum != 0)
    return o->tatum;
  /* none before the first beat, or after the beats have stopped */
  if (!(period > 0) || o->tatum_signature < 2 || o->tatum_beat == 0)
    return 0;
  /* each tatum is counted from the beat, so that no lateness adds up: the
   * latest one before the end of this hop */
  tatum = (double)period / o->tatum_signature;
  n = floor((double)(o->total_frames - o->tatum_beat) / tatum);
  /* the place of a beat, which reports itself: the tatum before it */
  if (fmod(n, o->tatum_signature) == 0)
    n -= 1;
  /* at most 2^63 samples, so that it converts after any skip */
  since = MIN(n * tatum, 9223372036854775808.);
  /* in silence, as aubio_tempo_beat_is_silent(): how long it is from the start
   * of the first silent hop to the tatum */
  if (!o->holding && o->silent_hops > 0 &&
      since - (double)(o->total_frames - o->tatum_beat) +
              (double)o->silent_hops * o->hop_size >
          (double)period)
    return 0;
  /* reported already? By its time and not by its number, as the period and
   * the signature may have changed since */
  if (since - (double)(o->last_tatum - o->tatum_beat) > tatum / 2) {
    o->last_tatum = o->tatum_beat + (uint64_t)(since + .5);
    o->tatum = 1;
  }
  return o->tatum;
}

smpl_t aubio_tempo_get_last_tatum(aubio_tempo_t *o) {
  /* last_tatum is counted as told.last_out: see aubio_tempo_get_last */
  return (smpl_t)((double)o->last_tatum + (double)o->delay +
                  (double)aubio_tempo_advance_samples(o));
}

uint_t aubio_tempo_set_tatum_signature(aubio_tempo_t *o, uint_t signature) {
  if (signature < 1 || signature > 64) {
    AUBIO_ERR("tempo: tatum signature %u is not between 1 and 64\n", signature);
    return AUBIO_FAIL;
  } else {
    o->tatum_signature = signature;
    return AUBIO_OK;
  }
}

uint_t aubio_tempo_get_tatum_signature(const aubio_tempo_t *o) {
  return o->tatum_signature;
}

void aubio_tempo_reset(aubio_tempo_t *o) {
  uint_t i;
  aubio_specdesc_reset(o->od);
  aubio_pvoc_reset(o->pv);
  aubio_peakpicker_reset(o->pp);
  aubio_beattracking_reset(o->bt);
  if (o->bands)
    aubio_bandtracker_reset(o->bands);
  if (o->nn)
    aubio_beatnn_reset(o->nn);
  fvec_zeros(o->of);
  fvec_zeros(o->dfframe);
  fvec_zeros(o->out);
  fvec_zeros(o->onset);
  o->blockpos = 0;
  /* the time, the beats and the tatums */
  o->total_frames = 0;
  memset(&o->heard, 0, sizeof(o->heard));
  memset(&o->told, 0, sizeof(o->told));
  o->holding = 0;
  o->held = 0;
  o->hold_phase = 0;
  o->hold_period = 0;
  o->hold_waits = 0;
  o->last_tatum = 0;
  o->tatum_beat = 0;
  o->tatum = 0;
  o->silent_hops = 0;
  o->rest_bar_beat = 0;
  /* the phase */
  fvec_zeros(o->phdf);
  o->phpos = 0;
  o->phmean = 0;
  o->kick_lag = 0;
  for (i = 0; i < AUBIO_TEMPO_PHASE_BANDS; i++) {
    fvec_zeros(o->phbdf[i]);
    o->phbmean[i] = 0;
    o->phflux[i] = 0;
  }
  fvec_zeros(o->phmag);
  o->phpeak = 0;
  o->phase = 0;
  o->pulse = 0;
  o->anchor = 0;
  o->anchor_period = 0;
  o->strayed = 0;
  /* the bar */
  for (i = 0; i < AUBIO_TEMPO_BAR_BANDS; i++) {
    o->barsum[i] = 0;
    o->barprev[i] = 0;
  }
  o->barhops = 0;
  o->barprev_ok = 0;
  for (i = 0; i < AUBIO_TEMPO_BAR_MAX; i++)
    o->baracc[i] = o->hold_baracc[i] = 0;
  o->nbeats = 0;
  o->bar_counted = 0;
  o->bar_back = 0;
  o->bar_beat = 0;
  o->bar_cut = 0;
  /* "beatnn" */
  o->fluxmean = 0;
  for (i = 0; i <= AUBIO_TEMPO_NN_DELAY_MAX; i++) {
    o->nnhist[i] = 0;
    o->fluxhist[i] = 0;
  }
}

void del_aubio_tempo(aubio_tempo_t *o) {
  if (!o)
    return;
  if (o->od)
    del_aubio_specdesc(o->od);
  if (o->bt)
    del_aubio_beattracking(o->bt);
  if (o->pp)
    del_aubio_peakpicker(o->pp);
  if (o->pv)
    del_aubio_pvoc(o->pv);
  if (o->out)
    del_fvec(o->out);
  if (o->of)
    del_fvec(o->of);
  if (o->fftgrain)
    del_cvec(o->fftgrain);
  if (o->dfframe)
    del_fvec(o->dfframe);
  if (o->onset)
    del_fvec(o->onset);
  if (o->phdf)
    del_fvec(o->phdf);
  if (o->phwin)
    del_fvec(o->phwin);
  {
    uint_t b;
    for (b = 0; b < AUBIO_TEMPO_PHASE_BANDS; b++)
      if (o->phbdf[b])
        del_fvec(o->phbdf[b]);
  }
  if (o->phmag)
    del_fvec(o->phmag);
  if (o->bands)
    del_aubio_bandtracker(o->bands);
  if (o->nn)
    del_aubio_beatnn(o->nn);
  if (o->flux)
    del_fvec(o->flux);
  AUBIO_FREE(o);
}
