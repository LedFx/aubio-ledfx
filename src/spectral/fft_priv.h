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

  Private: the lock around FFTW's planner, which is not thread-safe.
  spectral/fft.c holds it. Not installed (see src/meson.build).

*/

#ifndef AUBIO_FFT_PRIV_H
#define AUBIO_FFT_PRIV_H

/* only in builds that use FFTW */
void aubio_fftw_lock(void);
void aubio_fftw_unlock(void);

#endif /* AUBIO_FFT_PRIV_H */
