#define AUBIO_UNSTABLE 1
#include "aubio.h"
#include "utils_tests.h"

int test_next_power_of_two(void);
int test_miditofreq(void);
int test_freqtomidi(void);
int test_aubio_window(void);
int test_quadratic_peak_mag_boundary(void);
int test_quadratic_peak_mag_last_half_sample(void);
int test_quadratic_peak_pos_flat(void);
int test_quadratic_peak_pos_outside(void);
int test_quadratic_peak_pos_inner(void);

int test_next_power_of_two(void) {
  uint_t a, b;
  a = 15;
  b = aubio_next_power_of_two(a);
  assert(b == 16);
  fprintf(stdout, "aubio_next_power_of_two(%d) = %d\n", a, b);

  a = 17;
  b = aubio_next_power_of_two(a);
  assert(b == 32);
  fprintf(stdout, "aubio_next_power_of_two(%d) = %d\n", a, b);

  a = 31;
  b = aubio_next_power_of_two(a);
  assert(b == 32);
  fprintf(stdout, "aubio_next_power_of_two(%d) = %d\n", a, b);

  a = 32;
  b = aubio_next_power_of_two(a);
  assert(b == 32);
  fprintf(stdout, "aubio_next_power_of_two(%d) = %d\n", a, b);

  // the highest power of two that a uint_t holds, and nothing above it
  assert(aubio_next_power_of_two(0x80000000u) == 0x80000000u);
  assert(aubio_next_power_of_two(0x80000001u) == 0);
  assert(aubio_next_power_of_two(0xffffffffu) == 0);

  assert(aubio_power_of_two_order(1) == 0);
  assert(aubio_power_of_two_order(32) == 5);
  assert(aubio_power_of_two_order(33) == 6);
  assert(aubio_power_of_two_order(0x40000001u) == 31);
  assert(aubio_power_of_two_order(0x80000000u) == 31);
  assert(aubio_power_of_two_order(0x80000001u) == 0);

  a = 33;
  b = aubio_next_power_of_two(a);
  assert(b == 64);
  fprintf(stdout, "aubio_next_power_of_two(%d) = %d\n", a, b);

  return 0;
}

int test_miditofreq(void) {
  smpl_t a, b;
  fprintf(stdout, "b = aubio_miditofreq(a): [");
  for (a = -123; a < 400; a += 20) {
    b = aubio_miditofreq(a);
    fprintf(stdout, "(%.2f,  %.2f), ", a, b);
  }
  b = aubio_miditofreq(a);
  fprintf(stdout, "(%.2f,  %.2f), ", a, b);
  a = -69.5;
  b = aubio_miditofreq(a);
  fprintf(stdout, "(%.2f,  %.2f), ", a, b);
  a = -169.5;
  b = aubio_miditofreq(a);
  fprintf(stdout, "(%.2f,  %.2f), ", a, b);
  a = 140.;
  b = aubio_miditofreq(a);
  fprintf(stdout, "(%.2f,  %.2f), ", a, b);
  a = 0;
  b = aubio_miditofreq(a);
  fprintf(stdout, "(%.2f,  %.2f), ", a, b);
  a = (smpl_t)8.2e10;
  b = aubio_miditofreq(a);
  fprintf(stdout, "(%.2f,  %.2f), ", a, b);
  a = (smpl_t)-5.e10;
  fprintf(stdout, "(%.2f,  %.2f)", a, b);
  fprintf(stdout, "]\n");
  return 0;
}

int test_freqtomidi(void) {
  smpl_t midi, freq;
  fprintf(stdout, "b = aubio_freqtomidi(a): [");
  for (freq = 0; freq < 30000; freq += 440) {
    midi = aubio_freqtomidi(freq);
    fprintf(stdout, "(%.2f,  %.2f), ", freq, midi);
  }
  freq = 69.5;
  midi = aubio_freqtomidi(freq);
  fprintf(stdout, "(%.2f,  %.2f), ", freq, midi);
  freq = -69.5;
  midi = aubio_freqtomidi(freq);
  fprintf(stdout, "(%.2f,  %.2f), ", freq, midi);
  freq = -169.5;
  midi = aubio_freqtomidi(freq);
  fprintf(stdout, "(%.2f,  %.2f), ", freq, midi);
  freq = 140.;
  midi = aubio_freqtomidi(freq);
  fprintf(stdout, "(%.2f,  %.2f), ", freq, midi);
  freq = 0;
  midi = aubio_freqtomidi(freq);
  fprintf(stdout, "(%.2f,  %.2f), ", freq, midi);
  freq = (smpl_t)8.2e10;
  midi = aubio_freqtomidi(freq);
  fprintf(stdout, "(%.2f,  %.2f), ", freq, midi);
  freq = -5.;
  midi = aubio_freqtomidi(freq);
  fprintf(stdout, "(%.2f,  %.2f)]\n", freq, midi);
  return 0;
}

int test_aubio_window(void) {
  uint_t window_size = 16;
  fvec_t *window = new_aubio_window("default", window_size);
  del_fvec(window);

  window = new_fvec(window_size);
  fvec_set_window(window, "rectangle");
  fvec_print(window);
  del_fvec(window);

  window_size /= 2;
  window = new_aubio_window("parzen", window_size);
  fvec_print(window);
  del_fvec(window);

  window = new_aubio_window("rectangle", 16);
  del_fvec(window);
  return 0;
}

int test_quadratic_peak_mag_no_position(void);

// a position that is not one gives 0, without being converted to an index
int test_quadratic_peak_mag_no_position(void) {
  const smpl_t positions[] = {NAN,           INFINITY, -INFINITY, (smpl_t)1e30,
                              (smpl_t)-1e30, -1,       4};
  fvec_t *x = new_fvec(4);
  uint_t i;
  fvec_set_all(x, 1);
  for (i = 0; i < sizeof(positions) / sizeof(positions[0]); i++)
    assert(fvec_quadratic_peak_mag(x, positions[i]) == 0);
  del_fvec(x);
  return 0;
}

int test_quadratic_peak_mag_boundary(void) {
  // Test that fvec_quadratic_peak_mag handles boundary conditions safely
  fvec_t *x = new_fvec(10);
  smpl_t mag;
  uint_t i;

  // Fill with test data - simple linear ramp
  for (i = 0; i < x->length; i++) {
    x->data[i] = (smpl_t)i + 1; // Values 1.0 to 10.0
  }

  // Test at first position (boundary)
  // When pos=0, index=(uint_t)(0-0.5)+1 = 0+1 = 1
  // This should access x[0], x[1], x[2] which is safe
  mag = fvec_quadratic_peak_mag(x, 0.0);
  fprintf(stdout, "quadratic_peak_mag at pos 0.0 = %f (expected ~1.0)\n", mag);
  // The result will be interpolated, not necessarily x->data[0]

  // Test at position 1
  mag = fvec_quadratic_peak_mag(x, 1.0);
  fprintf(stdout, "quadratic_peak_mag at pos 1.0 = %f (expected ~2.0)\n", mag);

  // Test at last position (boundary)
  // When pos=9, index=(uint_t)(9-0.5)+1 = 8+1 = 9
  // This would try to access x[8], x[9], x[10] - x[10] is OOB!
  mag = fvec_quadratic_peak_mag(x, (smpl_t)(x->length - 1));
  fprintf(stdout, "quadratic_peak_mag at pos %d = %f (should not crash)\n",
          x->length - 1, mag);
  // Should return x->data[9] safely without accessing x[10]
  assert(mag == x->data[x->length - 1]);

  // Test near last position (fractional, should trigger bounds check)
  mag = fvec_quadratic_peak_mag(x, (smpl_t)x->length - (smpl_t)1.5);
  fprintf(stdout, "quadratic_peak_mag at pos %f = %f (should not crash)\n",
          x->length - 1.5, mag);
  // Should return safely without crash

  // Test at valid middle position
  mag = fvec_quadratic_peak_mag(x, 5.0);
  fprintf(stdout, "quadratic_peak_mag at pos 5.0 = %f (expected ~6.0)\n", mag);

  // Test with fractional position in middle
  mag = fvec_quadratic_peak_mag(x, 5.5);
  fprintf(stdout, "quadratic_peak_mag at pos 5.5 = %f (should interpolate)\n",
          mag);
  // Should interpolate and not crash

  // Test out of bounds (negative)
  mag = fvec_quadratic_peak_mag(x, -1.0);
  fprintf(stdout, "quadratic_peak_mag at pos -1.0 = %f (expected 0.0)\n", mag);
  assert(mag == 0.0);

  // Test out of bounds (beyond length)
  mag = fvec_quadratic_peak_mag(x, (smpl_t)(x->length + 1));
  fprintf(stdout, "quadratic_peak_mag at pos %d = %f (expected 0.0)\n",
          x->length + 1, mag);
  assert(mag == 0.0);

  del_fvec(x);
  fprintf(stdout, "test_quadratic_peak_mag_boundary passed\n");
  return 0;
}

int test_quadratic_peak_mag_last_half_sample(void) {
  uint_t i;
  fvec_t *x = new_fvec(10);
  fvec_t *one = new_fvec(1);
  assert(x && one);
  for (i = 0; i < x->length; i++) {
    x->data[i] = (smpl_t)i + 1;
  }
  one->data[0] = 3;
  // in the last sample's half there is no right neighbour to interpolate
  // with: these used to read x->data[10] and one->data[1]
  assert(fvec_quadratic_peak_mag(x, (smpl_t)8.5) == 10);
  assert(fvec_quadratic_peak_mag(x, (smpl_t)8.75) == 10);
  assert(fvec_quadratic_peak_mag(x, (smpl_t)9.5) == 10);
  assert(fvec_quadratic_peak_mag(one, 0) == 3);
  assert(fvec_quadratic_peak_mag(one, (smpl_t)0.5) == 3);
  del_fvec(x);
  del_fvec(one);
  return 0;
}

/* the moving median, worked out by sorting: post elements before pos, pos
   itself and pre elements after it. 0 stands for the elements that the vector
   doesn't have, and for its first one, which the function never counts. */
static smpl_t sorted_moving_thres(const smpl_t *data, uint_t length,
                                  uint_t post, uint_t pre, uint_t pos) {
  smpl_t window[16];
  uint_t i, j, win_length = post + pre + 1;
  assert(win_length <= 16);
  for (i = 0; i < win_length; i++) {
    sint_t at = (sint_t)(pos + i) - (sint_t)post;
    smpl_t value = (at > 0 && at < (sint_t)length) ? data[at] : 0;
    for (j = i; j > 0 && window[j - 1] > value; j--) {
      window[j] = window[j - 1];
    }
    window[j] = value;
  }
  return window[(win_length - 1) / 2];
}

static int test_moving_thres_any_length(void) {
  // elements before and after the position
  const uint_t windows[][2] = {{8, 7}, {7, 8}, {5, 1}, {1, 5},
                               {3, 0}, {0, 3}, {1, 1}, {0, 0}};
  uint_t w, i, length;
  for (w = 0; w < sizeof(windows) / sizeof(windows[0]); w++) {
    uint_t post = windows[w][0], pre = windows[w][1];
    fvec_t *tmp = new_fvec(post + pre + 1);
    assert(tmp);
    // shorter than the window, as long, and longer
    for (length = 1; length <= 40; length++) {
      fvec_t *vec = new_fvec(length), *expected = new_fvec(length);
      // the same vector as the start of a larger buffer: what follows it must
      // not count
      fvec_t *buffer = new_fvec(length + 16), start;
      assert(vec && expected && buffer);
      fvec_set_all(buffer, 1000);
      start.length = length;
      start.data = buffer->data;
      for (i = 0; i < length; i++) {
        vec->data[i] = (smpl_t)((i * 7 + 5) % 11) - 3;
        start.data[i] = expected->data[i] = vec->data[i];
      }
      for (i = 0; i < length; i++) {
        smpl_t thres = sorted_moving_thres(vec->data, length, post, pre, i);
        assert(fvec_moving_thres(vec, tmp, post, pre, i) == thres);
        assert(fvec_moving_thres(&start, tmp, post, pre, i) == thres);
      }
      // each result is stored before the next one is worked out
      for (i = 0; i < length; i++) {
        expected->data[i] -=
            sorted_moving_thres(expected->data, length, post, pre, i);
      }
      fvec_adapt_thres(vec, tmp, post, pre);
      fvec_adapt_thres(&start, tmp, post, pre);
      for (i = 0; i < length; i++) {
        assert(vec->data[i] == expected->data[i]);
        assert(start.data[i] == expected->data[i]);
      }
      del_fvec(vec);
      del_fvec(expected);
      del_fvec(buffer);
    }
    del_fvec(tmp);
  }
  return 0;
}

// a temporary vector shorter than the window is refused, and the input stays as
// it is: it was written past its end
static int test_moving_thres_short_tmp(void) {
  const uint_t max = (uint_t)-1;
  // the last ones have a window whose length does not fit in a uint_t: it came
  // out as 0, 1 or 3
  const uint_t windows[][2] = {{8, 7},
                               {7, 8},
                               {15, 0},
                               {0, 15},
                               {max, 0},
                               {0, max},
                               {max, 1},
                               {1, max},
                               {max, 3},
                               {3, max},
                               {max / 2 + 1, max / 2 + 1}};
  const uint_t lengths[] = {0, 1, 3, 8, 14, 15};
  fvec_t *vec = new_fvec(40);
  uint_t w, k, i;
  assert(vec);
  for (i = 0; i < vec->length; i++) {
    vec->data[i] = (smpl_t)(i + 1);
  }
  for (w = 0; w < sizeof(windows) / sizeof(windows[0]); w++) {
    uint_t post = windows[w][0], pre = windows[w][1];
    for (k = 0; k < sizeof(lengths) / sizeof(lengths[0]); k++) {
      fvec_t empty = {0, NULL},
             *tmp = lengths[k] ? new_fvec(lengths[k]) : &empty;
      smpl_t thres = 1;
      assert(tmp);
      EXPECT_LOGGED(thres = fvec_moving_thres(vec, tmp, post, pre, 20));
      assert(thres == 0);
      EXPECT_LOGGED(thres = fvec_moving_thres(vec, tmp, post, pre, 0));
      assert(thres == 0);
      EXPECT_LOGGED(fvec_adapt_thres(vec, tmp, post, pre));
      for (i = 0; i < vec->length; i++) {
        assert(vec->data[i] == (smpl_t)(i + 1));
      }
      if (tmp != &empty)
        del_fvec(tmp);
    }
  }
  del_fvec(vec);
  return 0;
}

// a position past the end of the vector is refused, and both vectors stay as
// they are: it was read outside the vector
static int test_moving_thres_position(void) {
  const uint_t windows[][2] = {{8, 7}, {1, 1}, {3, 0}, {0, 3}, {0, 0}};
  fvec_t *vec = new_fvec(10);
  uint_t w, k, i;
  assert(vec);
  for (i = 0; i < vec->length; i++) {
    vec->data[i] = (smpl_t)(i + 1);
  }
  for (w = 0; w < sizeof(windows) / sizeof(windows[0]); w++) {
    uint_t post = windows[w][0], pre = windows[w][1];
    const uint_t positions[] = {10, 11, 10 + post, 11 + post, 100, (uint_t)-1};
    fvec_t *tmp = new_fvec(post + pre + 1);
    assert(tmp);
    fvec_set_all(tmp, -1);
    for (k = 0; k < sizeof(positions) / sizeof(positions[0]); k++) {
      smpl_t thres = 1;
      EXPECT_LOGGED(thres =
                        fvec_moving_thres(vec, tmp, post, pre, positions[k]));
      assert(thres == 0);
      for (i = 0; i < tmp->length; i++) {
        assert(tmp->data[i] == -1);
      }
      for (i = 0; i < vec->length; i++) {
        assert(vec->data[i] == (smpl_t)(i + 1));
      }
    }
    // the last element is still inside
    assert(fvec_moving_thres(vec, tmp, post, pre, 9) ==
           sorted_moving_thres(vec->data, 10, post, pre, 9));
    del_fvec(tmp);
  }
  del_fvec(vec);
  return 0;
}

// an output shorter than the input is refused and stays as it is: it was
// written past its end. A longer one keeps its last values
static int test_autocorr_length(void) {
  const uint_t lengths[] = {0, 1, 5, 9, 10, 11, 40};
  fvec_t *in = new_fvec(10);
  uint_t k, i;
  assert(in);
  fvec_set_all(in, 2);
  for (k = 0; k < sizeof(lengths) / sizeof(lengths[0]); k++) {
    fvec_t empty = {0, NULL}, *out = lengths[k] ? new_fvec(lengths[k]) : &empty;
    assert(out);
    for (i = 0; i < out->length; i++) {
      out->data[i] = -1;
    }
    if (out->length < in->length) {
      EXPECT_LOGGED(aubio_autocorr(in, out));
    } else {
      aubio_autocorr(in, out);
    }
    for (i = 0; i < out->length; i++) {
      assert(out->data[i] ==
             (out->length < in->length || i >= in->length ? -1 : 4));
    }
    if (out != &empty)
      del_fvec(out);
  }
  del_fvec(in);
  return 0;
}

int test_quadratic_peak_pos_flat(void) {
  fvec_t *x = new_fvec(3);
  fvec_set_all(x, 1.);
  /* three equal values have no vertex: the position itself, not 0 / 0 */
  assert(fvec_quadratic_peak_pos(x, 1) == 1);
  /* nor have three on a line: not 2 / 0 */
  fvec_set_sample(x, 2., 1);
  fvec_set_sample(x, 3., 2);
  assert(fvec_quadratic_peak_pos(x, 1) == 1);
  del_fvec(x);
  return 0;
}

// a position at or past the end is returned as it is, without reading there
int test_quadratic_peak_pos_outside(void) {
  const uint_t lengths[] = {1, 2, 3, 8};
  uint_t i, j;
  for (i = 0; i < sizeof(lengths) / sizeof(lengths[0]); i++) {
    const uint_t n = lengths[i];
    const uint_t positions[] = {n, n + 1, (uint_t)-1};
    fvec_t *x = new_fvec(n);
    fvec_set_all(x, 1.);
    for (j = 0; j < sizeof(positions) / sizeof(positions[0]); j++)
      assert(fvec_quadratic_peak_pos(x, positions[j]) == (smpl_t)positions[j]);
    /* nor have the first and the last value a neighbour on each side */
    assert(fvec_quadratic_peak_pos(x, 0) == 0);
    assert(fvec_quadratic_peak_pos(x, n - 1) == (smpl_t)(n - 1));
    del_fvec(x);
  }
  return 0;
}

// the vertex of the parabola through a peak and its two neighbours
int test_quadratic_peak_pos_inner(void) {
  fvec_t *x = new_fvec(8);
  fvec_zeros(x);
  fvec_set_sample(x, 1., 2);
  fvec_set_sample(x, 4., 3);
  fvec_set_sample(x, 3., 4);
  assert(fvec_quadratic_peak_pos(x, 3) == (smpl_t)3.25);
  /* the last position with a neighbour on each side */
  fvec_set_sample(x, 2., 6);
  assert(fvec_quadratic_peak_pos(x, 6) == 6);
  del_fvec(x);
  return 0;
}

int test_max_elem(void);
int test_clamp(void);
int test_is_power_of_two(void);

int test_max_elem(void) {
  smpl_t negative[] = {-5, -1, -3, -2};
  smpl_t distinct[] = {2, 7, 1, 4};
  smpl_t first[] = {9, 1, 2, 3};
  smpl_t last[] = {-4, -3, -2, -1};
  fvec_t x;
  x.length = 4;
  x.data = negative;
  assert(fvec_max_elem(&x) == 1);
  x.data = distinct;
  assert(fvec_max_elem(&x) == 1);
  x.data = first;
  assert(fvec_max_elem(&x) == 0);
  x.data = last;
  assert(fvec_max_elem(&x) == 3);
#ifndef HAVE_ACCELERATE
  {
    // of equal values the last one is given
    smpl_t ties[][4] = {
        {-5, 0, 0, -2}, {-3, 2, 2, 1}, {-1, -1, -1, -2}, {0, 0, 0, -1}};
    uint_t i;
    for (i = 0; i < sizeof(ties) / sizeof(ties[0]); i++) {
      x.data = ties[i];
      assert(fvec_max_elem(&x) == 2);
    }
  }
#endif
  return 0;
}

int test_clamp(void) {
  const smpl_t values[] = {5, -5, (smpl_t)0.5, (smpl_t)-0.5};
  const smpl_t limits[] = {-1, 1, 0, NAN, INFINITY, -INFINITY};
  const smpl_t expected[][4] = {{1, -1, (smpl_t)0.5, (smpl_t)-0.5},
                                {1, -1, (smpl_t)0.5, (smpl_t)-0.5},
                                {0, 0, 0, 0},
                                {5, -5, (smpl_t)0.5, (smpl_t)-0.5},
                                {5, -5, (smpl_t)0.5, (smpl_t)-0.5},
                                {5, -5, (smpl_t)0.5, (smpl_t)-0.5}};
  fvec_t *x = new_fvec(4);
  uint_t i, j;
  assert(x);
  for (i = 0; i < sizeof(limits) / sizeof(limits[0]); i++) {
    for (j = 0; j < x->length; j++)
      x->data[j] = values[j];
    fvec_clamp(x, limits[i]);
    for (j = 0; j < x->length; j++)
      assert(x->data[j] == expected[i][j]);
  }
  del_fvec(x);
  return 0;
}

int test_is_power_of_two(void) {
  assert(aubio_is_power_of_two(0) == 0);
  assert(aubio_is_power_of_two(1) == 1);
  assert(aubio_is_power_of_two(2) == 1);
  assert(aubio_is_power_of_two(3) == 0);
  assert(aubio_is_power_of_two(0x80000000u) == 1);
  assert(aubio_is_power_of_two(0xffffffffu) == 0);
  return 0;
}

static int test_alpha_normalise(void) {
  fvec_t *v = new_fvec(4);
  uint_t i;
  // zeros stay zeros: they were divided by their norm, 0
  fvec_alpha_normalise(v, 2.);
  for (i = 0; i < v->length; i++)
    assert(v->data[i] == 0.);
  // the norm is a mean: sqrt((9 + 9 + 9 + 9) / 4)
  fvec_set_all(v, -3.);
  v->data[0] = 3.;
  fvec_alpha_normalise(v, 2.);
  for (i = 0; i < v->length; i++)
    assert(fabs(v->data[i] - (i ? -1. : 1.)) < 1e-6);
  del_fvec(v);
  return 0;
}

int main(void) {
  test_alpha_normalise();
  test_max_elem();
  test_clamp();
  test_is_power_of_two();
  test_next_power_of_two();
  test_miditofreq();
  test_freqtomidi();
  test_aubio_window();
  test_quadratic_peak_mag_boundary();
  test_quadratic_peak_mag_last_half_sample();
  test_quadratic_peak_mag_no_position();
  test_moving_thres_any_length();
  if (test_moving_thres_short_tmp())
    return 1;
  if (test_moving_thres_position())
    return 1;
  if (test_autocorr_length())
    return 1;
  test_quadratic_peak_pos_flat();
  test_quadratic_peak_pos_outside();
  test_quadratic_peak_pos_inner();
  return 0;
}
