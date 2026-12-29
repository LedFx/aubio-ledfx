/*
  Copyright (C) 2026 the aubio-ledfx contributors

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

/** \file

  Kick, snare and hi-hat onsets, from the flux of three bands

  Each class has its own band of a magnitude spectrum and its own onset
  function: the half-wave rectified increase of the log-compressed
  magnitudes, each bin against the largest of its three neighbours in the
  previous frame (as in SuperFlux), averaged over the band.

  - kick: 30 to 120 Hz
  - snare: the geometric mean of the 150 to 400 Hz (body) and 2 to 6 kHz
    (rattle) functions, each divided by its own recent mean, so it fires
    only when both move
  - hi-hat (and other cymbals): 8 to 15 kHz

  A class fires on the frame where its function rises through a threshold
  of \c delta plus \c alpha times its mean over the previous 0.4 s, at most
  once per 80 ms (50 ms for the hi-hat). Nothing looks ahead: a hit is
  reported on the frame that shows it.

  The snare's function is a ratio, about 1 in any steady sound, so a snare
  hit also needs a rattle flux that varied more, over the last 0.75 s, than
  that of steady noise does. Hiss, at whatever level, has almost no snares,
  nor has a hum with weak harmonics; the threshold factor does not change
  that. A mains buzz, whose harmonics rise out of the hiss at 2 to 6 kHz,
  still has hundreds a minute, and hiss has a few in the 0.8 s after a louder
  sound, a clap or the end of a song. A snare that hardly rises out of loud
  hiss, or of a wall of guitars, can be missed.

  These are band onsets, not a drum transcription. On E-GMD's solo drum
  kits (6 excerpts of 30 s, 2026-12-18) the classes reached an onset
  F-measure of 0.77 (kick), 0.48 (snare: it also fires on toms, rim shots
  and loud kicks) and 0.82 (hi-hat and other cymbals) at +-50 ms, each
  reported 11 to 15 ms after the annotated hit. In mixed music a bassline
  moves the kick band too: in 77 four-to-the-floor tracks of Raveform, 84 %
  of the beats in the drops had a kick hit, but 43 % of all kick hits fell
  between the beats.

  aubio_drums_do_kick() also tells the two apart: it takes the hop's
  samples as well as its spectrum and gives each kick hit a probability
  that it was a kick drum, not a bass note, 2 frames after the hit, and a
  filtered kick, the hits whose probability reached a threshold (0.3 by
  default). On 63 Raveform tracks held out from its training, the filtered
  kick matched the kick onsets of a separated kick stem with an F-measure
  of 0.47 where the kick hits reached 0.35, and in the four-to-the-floor
  tracks the share of kicks between the beats fell from 46 % to 25 %, while
  76 % of the beats in the drops kept a kick (81 % before). On E-GMD the
  kick F-measure rose from 0.77 to 0.84, on the 23 mixes of MDB Drums from
  0.48 to 0.68.

  \example onset/test-drums.c

*/

#ifndef AUBIO_DRUMS_H
#define AUBIO_DRUMS_H

#ifdef __cplusplus
extern "C" {
#endif

/** kick, snare and hi-hat onset object */
typedef struct _aubio_drums_t aubio_drums_t;

/** create a drum onset object

  \param buf_size size of the FFT window of the spectra it will be given
  (1024 at 30 kHz is what it was tuned on)
  \param hop_size number of samples between two consecutive spectra
  \param samplerate sampling rate of the signal

  \return a new object, or NULL if a parameter is not valid

*/
aubio_drums_t *new_aubio_drums(uint_t buf_size, uint_t hop_size,
                               uint_t samplerate);

/** analyse one spectral frame

  \param o object, as returned by new_aubio_drums()
  \param fftgrain input spectrum, of \p buf_size / 2 + 1 bins
  \param out output of 6 values: for the kick, the snare and the hi-hat,
  the strength of a hit found on this frame (its onset function over its
  threshold, at least 1) or 0 when there is none, then the three onset
  functions, each over its recent mean (about 1 when nothing changes)

*/
void aubio_drums_do(aubio_drums_t *o, const cvec_t *fftgrain, fvec_t *out);

/** scale all three thresholds

  \param o object, as returned by new_aubio_drums()
  \param sensitivity factor on each class's \c alpha, between 0.25 and 4;
  above 1 fewer hits, below 1 more (default 1). What keeps the snare quiet
  in steady noise is not scaled

  \return 0 on success, non-zero if \p sensitivity is out of range

*/
uint_t aubio_drums_set_threshold(aubio_drums_t *o, smpl_t sensitivity);

/** get the threshold factor

  \param o object, as returned by new_aubio_drums()

*/
smpl_t aubio_drums_get_threshold(const aubio_drums_t *o);

/** the number of values aubio_drums_do_kick() writes */
#define AUBIO_DRUMS_KICK_NOUT 8

/** the number of features of a kick hit, see aubio_drums_get_kick_features() */
#define AUBIO_DRUMS_KICK_NFEAT 183

/** analyse one hop, its spectrum and its samples, and classify kick hits

  This runs aubio_drums_do() on \p fftgrain, so the first 6 values are the
  same, bit for bit, and then decides whether the kick hit of
  aubio_drums_get_kick_delay() frames ago was a kick drum or a bass note.
  Each kick hit is classified from features of its own frame, the frame
  before it and the frames after it up to this one: the levels of 9 bands
  and of 10 low bins (29 to 293 Hz), the low band's centroid, a 150 Hz
  low-passed envelope inside each hop (its peak, where it peaks and how
  steeply it rises), the energy above 3 kHz, all in dB against a 2 s level,
  and the three onset functions. Two small boosted tree ensembles (60 trees
  of 7 leaves each) turn them into a probability: the first from the hit
  alone; the second also compares the hit's band and low bin levels with a
  template, the average of the earlier hits of the stream the first found
  likely kicks (above 0.6), so that a track's own kick sound is learnt as
  it plays. aubio_drums_reset() forgets the template.

  The classification is reported aubio_drums_get_kick_delay() frames after
  the hit (2 frames: 33 ms at a hop of 500 at 30 kHz, 23 ms at a hop of 512
  at 44.1 kHz), on top of the 11 to 15 ms the hit itself is late. The
  immediate kick hit, value 0, is unchanged; the filtered kick, value 7,
  arrives that much later.

  It was trained at 30 kHz with a 1024-point window and a hop of 500. At
  44.1 kHz with a hop of 512, give it a 2048-point window: it then scored as
  well as at 30 kHz, and worse with 1024 points (whose kick hits are fewer
  and later).

  Use either this function or aubio_drums_do() on an object, not both: only
  this one follows the samples the classifier needs.

  \param o object, as returned by new_aubio_drums()
  \param fftgrain input spectrum, of \p buf_size / 2 + 1 bins
  \param input the \p hop_size new samples the spectrum was computed on
  \param out output of ::AUBIO_DRUMS_KICK_NOUT values: the 6 values of
  aubio_drums_do(), then, for the kick hit reported
  aubio_drums_get_kick_delay() frames ago, the probability that it was a
  kick drum and not a bass note (between 0 and 1, or 0 if that frame had no
  kick hit), and the filtered kick: that hit's strength if its probability
  reached the kick threshold, 0 otherwise

*/
void aubio_drums_do_kick(aubio_drums_t *o, const cvec_t *fftgrain,
                         const fvec_t *input, fvec_t *out);

/** set the kick threshold

  \param o object, as returned by new_aubio_drums()
  \param threshold the probability a kick hit needs to pass as a filtered
  kick in aubio_drums_do_kick(), between 0 and 1 (default 0.3); 0 passes
  every kick hit

  \return 0 on success, non-zero if \p threshold is out of range

*/
uint_t aubio_drums_set_kick_threshold(aubio_drums_t *o, smpl_t threshold);

/** get the kick threshold

  \param o object, as returned by new_aubio_drums()

*/
smpl_t aubio_drums_get_kick_threshold(const aubio_drums_t *o);

/** get the delay of the kick classification

  \param o object, as returned by new_aubio_drums()

  \return the number of frames between a kick hit and its probability in
  aubio_drums_do_kick() (2): multiply by \p hop_size / \p samplerate for
  seconds

*/
uint_t aubio_drums_get_kick_delay(const aubio_drums_t *o);

/** get the features of the last kick hit classified

  These are what the classifier was given: the 114 features of the hit,
  then its 66 band and low bin levels less the template, their cosine with
  the template, the seconds since the template last changed (at most 30) and
  how many hits made it (at most 20). The export script that made its
  weights checks them, and they can train another one.

  \param o object, as returned by new_aubio_drums()
  \param features output of ::AUBIO_DRUMS_KICK_NFEAT values, all 0 before
  the first kick hit was classified

*/
void aubio_drums_get_kick_features(const aubio_drums_t *o, fvec_t *features);

/** classify a kick hit from its features

  This runs the second stage of the classifier of aubio_drums_do_kick() on
  features given instead of measured, template features included, and
  changes nothing; it is how the weights are checked against the model they
  were exported from.

  \param o object, as returned by new_aubio_drums()
  \param features ::AUBIO_DRUMS_KICK_NFEAT features of one kick hit

  \return the probability that the hit was a kick drum, between 0 and 1,
  or 0 if \p features is not valid

*/
smpl_t aubio_drums_kick_probability(const aubio_drums_t *o,
                                    const fvec_t *features);

/** forget the past: the means, the previous frame, the levels and the
  hits waiting to be classified start again

  \param o object, as returned by new_aubio_drums()

*/
void aubio_drums_reset(aubio_drums_t *o);

/** delete a drum onset object

  \param o object, as returned by new_aubio_drums()

*/
void del_aubio_drums(aubio_drums_t *o);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_DRUMS_H */
