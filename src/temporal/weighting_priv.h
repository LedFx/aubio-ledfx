/*
  Copyright (C) 2003-2009 Paul Brossier <piem@aubio.org>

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

  Private: the constants the A and C weightings share. Not installed (see
  src/meson.build).

*/

#ifndef AUBIO_WEIGHTING_PRIV_H
#define AUBIO_WEIGHTING_PRIV_H

#include "aubio_priv.h"

/* The analog weighting curves of IEC 61672 (formerly IEC 651), with the
   rounded pole frequencies and 1 kHz gains of the long-standing adsgn and
   cdsgn designs, mapped to the samplerate with the bilinear transform. At
   8000, 11025, 16000, 22050, 24000, 32000, 44100, 48000, 88200, 96000 and
   192000 Hz this gives the coefficients aubio used to ship as tables.

   The bilinear transform is not pre-warped: the digital filter's gain at f
   is the analog curve's gain at fs / pi * tan(pi * f / fs), so the response
   falls below the IEC 61672 curve as f nears Nyquist, at every samplerate
   (see a_weighting.h and c_weighting.h for figures). */
static const lsmp_t aubio_weighting_pi = (lsmp_t)3.14159265358979323846;
static const lsmp_t aubio_weighting_f1 = (lsmp_t)20.598997;
static const lsmp_t aubio_weighting_f4 = (lsmp_t)12194.217;

#endif /* AUBIO_WEIGHTING_PRIV_H */
