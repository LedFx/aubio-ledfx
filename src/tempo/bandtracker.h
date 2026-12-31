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

/** \file

  Causal tempo and beat phase from the spectral flux of four bands, the tracker
  of the "default" tempo method (see new_aubio_tempo()). Internal: not part of
  the public API.

*/

#ifndef AUBIO_BANDTRACKER_H
#define AUBIO_BANDTRACKER_H

#ifdef __cplusplus
extern "C" {
#endif

/** band tracker object */
typedef struct _aubio_bandtracker_t aubio_bandtracker_t;

/** create a band tracker

  \param buf_size length of the FFT that makes the spectra
  \param hop_size number of samples between two spectra
  \param samplerate sampling rate, in Hz

  With hops so long that a beat of the fastest tempo is not 2.2 hops, only the
  slower tempos are looked for; if none is left, no beat is ever found.

*/
aubio_bandtracker_t *new_aubio_bandtracker(uint_t buf_size, uint_t hop_size,
                                           uint_t samplerate);

/** process the spectrum of one hop, of which only the norm is read */
void aubio_bandtracker_do(aubio_bandtracker_t *o, const cvec_t *grain);

/** the flux of the last hop, the sum of the four bands */
smpl_t aubio_bandtracker_get_flux(const aubio_bandtracker_t *o);

/** the beat period, in hops: 0 before the first estimate */
smpl_t aubio_bandtracker_get_period(const aubio_bandtracker_t *o);

/** where the beat is at the end of the last hop, from 0 on the beat to 1
  (excluded): 0 as well while there is none */
smpl_t aubio_bandtracker_get_phase(const aubio_bandtracker_t *o);

/** the probability given to the tempo, from 0 to 1 */
smpl_t aubio_bandtracker_get_confidence(const aubio_bandtracker_t *o);

/** prefer tempos near `centre_bpm`, see aubio_tempo_set_prior(): 120 and 1 are
  the tracker's own preference. Both have to be above 0. */
void aubio_bandtracker_set_prior(aubio_bandtracker_t *o, smpl_t centre_bpm,
                                 smpl_t width);

/** follow changes of the tempo fast (1), or remember it twice as long (0) */
void aubio_bandtracker_set_fast(aubio_bandtracker_t *o, uint_t fast);

/** forget the input so far; the settings stay */
void aubio_bandtracker_reset(aubio_bandtracker_t *o);

/** delete a band tracker */
void del_aubio_bandtracker(aubio_bandtracker_t *o);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_BANDTRACKER_H */
