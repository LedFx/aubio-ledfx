#include "aubio.h"
#include "utils_tests.h"

int main(void) {
  uint_t length = 0;
  uint_t i, t;
  uint_t lengths[] = {8, 10, 15, 16};
  /* const: the window type is only read, and string literals are const */
  const char_t *method = "default";
  const char_t *window_types[] = {
      "default",  "ones",     "rectangle", "hamming",
      "hanning",  "hanningz", "blackman",  "blackman_harris",
      "gaussian", "welch",    "parzen"};
  uint_t n_length = sizeof(lengths) / sizeof(lengths[0]);
  uint_t n_types = sizeof(window_types) / sizeof(window_types[0]);

  for (t = 0; t < n_types; t++) {
    for (i = 0; i < n_length; i++) {
      length = lengths[i];
      method = window_types[t];

      fvec_t *window = new_aubio_window(method, length);

      assert(window);
      if (fvec_set_window(window, method) != 0)
        return 1;
      fprintf(stdout, "length: %d, method: %s, window:, ", length, method);
      fvec_print(window);

      del_fvec(window);
    }
  }

  assert(new_aubio_window("parzen", -1) == NULL);
  EXPECT_LOGGED(assert(new_aubio_window(NULL, length) == NULL));
  EXPECT_LOGGED(assert(new_aubio_window("\0", length) == NULL));
  {
    // no window type: refused, and the vector is kept
    fvec_t *window = new_fvec(2);
    assert(window);
    fvec_set_all(window, 3.);
    EXPECT_LOGGED(assert(fvec_set_window(window, NULL) != 0));
    assert(window->data[0] == 3. && window->data[1] == 3.);
    del_fvec(window);
  }
  {
    // one element: finite, and 1 for the symmetric windows, whose middle it is
    for (t = 0; t < 11; t++) {
      fvec_t *window = new_aubio_window(window_types[t], 1);
      assert(window);
      assert(isfinite(window->data[0]));
      if (strcmp(window_types[t], "blackman") == 0 ||
          strcmp(window_types[t], "blackman_harris") == 0 ||
          strcmp(window_types[t], "gaussian") == 0)
        assert(window->data[0] == 1);
      del_fvec(window);
    }
  }
  return 0;
}
