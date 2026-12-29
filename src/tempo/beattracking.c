/*
  Copyright (C) 2005-2009 Matthew Davies and Paul Brossier <piem@aubio.org>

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
#include "mathutils.h"
#include "tempo/beattracking.h"

/** define to 1 to print out tracking difficulties */
#define AUBIO_BEAT_WARNINGS 0

/* A detection function frame whose largest value reaches this is scaled
 * below it, so that the sums made of its squares stay finite: a huge
 * peak-picking threshold, or very loud input, gets there. With M the largest
 * value and N = winlen, which is below 2^31, the autocorrelation sums up to
 * N products of at most M^2, and the context dependent comb adds up to 24 of
 * its values, which get_confidence then sums over N / 4 lags: below
 * 6 N M^2 < 2^34 M^2, which fits a float (up to 2^128) for M < 2^47. The
 * periods, phases and the confidence are all ratios, so the scale does not
 * show in them, and a power of two does not round. */
#define AUBIO_BEAT_FRAME_LIMIT ((smpl_t)140737488355328.) /* 2^47 */

uint_t fvec_gettimesig(fvec_t *acf, uint_t acflen, uint_t gp);
void aubio_beattracking_checkstate(aubio_beattracking_t *bt);

struct _aubio_beattracking_t {
  /** length of one tempo detection function sample, in audio samples */
  uint_t hop_size;
  uint_t samplerate; /** samplerate of the original signal */
  fvec_t *rwv;       /** rayleigh weighting for beat period in general model */
  fvec_t *dfwv; /** exponential weighting for beat alignment in general model */
  /** gaussian weighting for beat period in context dependant model */
  fvec_t *gwv;
  /** gaussian weighting for beat alignment in context dependant model */
  fvec_t *phwv;
  fvec_t *dfrev; /** reversed onset detection function */
  /** vector for autocorrelation function (of current detection function
   * frame) */
  fvec_t *acf;
  fvec_t *acfout; /** store result of passing acf through s.i.c.f.b. */
  fvec_t *phout;
  /** time signature of input, set to zero until context dependent model
   * activated */
  uint_t timesig;
  uint_t step;
  smpl_t rayparam; /** Rayleigh parameter */
  smpl_t lastbeat;
  sint_t counter;
  uint_t flagstep;
  smpl_t g_var;
  smpl_t gp;
  smpl_t bp;
  smpl_t rp;
  smpl_t rp1;
  smpl_t rp2;
  smpl_t prior_bpm;   /** centre of the tempo prior, in bpm */
  smpl_t prior_width; /** width of the tempo prior, 1 for the Rayleigh */
  fvec_t *acfwin; /** half-Hann recency weighting of the detection function */
  fvec_t *dfweighted;   /** detection function frame, recency weighted */
  uint_t fast_response; /** step of a sixth of winlen, recency weighted acf */
};

/* Weight the periods with a Rayleigh distribution whose mode is the prior's
 * centre, as a number of frames. Element i of the filterbank is lag i, but
 * is weighted as lag i + 1, so the prior peaks one frame short of its
 * centre: by default at 124.1 bpm at 30000Hz with a hop of 500, 122.8 bpm at
 * 44100/512. Weighting lag i as i lowered the share of tempos found within
 * 4% (0.626 to 0.612 on 160 synthetic tracks at 30000/500), so it is kept
 * until the prior is tuned again. A width other than 1 raises the Rayleigh,
 * scaled to peak at 1, to the power 1 / width^2: its mode stays at the
 * centre, and it is narrower below 1 and wider above. */
static void aubio_beattracking_set_rwv(aubio_beattracking_t *p) {
  uint_t i;
  const double rayparam = (double)p->rayparam;
  const double width = (double)p->prior_width;
  for (i = 0; i < p->rwv->length; i++) {
    double w =
        ((i + 1.) / SQR(rayparam)) * exp((-SQR(i + 1.) / (2. * SQR(rayparam))));
    if (width != 1.) {
      w = pow(w * rayparam * exp(.5), 1. / SQR(width));
    }
    p->rwv->data[i] = (smpl_t)w;
  }
}

aubio_beattracking_t *new_aubio_beattracking(uint_t winlen, uint_t hop_size,
                                             uint_t samplerate) {

  aubio_beattracking_t *p = AUBIO_NEW(aubio_beattracking_t);

  if (!p) {
    return NULL;
  }

  uint_t i = 0;
  /* default value for rayleigh weighting - sets preferred tempo to 120bpm */
  const double rayparam = 60. * samplerate / 120. / hop_size;
  const double dfwvnorm = exp((log(2.0) / rayparam) * (winlen + 2));
  /* length over which beat period is found [128] */
  uint_t laglen = winlen / 4;
  /* step increment, in detection function samples: a quarter of the
   * window, 1.5 s, or a sixth with fast_response, see
   * aubio_beattracking_set_fast_response */
  uint_t step = winlen / 4;

  p->hop_size = hop_size;
  p->samplerate = samplerate;
  p->lastbeat = 0;
  p->counter = 0;
  p->flagstep = 0;
  p->g_var = (smpl_t)3.901; // constthresh empirically derived!
  p->rp = 1;
  p->gp = 0;

  p->rayparam = (smpl_t)rayparam;
  p->step = step;
  p->rwv = new_fvec(laglen);
  p->gwv = new_fvec(laglen);
  p->dfwv = new_fvec(winlen);
  p->dfrev = new_fvec(winlen);
  p->acf = new_fvec(winlen);
  p->acfout = new_fvec(laglen);
  p->phwv = new_fvec(2 * laglen);
  p->phout = new_fvec(winlen);
  p->acfwin = new_fvec(winlen);
  p->dfweighted = new_fvec(winlen);
  if (!p->rwv || !p->gwv || !p->dfwv || !p->dfrev || !p->acf || !p->acfout ||
      !p->phwv || !p->phout || !p->acfwin || !p->dfweighted) {
    del_aubio_beattracking(p);
    return NULL;
  }
  p->fast_response = 0;

  p->timesig = 0;

  /* half-Hann recency weighting, from 0 for the oldest frame to 1 for the
   * newest, applied before the autocorrelation: the period then follows a
   * tempo change without waiting for it to fill half the window. This is
   * the window librosa's tempogram applies to each autocorrelation frame,
   * made causal. */
  for (i = 0; i < winlen; i++) {
    double s = winlen > 1 ? sin(.5 * PI * i / (winlen - 1.)) : 1.;
    p->acfwin->data[i] = (smpl_t)(s * s);
  }

  /* exponential weighting, dfwv = 0.5 when i =  43. It weighs the teeth
   * of the phase comb by how many beat periods back they are, see
   * aubio_beattracking_do */
  for (i = 0; i < winlen; i++) {
    p->dfwv->data[i] =
        (smpl_t)(exp((log(2.0) / rayparam) * (i + 1)) / dfwvnorm);
  }

  p->prior_bpm = 120.;
  p->prior_width = 1.;
  aubio_beattracking_set_rwv(p);

  return p;
}

void del_aubio_beattracking(aubio_beattracking_t *p) {
  if (!p)
    return;
  del_fvec(p->rwv);
  del_fvec(p->gwv);
  del_fvec(p->dfwv);
  del_fvec(p->dfrev);
  del_fvec(p->acf);
  del_fvec(p->acfout);
  del_fvec(p->phwv);
  del_fvec(p->phout);
  del_fvec(p->acfwin);
  del_fvec(p->dfweighted);
  AUBIO_FREE(p);
}

void aubio_beattracking_do(aubio_beattracking_t *bt, const fvec_t *dfframe,
                           fvec_t *output) {

  uint_t i, k;
  uint_t step = bt->step;
  uint_t laglen = bt->rwv->length;
  uint_t winlen = bt->dfwv->length;
  uint_t maxindex = 0;
  // number of harmonics in shift invariant comb filterbank
  uint_t numelem = 4;

  smpl_t phase; // beat alignment (step - lastbeat)
  smpl_t beat;  // beat position
  smpl_t bp;    // beat period
  uint_t a, b;  // used to build shift invariant comb filterbank
  uint_t kmax;  // number of elements used to find beat phase

  smpl_t largest = 0, scale = 1;

  /* everything below reads and writes winlen values */
  if (dfframe->length != winlen) {
    AUBIO_ERR("beattracking: expected a frame of %d, got %d\n", winlen,
              dfframe->length);
    fvec_zeros(output);
    return;
  }

  /* copy dfframe and revert, the most recent value first */
  fvec_copy(dfframe, bt->dfrev);
  fvec_rev(bt->dfrev);

  for (i = 0; i < winlen; i++) {
    largest = MAX(largest, ABS(bt->dfrev->data[i]));
  }
  if (largest >= AUBIO_BEAT_FRAME_LIMIT && isfinite(largest)) {
    int exponent;
    frexp((double)largest, &exponent);
    scale = (smpl_t)ldexp(1., 47 - exponent);
    fvec_mul(bt->dfrev, scale);
  }

  /* compute autocorrelation function, of the recency weighted frame */
  if (bt->fast_response) {
    /* nothing new since the last step (digital silence): keep the period,
     * and predict no beats. Weighted towards the newest frames, the
     * autocorrelation would otherwise come from whatever little of the
     * music is left at the faded oldest end of the window: 140 bpm read
     * 127 bpm a few seconds into silence. */
    for (i = winlen - step; i < winlen; i++) {
      if (dfframe->data[i] != 0)
        break;
    }
    if (i == winlen) {
      fvec_zeros(output);
      return;
    }
    fvec_weighted_copy(dfframe, bt->acfwin, bt->dfweighted);
    if (scale != 1)
      fvec_mul(bt->dfweighted, scale);
    aubio_autocorr(bt->dfweighted, bt->acf);
  } else if (scale != 1) {
    fvec_copy(dfframe, bt->dfweighted);
    fvec_mul(bt->dfweighted, scale);
    aubio_autocorr(bt->dfweighted, bt->acf);
  } else {
    aubio_autocorr(dfframe, bt->acf);
  }

  /* if timesig is unknown, use metrically unbiased version of filterbank */
  if (!bt->timesig) {
    numelem = 4;
  } else {
    numelem = bt->timesig;
  }

  /* first and last output values are left intentionally as zero */
  fvec_zeros(bt->acfout);

  /* compute shift invariant comb filterbank: element i sums the
   * autocorrelation around lags i, 2i, .. numelem * i. The a-th tooth was
   * acf[a * i .. a * i + 2a - 2], centred on lag a * i + a - 1, not a * i:
   * the periods found were 0.5 to 0.75 frames short, a tempo 2% too fast
   * at 44100/512 and 3% at 30000/500, and the beats extrapolated from
   * them drifted onto the off-beats within each step. Each tooth now
   * spans a * i - a .. a * i + a: one frame wider on each side, so that
   * a period that is not a whole number of frames, whose onsets fall
   * alternately in two neighbouring lags, is not found weaker than its
   * double (160 bpm at 30000/500 is 22.5 frames). */
  for (i = 1; i < laglen - 1; i++) {
    for (a = 1; a <= numelem; a++) {
      for (b = 0; b <= 2 * a; b++) {
        bt->acfout->data[i] +=
            bt->acf->data[i * a + b - a] / (smpl_t)(2 * a + 1);
      }
    }
  }
  /* apply Rayleigh weight */
  fvec_weight(bt->acfout, bt->rwv);

  /* find non-zero Rayleigh period */
  maxindex = fvec_max_elem(bt->acfout);
  /* nothing periodic (digital silence): keep the last period instead of
   * falling back to the 120 bpm prior, and predict no beats */
  if (bt->acfout->data[maxindex] <= 0) {
    fvec_zeros(output);
    return;
  }
  if (maxindex > 0 && maxindex < bt->acfout->length - 1) {
    bt->rp = fvec_quadratic_peak_pos(bt->acfout, maxindex);
  } else {
    bt->rp = bt->rayparam;
  }

  /* activate biased filterbank */
  aubio_beattracking_checkstate(bt);
#if 0 // debug metronome mode
  bt->bp = 36.9142;
#endif
  bp = bt->bp;
  /* end of biased filterbank */

  /* no period. Infinity or NaN in the frame can leave bp NaN, which has no
   * integer to convert to below: drop it, the next frame finds a new one */
  if (!(bp > 0)) {
    bt->bp = 0;
    fvec_zeros(output);
    return;
  }

  /* deliberate integer operation, could be set to 3 max eventually */
  kmax = (uint_t)FLOOR((smpl_t)winlen / bp);

  /* initialize output */
  fvec_zeros(bt->phout);
  for (i = 0; (smpl_t)i < bp; i++) {
    for (k = 0; k < kmax; k++) {
      uint_t lag = (uint_t)ROUND(bp * (smpl_t)k);
      uint_t idx = i + lag;
      /* weigh each tooth by how many beat periods back it is, the same
       * for every phase i. Weighing each frame by its own age, as before,
       * favoured the more recent of two phases half a beat apart by up to
       * 2^(bp / 2 / rayparam), 1.45 at 110 bpm: enough for the off-beat
       * hi-hats to win over the beats. */
      if (idx < bt->dfrev->length)
        bt->phout->data[i] +=
            bt->dfrev->data[idx] * bt->dfwv->data[winlen - 1 - lag];
#if AUBIO_BEAT_WARNINGS
      else
        AUBIO_WRN("[tempo] out of bounds index %d", idx);
#endif
    }
  }
  fvec_weight(bt->phout, bt->phwv);

  /* find Rayleigh period */
  maxindex = fvec_max_elem(bt->phout);
  if (maxindex >= winlen - 1) {
#if AUBIO_BEAT_WARNINGS
    AUBIO_WRN("no idea what this groove's phase is\n");
#endif /* AUBIO_BEAT_WARNINGS */
    phase = (smpl_t)step - bt->lastbeat;
  } else {
    phase = fvec_quadratic_peak_pos(bt->phout, maxindex);
  }
  /* take back one frame delay */
  phase += 1;
#if 0 // debug metronome mode
  phase = step - bt->lastbeat;
#endif

  /* reset output */
  fvec_zeros(output);

  i = 1;
  beat = bp - phase;

  // AUBIO_DBG ("bp: %f, phase: %f, lastbeat: %f, step: %d, winlen: %d\n",
  //    bp, phase, bt->lastbeat, step, winlen);

  /* the next beat will be earlier than 60% of the tempo period
    skip this one */
  if (((smpl_t)step - bt->lastbeat - phase) < -(smpl_t)0.40 * bp) {
#if AUBIO_BEAT_WARNINGS
    AUBIO_WRN("back off-beat error, skipping this beat\n");
#endif /* AUBIO_BEAT_WARNINGS */
    beat += bp;
  }

  /* start counting the beats */
  while (beat + bp < 0) {
    beat += bp;
  }

  /* output holds the count and at most output->length - 1 beats: with a
   * small step (a hop of a quarter of the samplerate or more) and a short
   * period, more beats fall in one step than it has room for. Keep
   * counting them, for lastbeat, but store only those that fit. */
  if (beat >= 0) {
    // AUBIO_DBG ("beat: %d, %f, %f\n", i, bp, beat);
    if (i < output->length) {
      output->data[i] = beat;
      i++;
    }
  }

  while (beat + bp <= (smpl_t)step) {
    beat += bp;
    // AUBIO_DBG ("beat: %d, %f, %f\n", i, bp, beat);
    if (i < output->length) {
      output->data[i] = beat;
      i++;
    }
  }

  bt->lastbeat = beat;
  /* store the number of beats in this frame as the first element */
  output->data[0] = (smpl_t)i;
}

uint_t fvec_gettimesig(fvec_t *acf, uint_t acflen, uint_t gp) {
  sint_t k = 0;
  smpl_t three_energy = 0., four_energy = 0.;
  // Compare the autocorrelation around 3 and 4 beat periods. An "expanded"
  // variant that also summed 6 * gp and 2 * gp sat behind an inverted test:
  // it ran only when acflen <= 6 * gp + 2, reading past the end of acf in
  // all but that last case (aubio#434). Released results come from this
  // comparison, so it is now the only one.
  // acflen > 4 * gp + 1 keeps every read in bounds.
  if (gp < 2 || acflen <= 4 * gp + 1)
    return 4;
  for (k = -2; k < 2; k++) {
    three_energy += acf->data[3 * gp + (uint_t)k];
    four_energy += acf->data[4 * gp + (uint_t)k];
  }
  return (three_energy > four_energy) ? 3 : 4;
}

void aubio_beattracking_checkstate(aubio_beattracking_t *bt) {
  uint_t i, j, a, b;
  uint_t flagconst = 0;
  sint_t counter = bt->counter;
  uint_t flagstep = bt->flagstep;
  smpl_t gp = bt->gp;
  smpl_t bp = bt->bp;
  smpl_t rp = bt->rp;
  smpl_t rp1 = bt->rp1;
  smpl_t rp2 = bt->rp2;
  uint_t laglen = bt->rwv->length;
  uint_t acflen = bt->acf->length;
  uint_t step = bt->step;
  fvec_t *acf = bt->acf;
  fvec_t *acfout = bt->acfout;

  if (gp != 0) {
    /* compute shift invariant comb filterbank. Unlike the general model's
     * in aubio_beattracking_do, its teeth are not divided by their width,
     * 2a + 1: the higher harmonics weigh more here. Inherited from
     * upstream, and not measured. */
    fvec_zeros(acfout);
    for (i = 1; i < laglen - 1; i++) {
      for (a = 1; a <= bt->timesig; a++) {
        for (b = 0; b <= 2 * a; b++) {
          acfout->data[i] += acf->data[i * a + b - a];
        }
      }
    }
    // since gp is set, gwv has been computed in previous checkstate
    fvec_weight(acfout, bt->gwv);
    gp = fvec_quadratic_peak_pos(acfout, fvec_max_elem(acfout));
  } else {
    // still only using general model
    gp = 0;
  }

  // now look for step change - i.e. a difference between gp and rp that
  // is greater than 2*constthresh - always true in first case, since gp = 0
  if (counter == 0) {
    /* g_var is in detection frames, tuned at 86 frames/s: at lower frame
     * rates 2 * g_var spans most of a beat, and a context period a 3:2 or
     * 2:3 ratio away from rp was never flagged as a change */
    if (ABS(gp - rp) > MIN(2 * bt->g_var, (smpl_t)0.2 * rp)) {
      flagstep = 1; // have observed  step change.
      counter = 3;  // setup 3 frame counter
    } else {
      flagstep = 0;
    }
  }
  // i.e. 3rd frame after flagstep initially set
  if (counter == 1 && flagstep == 1) {
    // check for consistency between previous beatperiod values
    if (ABS(2 * rp - rp1 - rp2) < bt->g_var) {
      // if true, can activate context dependent model
      flagconst = 1;
      counter = 0; // reset counter and flagstep
    } else {
      // if not consistent, then don't flag consistency!
      flagconst = 0;
      counter = 2; // let it look next time
    }
  } else if (counter > 0) {
    // if counter doesn't = 1,
    counter = counter - 1;
  }

  rp2 = rp1;
  rp1 = rp;

  if (flagconst) {
    /* first run of new hypothesis */
    gp = rp;
    bt->timesig = fvec_gettimesig(acf, acflen, (uint_t)gp);
    /* element j of the filterbank is lag j: centre the weighting on gp,
     * not on gp - 1 */
    for (j = 0; j < laglen; j++)
      bt->gwv->data[j] = EXP(-SQR((smpl_t)j - gp) / (2 * SQR(bt->g_var)));
    flagconst = 0;
    bp = gp;
    /* flat phase weighting */
    fvec_ones(bt->phwv);
  } else if (bt->timesig) {
    /* context dependant model */
    bp = gp;
    /* gaussian phase weighting */
    if ((smpl_t)step > bt->lastbeat) {
      for (j = 0; j < 2 * laglen; j++) {
        bt->phwv->data[j] =
            EXP(-SQR((smpl_t)(1 + j) - (smpl_t)step + bt->lastbeat) /
                (2 * (bp / 8)));
      }
    } else {
      // AUBIO_DBG("NOT using phase weighting as step is %d and lastbeat %d \n",
      //                step,bt->lastbeat);
      fvec_ones(bt->phwv);
    }
  } else {
    /* initial state */
    bp = rp;
    /* flat phase weighting */
    fvec_ones(bt->phwv);
  }

  /* do some further checks on the final bp value */

  /* if tempo is > 206 bpm, half it. The limit was 25 detection frames,
   * which is 206 bpm only at 44100Hz with a hop of 512: scale it so the
   * limit stays in time, not frames (aubio#284). At 30000/500 it was 144
   * bpm, at 22050/512 103 bpm. */
  while (0 < bp &&
         bp < (smpl_t)(25. * 512. / 44100. * bt->samplerate / bt->hop_size)) {
#if AUBIO_BEAT_WARNINGS
    AUBIO_WRN("doubling from %f (%f bpm) to %f (%f bpm)\n", bp,
              60. * 44100. / 512. / bp, bp / 2., 60. * 44100. / 512. / bp / 2.);
    // AUBIO_DBG("warning, halving the tempo from %f\n", 60.*samplerate/hopsize/bp);
#endif /* AUBIO_BEAT_WARNINGS */
    bp = bp * 2;
  }

  // AUBIO_DBG("tempo:\t%3.5f bpm | ", 5168./bp);

  /* smoothing */
  // bp = (uint_t) (0.8 * (smpl_t)bp + 0.2 * (smpl_t)bp2);
  // AUBIO_DBG("tempo:\t%3.5f bpm smoothed | bp2 %d | bp %d | ", 5168./bp, bp2, bp);
  // bp2 = bp;
  // AUBIO_DBG("time signature: %d \n", bt->timesig);
  bt->counter = counter;
  bt->flagstep = flagstep;
  bt->gp = gp;
  bt->bp = bp;
  bt->rp1 = rp1;
  bt->rp2 = rp2;
}

smpl_t aubio_beattracking_get_period(const aubio_beattracking_t *bt) {
  return (smpl_t)bt->hop_size * bt->bp;
}

smpl_t aubio_beattracking_get_period_s(const aubio_beattracking_t *bt) {
  return aubio_beattracking_get_period(bt) / (smpl_t)bt->samplerate;
}

smpl_t aubio_beattracking_get_bpm(const aubio_beattracking_t *bt) {
  if (bt->bp != 0) {
    return 60 / aubio_beattracking_get_period_s(bt);
  } else {
    return 0.;
  }
}

smpl_t aubio_beattracking_get_confidence(const aubio_beattracking_t *bt) {
  if (bt->gp != 0) {
    /* the detection function is mean-removed, so acfout has negative
     * lobes and its plain sum can be near zero: normalise by the positive
     * part, which bounds the result to [0, 1] */
    uint_t j;
    smpl_t acf_sum = 0., peak;
    for (j = 0; j < bt->acfout->length; j++)
      if (bt->acfout->data[j] > 0)
        acf_sum += bt->acfout->data[j];
    if (acf_sum > 0) {
      peak = fvec_quadratic_peak_mag(bt->acfout, bt->gp) / acf_sum;
      return peak < 0 ? 0 : (peak > 1 ? 1 : peak);
    }
  }
  return 0.;
}

uint_t aubio_beattracking_set_prior(aubio_beattracking_t *bt, smpl_t centre_bpm,
                                    smpl_t width) {
  smpl_t rayparam;
  if (!(centre_bpm > 0) || !(width > 0)) {
    AUBIO_ERR("beattracking: the prior's tempo and width should be above 0,"
              " got %f bpm and %f\n",
              (double)centre_bpm, (double)width);
    return AUBIO_FAIL;
  }
  /* the prior in place passes, also where it is out of range: the default one
   * is with a long hop, and aubio_tempo_set_fast_response sets it again */
  if (centre_bpm == bt->prior_bpm && width == bt->prior_width)
    return AUBIO_OK;
  rayparam = (smpl_t)(60. * bt->samplerate / (double)centre_bpm / bt->hop_size);
  /* the prior has to peak inside the filterbank, which spans lags 1 to
   * laglen - 2 */
  if (rayparam < 2 || rayparam > (smpl_t)bt->rwv->length - 1) {
    AUBIO_ERR("beattracking: a prior at %f bpm is out of the range of"
              " periods\n",
              (double)centre_bpm);
    return AUBIO_FAIL;
  }
  bt->prior_bpm = centre_bpm;
  bt->prior_width = width;
  bt->rayparam = rayparam;
  aubio_beattracking_set_rwv(bt);
  /* back to the general model, so that the next step picks its period
   * with the new prior instead of holding the one it had locked on */
  bt->timesig = 0;
  bt->gp = 0;
  bt->counter = 0;
  bt->flagstep = 0;
  return AUBIO_OK;
}

smpl_t aubio_beattracking_get_prior(const aubio_beattracking_t *bt) {
  return bt->prior_bpm;
}

smpl_t aubio_beattracking_get_prior_width(const aubio_beattracking_t *bt) {
  return bt->prior_width;
}

/* The step was a quarter of the window, 1.5 s, and the autocorrelation
 * unweighted: a tempo change took a median 6.7 s to follow at 30000Hz with a
 * hop of 500, and the first beat came 1.13 s in. With a sixth, and the
 * half-Hann weighting, 4.6 s and 0.67 s. The step has to stay longer than a
 * beat period: an eighth of the window lowered the beat F-measure from 0.81
 * to 0.77, a sixteenth broke tracking. */
uint_t aubio_beattracking_set_fast_response(aubio_beattracking_t *bt,
                                            uint_t fast) {
  uint_t winlen = bt->dfwv->length;
  bt->fast_response = fast ? 1 : 0;
  bt->step = winlen / (bt->fast_response ? 6 : 4);
  return AUBIO_OK;
}

uint_t aubio_beattracking_get_fast_response(const aubio_beattracking_t *bt) {
  return bt->fast_response;
}
