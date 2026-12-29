/*
  Copyright (C) 2003-2015 Paul Brossier <piem@aubio.org>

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

#ifndef AUBIO_FILTER_A_DESIGN_H
#define AUBIO_FILTER_A_DESIGN_H

/** \file

  A-weighting filter coefficients

  This file creates an A-weighting digital filter, which reduces low and high
  frequencies and enhance the middle ones to reflect the ability of the human
  hearing.

  The implementation is based on the following standard:

    - IEC/CD 1672: Electroacoustics-Sound Level Meters, IEC, Geneva, Nov.  1996,
  for A- and C-weighting filters.

  See also:

    - <a href="http://en.wikipedia.org/wiki/A-weighting">A-Weighting on
  Wikipedia</a>
    - <a href="http://en.wikipedia.org/wiki/Weighting_filter">Weighting filter on
  Wikipedia</a>
    - <a href="http://www.mathworks.com/matlabcentral/fileexchange/69">Christophe
  Couvreur's 'octave' toolbox</a>

  The coefficients were first computed using Christophe Couvreur's
  scripts in octave 3.0 (debian package 1:3.0.5-6+b2 with octave-signal
  1.0.9-1+b1 on i386), with <pre> [b, a] = adsign(1/Fs) </pre> for various
  sampling frequencies (8000, 11025, 16000, 22050, 24000, 32000, 44100, 48000,
  88200, 96000, and 192000 Hz).

  The sampling frequency should normally be higher than 20kHz, but most common
  file sampling rates have been included for completeness.

  The filter is now designed from the analog curve with the bilinear
  transform, which gives the same coefficients at these samplerates. Any other
  samplerate gets a filter designed the same way, and logs a warning, as it is
  not one of the supported ones.

  The bilinear transform is not pre-warped, so at every samplerate the
  response falls below the IEC 61672 curve as the frequency nears Nyquist. The
  deviation from the analog curve, in dB:

  | samplerate | 4 kHz | 6.3 kHz | 8 kHz | 10 kHz | 12.5 kHz | 16 kHz |
  |-----------:|------:|--------:|------:|-------:|---------:|-------:|
  |      16000 | -0.45 |   -5.68 |       |        |          |        |
  |      22050 | -0.19 |   -1.56 | -5.05 | -19.76 |          |        |
  |      30000 | -0.09 |   -0.66 | -1.77 |  -4.58 |   -13.34 |        |
  |      32000 | -0.08 |   -0.56 | -1.47 |  -3.69 |    -9.94 |        |
  |      44100 | -0.04 |   -0.26 | -0.66 |  -1.50 |    -3.37 |  -8.52 |
  |      48000 | -0.03 |   -0.22 | -0.54 |  -1.21 |    -2.67 |  -6.43 |
  |      96000 | -0.01 |   -0.05 | -0.12 |  -0.26 |    -0.53 |  -1.11 |

  Below 3 kHz it stays within 0.1 dB at 16000 Hz and above. Use a samplerate
  of 44100 Hz or more when the weighted level must follow the curve above
  about 6 kHz.

  \example temporal/test-a_weighting.c

*/

#ifdef __cplusplus
extern "C" {
#endif

/** create new A-design filter

  \param samplerate sampling frequency of the signal to filter. Should be one of
  8000, 11025, 16000, 22050, 24000, 32000, 44100, 48000, 88200, 96000, and
  192000 Hz; any other samplerate above 0 gets a filter designed the same way,
  and logs a warning

  \return a new filter object

*/
aubio_filter_t *new_aubio_filter_a_weighting(uint_t samplerate);

/** set feedback and feedforward coefficients of a A-weighting filter

  \param f filter object of order 7 to set the coefficients of
  \param samplerate sampling frequency of the signal to filter. Should be one of
  8000, 11025, 16000, 22050, 24000, 32000, 44100, 48000, 88200, 96000, and
  192000 Hz; any other samplerate above 0 gets a filter designed the same way,
  and logs a warning

  \return 0 if successful, 1 otherwise

*/
uint_t aubio_filter_set_a_weighting(aubio_filter_t *f, uint_t samplerate);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_FILTER_A_DESIGN_H */
