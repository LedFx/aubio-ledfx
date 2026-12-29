#define AUBIO_UNSTABLE 1

#include <aubio.h>
#include "utils_tests.h"

// map the three values of in and compare the results with expected
static void check_scale(aubio_scale_t *o, const smpl_t in[3],
                        const smpl_t expected[3]) {
  uint_t i;
  fvec_t *vec = new_fvec(3);
  for (i = 0; i < 3; i++)
    vec->data[i] = in[i];
  aubio_scale_do(o, vec);
  for (i = 0; i < 3; i++)
    assert(fabs(vec->data[i] - expected[i]) <= 1e-6);
  del_fvec(vec);
}

int main(void) {
  // map the input range 0..1 to the output range 2..3
  aubio_scale_t *o = new_aubio_scale(0, 1, 2, 3);
  check_scale(o, (const smpl_t[]){0, .5, 1}, (const smpl_t[]){2, 2.5, 3});

  // new limits replace the old ones
  aubio_scale_set_limits(o, -1, 3, 4, -4);
  check_scale(o, (const smpl_t[]){-1, 0, 3}, (const smpl_t[]){4, 2, -4});

  // an empty input range maps every input to the lower output limit
  aubio_scale_set_limits(o, 2, 2, 5, 9);
  check_scale(o, (const smpl_t[]){-1, 2, 100}, (const smpl_t[]){5, 5, 5});

  del_aubio_scale(o);

  return 0;
}
