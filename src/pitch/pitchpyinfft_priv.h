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

  Private: the transition bands of pitchpyinfft's forward filter and Viterbi
  step, for their tests. Not installed (see src/meson.build).

*/

#ifndef AUBIO_PITCHPYINFFT_PRIV_H
#define AUBIO_PITCHPYINFFT_PRIV_H

#ifdef __cplusplus
extern "C" {
#endif

/** dst[j] = sum over |i - j| <= half of src[i] (half + 1 - |i - j|) /
  (half + 1), for j < n, with running sums

  \param src input, n values
  \param dst output, n values
  \param n number of values
  \param half half width of the triangle
  \param prefix scratch space, n + 1 values
  \param boxes scratch space, n + half + 1 values

*/
void aubio_pitchpyinfft_triangle(const smpl_t *src, smpl_t *dst, uint_t n,
                                 uint_t half, double *prefix, double *boxes);

/** dst[j] = max over |i - j| <= half of src[i] + weights[j + half - i], for
  j < n: the transition band of pitchpyinfft's Viterbi step

  \param src input, n values
  \param weights 2 * half + 1 values
  \param dst output, n values; -INFINITY where no candidate is above it
  \param n number of values
  \param half half width of the band

*/
void aubio_pitchpyinfft_band_max(const smpl_t *src, const smpl_t *weights,
                                 smpl_t *dst, uint_t n, uint_t half);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_PITCHPYINFFT_PRIV_H */
