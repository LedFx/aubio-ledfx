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

  Notefinder: the pitch classes being played, as up to 12 notes that last
  from hop to hop

  A note finder turns each magnitude spectrum into a few notes, each with
  a position on the circle of pitch classes (a float from 0, C, to 12), a
  strength, a slower strength and a number that stays the same while the
  note lasts. It follows several notes at once, unlike aubio_pitch_t and
  aubio_notes_t, which follow one, and it holds a note from hop to hop,
  unlike aubio_chroma_t, which reports each spectrum on its own.

  Each hop:

  - the spectrum's power is summed into 168 bands, 24 a octave from C1
    (32.7 Hz) to C8, centred on the equal-tempered quarter tones (A4 at
    440 Hz by default, see aubio_notefinder_set_tuning());
  - the front end gives each pitch class a strength from 0 to 1, either
    from the bands between \c fmin and \c fmax folded onto one octave
    ("dsp": smoothed over time, blurred and searched for peaks) or from a
    small trained network ("nn", see aubio_notefinder_set_frontend());
  - a strength above the threshold pulls the nearest note within a jump
    towards it or starts a new note; notes that find nothing fade, notes
    closer than a merge distance join, and a note too weak is dropped.

  The call returns, for each of the 12 pitch classes (C first), the
  strength of the strongest note in it, 0 for none.

  The note finding follows ColorChord's (Charles Lohr et al.,
  https://github.com/cnlohr/colorchord, CC0, MIT or NewBSD): folded octave
  bins, a circular blur, peaks with a fractional position, and notes kept
  from frame to frame with an attach distance, a combine distance and two
  amplitude filters. This is a new implementation, on aubio's FFT.

  \example notes/test-notefinder.c

*/

#ifndef AUBIO_NOTEFINDER_H
#define AUBIO_NOTEFINDER_H

#ifdef __cplusplus
extern "C" {
#endif

/** most notes followed at once */
#define AUBIO_NOTEFINDER_MAXNOTES 12
/** bands of get_spectrum(): 24 a octave from C1 to C8 */
#define AUBIO_NOTEFINDER_NBANDS 168
/** bands an octave in get_spectrum() and get_folded() */
#define AUBIO_NOTEFINDER_BPO 24

/** note finder object */
typedef struct _aubio_notefinder_t aubio_notefinder_t;

/** create a note finder

  \param buf_size size of the FFT window of the spectra it will be given
  (4096 or more at 30 to 48 kHz separates the semitones down to about
  100 Hz)
  \param samplerate sampling rate of the signal

  \return a new object, or NULL if a parameter is not valid

*/
aubio_notefinder_t *new_aubio_notefinder(uint_t buf_size, uint_t samplerate);

/** find the notes of one spectral frame

  \param o object, as returned by new_aubio_notefinder()
  \param fftgrain input spectrum, of \p buf_size / 2 + 1 bins, from a
  phase vocoder whose hop is the time between two calls
  \param out 12 values, C first: the strength of the strongest note of
  each pitch class, from 0 to 1, 0 for none

*/
void aubio_notefinder_do(aubio_notefinder_t *o, const cvec_t *fftgrain,
                         fvec_t *out);

/** find the notes of one spectral frame from given pitch class strengths

  The same as aubio_notefinder_do(), except that the 12 strengths come from
  \p activations instead of the front end. The spectrum still sets the
  bands, the folded octave and the notes' fractional positions.

  \param o object, as returned by new_aubio_notefinder()
  \param fftgrain input spectrum, of \p buf_size / 2 + 1 bins
  \param activations 12 strengths from 0 to 1, C first
  \param out 12 values, as aubio_notefinder_do() gives

*/
void aubio_notefinder_do_activations(aubio_notefinder_t *o,
                                     const cvec_t *fftgrain,
                                     const fvec_t *activations, fvec_t *out);

/** number of notes found at the last call

  \param o object, as returned by new_aubio_notefinder()

*/
uint_t aubio_notefinder_get_count(const aubio_notefinder_t *o);

/** each note's position, from 0 (C) to 12, or -1 for an unused slot

  \param o object, as returned by new_aubio_notefinder()
  \param out AUBIO_NOTEFINDER_MAXNOTES values; a note keeps its slot while
  it lasts

*/
void aubio_notefinder_get_positions(const aubio_notefinder_t *o, fvec_t *out);

/** each note's strength, from 0 to 1 (0 for an unused slot)

  \param o object, as returned by new_aubio_notefinder()
  \param out AUBIO_NOTEFINDER_MAXNOTES values, in the slots of
  aubio_notefinder_get_positions()

*/
void aubio_notefinder_get_amplitudes(const aubio_notefinder_t *o, fvec_t *out);

/** each note's slower strength, from 0 to 1, for sizes rather than flashes

  \param o object, as returned by new_aubio_notefinder()
  \param out AUBIO_NOTEFINDER_MAXNOTES values, in the slots of
  aubio_notefinder_get_positions()

*/
void aubio_notefinder_get_slow_amplitudes(const aubio_notefinder_t *o,
                                          fvec_t *out);

/** each note's number: the same from the hop it starts to the hop it ends,
  never 0 for a note, 0 for an unused slot

  \param o object, as returned by new_aubio_notefinder()
  \param out AUBIO_NOTEFINDER_MAXNOTES values, in the slots of
  aubio_notefinder_get_positions()

*/
void aubio_notefinder_get_ids(const aubio_notefinder_t *o, fvec_t *out);

/** the 12 pitch class strengths the front end gave at the last call

  \param o object, as returned by new_aubio_notefinder()
  \param out 12 values from 0 to 1, C first

*/
void aubio_notefinder_get_activations(const aubio_notefinder_t *o, fvec_t *out);

/** the bands of the last call, in dB below the loudest band, scaled
  so that 0 dB reads 1 and 80 dB below reads 0. The loudest band of a faint
  noise reads 1 too: aubio_notefinder_get_level() tells silence

  \param o object, as returned by new_aubio_notefinder()
  \param out AUBIO_NOTEFINDER_NBANDS values, C1 first, 24 an octave

*/
void aubio_notefinder_get_spectrum(const aubio_notefinder_t *o, fvec_t *out);

/** the level of the last call's loudest band, in dB, -200 for silence (and
  before the first call). A full scale sine reads about 0 or less with
  a window of 23 ms or longer (up to about 5 with shorter ones): a band
  averages the FFT bins under it, so it reads lower in wide bands (with 4096
  points at 44100 Hz, about -1 dB at 440 Hz and -8 dB at 3520 Hz, and up to
  3 dB less between two bands). A window twice as long reads high tones about
  3 dB lower. A note with overtones reads lower than a sine as loud, as its
  power is spread over several bands

  \param o object, as returned by new_aubio_notefinder()

*/
smpl_t aubio_notefinder_get_level(const aubio_notefinder_t *o);

/** the folded octave of the last call, divided by its largest value. All 0
  when the level is under aubio_notefinder_set_silence(). With a strong
  smoothing (0.9 and more) the sound before a pause still weighs when sound
  returns: aubio_notefinder_reset() ends that

  \param o object, as returned by new_aubio_notefinder()
  \param out AUBIO_NOTEFINDER_BPO values, C first, a quarter tone apart

*/
void aubio_notefinder_get_folded(const aubio_notefinder_t *o, fvec_t *out);

/** choose the front end, and the tracker parameters that go with it

  "nn" (the default) is a small causal network (a ReLU layer of 96 and two
  GRU layers of 64, about 94000 multiply-adds a hop) trained on annotated
  piano, chamber music and guitar recordings and synthetic pop renders
  (provenance and licences in notefinder_nn_weights.h); it reads the
  spectrum up to 4.2 kHz itself, on bins 10.8 Hz apart, so
  aubio_notefinder_set_range() does not change what it finds. "dsp" folds
  the bands between fmin and fmax onto one octave and finds its peaks, at
  about a tenth of the cost.

  Each front end comes with its own threshold, attack, release, jump and
  silence, chosen on the validation sets: setting a front end sets them
  (nn: 0.1, 0.3, 0.6, 0.75 and -90 dB; dsp: 0.05, 0.7, 0.4, 1 and -80
  dB). Set those parameters after the front end.

  \param o object, as returned by new_aubio_notefinder()
  \param frontend "nn" or "dsp"

  \return 0 on success, non-zero if \p frontend is not known

*/
uint_t aubio_notefinder_set_frontend(aubio_notefinder_t *o,
                                     const char_t *frontend);

/** get the front end, "dsp" or "nn"

  \param o object, as returned by new_aubio_notefinder()

*/
const char_t *aubio_notefinder_get_frontend(const aubio_notefinder_t *o);

/** set the range the "dsp" front end folds, in Hz (default 100 to 1500,
  less above the Nyquist frequency)

  \param o object, as returned by new_aubio_notefinder()
  \param fmin lowest frequency, at least 30 Hz
  \param fmax highest frequency, above \p fmin, at most 4200 Hz and the
  Nyquist frequency

  A range with no band in it folds one: the first above it, or the last band
  (4067 Hz at the default tuning) if there is none above.

  \return 0 on success, non-zero if the range is not valid

*/
uint_t aubio_notefinder_set_range(aubio_notefinder_t *o, smpl_t fmin,
                                  smpl_t fmax);

/** get the lowest frequency of the range, in Hz */
smpl_t aubio_notefinder_get_fmin(const aubio_notefinder_t *o);

/** get the highest frequency of the range, in Hz */
smpl_t aubio_notefinder_get_fmax(const aubio_notefinder_t *o);

/** set the tuning: the frequency of A4, between 400 and 480 Hz
  (default 440); both front ends follow it

  \return 0 on success, non-zero if \p a4 is out of range or there is no
  memory for the new weights; the tuning is then as it was

*/
uint_t aubio_notefinder_set_tuning(aubio_notefinder_t *o, smpl_t a4);

/** get the frequency of A4, in Hz */
smpl_t aubio_notefinder_get_tuning(const aubio_notefinder_t *o);

/** set the strength a pitch class needs to start or hold a note, 0 to 1

  \return 0 on success, non-zero if out of range

*/
uint_t aubio_notefinder_set_threshold(aubio_notefinder_t *o, smpl_t threshold);

/** get the threshold */
smpl_t aubio_notefinder_get_threshold(const aubio_notefinder_t *o);

/** set how much of a note's strength is lost each hop it finds nothing,
  0 to 1

  \return 0 on success, non-zero if out of range

*/
uint_t aubio_notefinder_set_release(aubio_notefinder_t *o, smpl_t release);

/** get the release */
smpl_t aubio_notefinder_get_release(const aubio_notefinder_t *o);

/** set how far a note moves towards what it finds each hop, above 0, at
  most 1

  \return 0 on success, non-zero if out of range

*/
uint_t aubio_notefinder_set_attack(aubio_notefinder_t *o, smpl_t attack);

/** get the attack */
smpl_t aubio_notefinder_get_attack(const aubio_notefinder_t *o);

/** set the "dsp" front end's smoothing over time: the part of the last
  hop's folded octave kept, 0 to 0.99 (default 0.5)

  \return 0 on success, non-zero if out of range

*/
uint_t aubio_notefinder_set_smoothing(aubio_notefinder_t *o, smpl_t smoothing);

/** get the smoothing */
smpl_t aubio_notefinder_get_smoothing(const aubio_notefinder_t *o);

/** set the "dsp" front end's blur: the part of each folded band taken
  from its two neighbours, 0 to 1 (default 0.3)

  \return 0 on success, non-zero if out of range

*/
uint_t aubio_notefinder_set_blur(aubio_notefinder_t *o, smpl_t blur);

/** get the blur */
smpl_t aubio_notefinder_get_blur(const aubio_notefinder_t *o);

/** set the "dsp" front end's contrast: how many times the folded octave's
  mean a peak needs to read 1, more than 1, at most 100 (default 2)

  \return 0 on success, non-zero if out of range

*/
uint_t aubio_notefinder_set_contrast(aubio_notefinder_t *o, smpl_t contrast);

/** get the contrast */
smpl_t aubio_notefinder_get_contrast(const aubio_notefinder_t *o);

/** set the exponent of the band magnitudes the "dsp" front end folds,
  0.25 to 2 (1: magnitude, 2: power; default 0.5)

  \return 0 on success, non-zero if out of range

*/
uint_t aubio_notefinder_set_exponent(aubio_notefinder_t *o, smpl_t exponent);

/** get the exponent */
smpl_t aubio_notefinder_get_exponent(const aubio_notefinder_t *o);

/** set how far, in semitones, a note can jump to what it finds, 0.1 to 3

  \return 0 on success, non-zero if out of range

*/
uint_t aubio_notefinder_set_jump(aubio_notefinder_t *o, smpl_t jump);

/** get the jump */
smpl_t aubio_notefinder_get_jump(const aubio_notefinder_t *o);

/** set the level, as aubio_notefinder_get_level() reads it, in dB, under
  which a spectrum is silence and finds nothing, -150 to 0. The folded octave
  is 0 then.

  High tones, and notes with strong overtones, read lower than others as loud
  (see aubio_notefinder_get_level()), so they fall silent first when music gets
  quiet. A lower setting finds more quiet notes, but also more in hum and hiss

  \return 0 on success, non-zero if out of range

*/
uint_t aubio_notefinder_set_silence(aubio_notefinder_t *o, smpl_t silence);

/** get the silence level */
smpl_t aubio_notefinder_get_silence(const aubio_notefinder_t *o);

/** forget all notes and the front end's state */
void aubio_notefinder_reset(aubio_notefinder_t *o);

/** delete a note finder

  \param o object, as returned by new_aubio_notefinder()

*/
void del_aubio_notefinder(aubio_notefinder_t *o);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_NOTEFINDER_H */
