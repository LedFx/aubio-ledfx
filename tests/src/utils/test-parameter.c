#include <aubio.h>
#include "utils_tests.h"

// The current value is start and the target is end: get_next_value goes there
// in equal steps, then stays.
static void get_some_steps(aubio_parameter_t *param, smpl_t start, smpl_t end) {
  uint_t i;
  uint_t steps = aubio_parameter_get_steps(param);
  smpl_t tolerance = (smpl_t)1e-5 * (aubio_parameter_get_max_value(param) -
                                     aubio_parameter_get_min_value(param));

  assert(fabs(aubio_parameter_get_current_value(param) - start) <= tolerance);

  PRINT_MSG("next steps (%d) values, then 3 more:", steps);
  for (i = 1; i <= steps + 3; i++) {
    smpl_t value = aubio_parameter_get_next_value(param);
    smpl_t expected = i < steps ? start + (end - start) * i / steps : end;
    PRINT_MSG(" %f", value);
    assert(fabs(value - expected) <= tolerance);
  }
  PRINT_MSG("\n");
}

static int test_constructor_steps(void) {
  aubio_parameter_t *param = NULL;
  const uint_t taken[] = {1, 5000};
  uint_t i;
  EXPECT_LOGGED(param = new_aubio_parameter(0, 1, 0));
  if (param) {
    del_aubio_parameter(param);
    return 1;
  }
  for (i = 0; i < sizeof(taken) / sizeof(taken[0]); i++) {
    param = new_aubio_parameter(0, 1, taken[i]);
    if (!param)
      return 1;
    if (aubio_parameter_get_steps(param) != taken[i]) {
      del_aubio_parameter(param);
      return 1;
    }
    del_aubio_parameter(param);
  }
  return 0;
}

// refused steps leave the interpolation under way as it was
static int test_refused_steps(void) {
  int err = 1;
  uint_t i;
  uint_t refused_0 = 0, refused_2001 = 0;
  aubio_parameter_t *param = new_aubio_parameter(0, 100, 10);
  aubio_parameter_t *ref = new_aubio_parameter(0, 100, 10);
  if (!param || !ref)
    goto beach;
  aubio_parameter_set_target_value(param, 100);
  aubio_parameter_set_target_value(ref, 100);
  if (aubio_parameter_get_next_value(param) !=
      aubio_parameter_get_next_value(ref))
    goto beach;
  EXPECT_LOGGED(refused_0 = aubio_parameter_set_steps(param, 0));
  EXPECT_LOGGED(refused_2001 = aubio_parameter_set_steps(param, 2001));
  if (!refused_0 || !refused_2001 || aubio_parameter_get_steps(param) != 10)
    goto beach;
  for (i = 0; i < 12; i++) {
    if (aubio_parameter_get_next_value(param) !=
        aubio_parameter_get_next_value(ref))
      goto beach;
  }
  err = 0;
beach:
  del_aubio_parameter(param);
  del_aubio_parameter(ref);
  return err;
}

int main(void) {
  smpl_t max_value = 100.;
  smpl_t min_value = 0.;
  uint_t steps = 10;

  aubio_parameter_t *param = new_aubio_parameter(min_value, max_value, steps);

  PRINT_MSG("initial value: %f, steps: %d\n",
            aubio_parameter_get_current_value(param),
            aubio_parameter_get_steps(param));
  assert(aubio_parameter_get_current_value(param) == min_value);
  assert(aubio_parameter_get_steps(param) == steps);

  PRINT_MSG("target: max_value\n");
  if (aubio_parameter_set_target_value(param, max_value) != 0)
    return 1;
  get_some_steps(param, min_value, max_value);

  PRINT_MSG("target: max_value / 2\n");
  if (aubio_parameter_set_target_value(param, max_value / 2) != 0)
    return 1;
  get_some_steps(param, max_value, max_value / 2);

  // a target outside the limits is refused, and the limit is used instead
  PRINT_MSG("target: max_value * 2\n");
  if (aubio_parameter_set_target_value(param, max_value * 2) == 0)
    return 1;
  get_some_steps(param, max_value / 2, max_value);

  PRINT_MSG("steps: 1, target: -max\n");
  if (aubio_parameter_set_steps(param, 1) != 0)
    return 1;
  if (aubio_parameter_set_target_value(param, -max_value) == 0)
    return 1;
  get_some_steps(param, max_value, min_value);

  PRINT_MSG("steps: 7, current value: max, target: min\n");
  if (aubio_parameter_set_current_value(param, max_value) != 0)
    return 1;
  if (aubio_parameter_set_target_value(param, min_value) != 0)
    return 1;
  if (aubio_parameter_set_steps(param, 7) != 0)
    return 1;
  get_some_steps(param, max_value, min_value);

  PRINT_MSG("steps: 10, max value: max * 2, min value: -max, current value: "
            "-max, target: max\n");
  if (aubio_parameter_set_min_value(param, -max_value) != 0)
    return 1;
  if (aubio_parameter_set_max_value(param, 2 * max_value) != 0)
    return 1;
  assert(aubio_parameter_get_min_value(param) == -max_value);
  assert(aubio_parameter_get_max_value(param) == 2 * max_value);
  if (aubio_parameter_set_current_value(param, -max_value) != 0)
    return 1;
  if (aubio_parameter_set_target_value(param, max_value) != 0)
    return 1;
  if (aubio_parameter_set_steps(param, 10) != 0)
    return 1;
  get_some_steps(param, -max_value, max_value);

  // a current value outside the limits is refused too: the limit is used
  // instead, and is the new target
  PRINT_MSG("current value: max * 3, then -max * 2\n");
  if (aubio_parameter_set_current_value(param, 3 * max_value) == 0)
    return 1;
  // the old target is gone: new steps don't move towards it
  if (aubio_parameter_set_steps(param, 10) != 0)
    return 1;
  get_some_steps(param, 2 * max_value, 2 * max_value);
  if (aubio_parameter_set_current_value(param, -2 * max_value) == 0)
    return 1;
  get_some_steps(param, -max_value, -max_value);

  del_aubio_parameter(param);

  // a new parameter starts at its minimum, also when that is not 0
  param = new_aubio_parameter(max_value, 2 * max_value, steps);
  assert(aubio_parameter_get_current_value(param) == max_value);
  del_aubio_parameter(param);

  return test_constructor_steps() || test_refused_steps();
}
