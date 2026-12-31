/*
  Copyright (C) 2003-2013 Paul Brossier <piem@aubio.org>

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

  Pitch detection using multiple-comb filter

  The partials of a pitch are peaks of the spectrum, at whole multiples of its
  frequency. Each of the loudest peaks is tried as one of the first partials,
  which gives a comb each. The peaks on a comb's teeth count for it and those
  between them against it, and the best comb is taken. The pitch is then
  a weighted mean of what the peaks on the comb say.

  With the samplerate set, as new_aubio_pitch() does it, two things keep hum and
  noise from passing for the pitch. The peaks below some 100 Hz count less, and
  the level that a bin and its neighbors never go below, as that of mains hum or
  of a fan, is taken off, by 8 dB at most. It takes some 5 s to know that level
  at the start and after digital silence. Later the level rises by 4 dB per
  second, or by 0.4 where it is far below the sound, so that a held note doesn't
  soon pass for noise. All of it stays in when little else is left: a note has
  to stand out from the noise by about half the level of the noise, after the
  weighting of low frequencies. A melody over a held note as loud may give the
  pitch of either.

  Partials closer than some 1.5 bins are one peak: the lowest pitch is
  1.5 * samplerate / buf_size, so 32 Hz with 2048 samples at 44100 Hz. A lower
  one gives no pitch or a wrong one.

  This method goes back to one by Juan P. Bello, described in:

  Juan-Pablo Bello. "Towards the Automated Analysis of Simple Polyphonic
  Music".  PhD thesis, Centre for Digital Music, Queen Mary University of
  London, London, UK, 2003.

  \example pitch/test-pitchmcomb.c

*/

#ifndef AUBIO_PITCHMCOMB_H
#define AUBIO_PITCHMCOMB_H

#ifdef __cplusplus
extern "C" {
#endif

/** pitch detection object */
typedef struct _aubio_pitchmcomb_t aubio_pitchmcomb_t;

/** execute pitch detection on an input spectral frame

  \param p pitch detection object as returned by new_aubio_pitchmcomb
  \param in_fftgrain input signal spectrum as computed by aubio_pvoc_do. One
  shorter than that of the size at creation is refused: \p out_cands is 0
  \param out_cands the pitch, in bins, or 0 for none

  Only the magnitudes of the spectrum are read, not its phases.

*/
void aubio_pitchmcomb_do(aubio_pitchmcomb_t *p, const cvec_t *in_fftgrain,
                         fvec_t *out_cands);

/** creation of the pitch detection object

  \param buf_size length of the FFT that made the spectrum, from 30 to
  2147483647. Only the lower limit is checked. Any size in that range will do,
  as no FFT is made here.
  \param hop_size step size between two consecutive analysis instant, at least
  1. It says how much time passes from one spectrum to the next, for the level
  of steady noise. Without a samplerate it doesn't change the result.

  \return a new object, or NULL if a size is refused or memory can't be
  allocated

*/
aubio_pitchmcomb_t *new_aubio_pitchmcomb(uint_t buf_size, uint_t hop_size);

/** say at which rate the signal was sampled

  \param p pitch detection object as returned by new_aubio_pitchmcomb
  \param samplerate sampling rate of the signal, in Hz, from 1

  \return 0 if successful, non-zero otherwise

  Then hum, rumble and steady noise count less in the choice of the pitch, as
  described above. Without this call, all partials count alike and each spectrum
  is judged on its own.

*/
uint_t aubio_pitchmcomb_set_samplerate(aubio_pitchmcomb_t *p,
                                       uint_t samplerate);

/** get the confidence of the last pitch

  \param p pitch detection object as returned by new_aubio_pitchmcomb

  \return how well the peaks of the spectrum, up to the tenth partial, fit the
  pitch: from 0 (also when there is no pitch) to 1

*/
smpl_t aubio_pitchmcomb_get_confidence(const aubio_pitchmcomb_t *p);

/** forget the input so far

  \param p pitch detection object as returned by new_aubio_pitchmcomb

  Then the object gives what a new one with the same settings gives. The
  settings stay, and no memory is allocated.

*/
void aubio_pitchmcomb_reset(aubio_pitchmcomb_t *p);

/** deletion of the pitch detection object

  \param p pitch detection object as returned by new_aubio_pitchmcomb

*/
void del_aubio_pitchmcomb(aubio_pitchmcomb_t *p);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_PITCHMCOMB_H */
