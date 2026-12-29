/*
  Copyright (C) 2009-2015 Paul Brossier <piem@aubio.org>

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

#ifndef AUBIO_FMAT_H
#define AUBIO_FMAT_H

#ifdef __cplusplus
extern "C" {
#endif

/** \file

  Matrix of real valued data

  This file specifies the fmat_t type, which is used in aubio to store arrays
  of floating point values.

  \example test-fmat.c

*/

/** Buffer for real data */
typedef struct {
  uint_t length; /**< length of matrix */
  uint_t height; /**< height of matrix */
  smpl_t **data; /**< data array of [height] rows of [length] values */
} fmat_t;

/** fmat_t buffer creation function

  \param height the height of the matrix to create
  \param length the length of the matrix to create

*/
fmat_t *new_fmat(uint_t height, uint_t length);

/** fmat_t buffer deletion function

  \param s buffer to delete as returned by new_fmat()

*/
void del_fmat(fmat_t *s);

/** read sample value in a buffer

  \param s matrix to read from
  \param channel channel to read from
  \param position sample position to read from

*/
smpl_t fmat_get_sample(const fmat_t *s, uint_t channel, uint_t position);

/** write sample value in a buffer

  \param s matrix to write to
  \param data value to write in s->data[channel][position]
  \param channel channel to write to
  \param position sample position to write to

*/
void fmat_set_sample(fmat_t *s, smpl_t data, uint_t channel, uint_t position);

/** read channel vector from a buffer

  \param s matrix to read from
  \param channel channel to read from
  \param output ::fvec_t to output to. Nothing is copied: its data is set to
  the row in s, and its length to the length of s. So don't pass a vector made
  by new_fvec(), and don't call del_fvec() on it

*/
void fmat_get_channel(const fmat_t *s, uint_t channel, fvec_t *output);

/** get the data of a channel

  \param s matrix to read from
  \param channel channel to read from

*/
smpl_t *fmat_get_channel_data(const fmat_t *s, uint_t channel);

/** read data from a buffer

  \param s matrix to read from

*/
smpl_t **fmat_get_data(const fmat_t *s);

/** print out fmat data

  \param s matrix to print out

*/
void fmat_print(const fmat_t *s);

/** set all elements to a given value

  \param s matrix to modify
  \param val value to set elements to

*/
void fmat_set(fmat_t *s, smpl_t val);

/** set all elements to zero

  \param s matrix to modify

*/
void fmat_zeros(fmat_t *s);

/** set all elements to ones

  \param s matrix to modify

*/
void fmat_ones(fmat_t *s);

/** revert order of the elements in each row

  \param s matrix to revert

*/
void fmat_rev(fmat_t *s);

/** apply weight to each row of a matrix

  The coefficients are the first row of weight. If it is longer than the rows of
  s, only its first elements are used. If it is shorter, the last elements of
  each row are not weighted.

  \param s matrix to weight
  \param weight matrix whose first row holds the weighting coefficients

*/
void fmat_weight(fmat_t *s, const fmat_t *weight);

/** make a copy of a matrix

  \param s source matrix
  \param t matrix to copy to

*/
void fmat_copy(const fmat_t *s, fmat_t *t);

/** compute the product of a matrix by a vector

   \param s matrix to compute product with
   \param scale vector to compute product with
   \param output vector to store restults in

   A \p scale shorter than s->length or an \p output shorter than s->height is
   refused: an error is logged and \p output is left as it was.

*/
void fmat_vecmul(const fmat_t *s, const fvec_t *scale, fvec_t *output);

#ifdef __cplusplus
}
#endif

#endif /* AUBIO_FMAT_H */
