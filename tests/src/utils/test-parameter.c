#include <aubio.h>
#include "utils_tests.h"

void get_some_steps(aubio_parameter_t *param);

void get_some_steps(aubio_parameter_t *param) {
  uint_t i = 0;
  uint_t steps = aubio_parameter_get_steps(param);

  PRINT_MSG("next steps (%d) values:", steps);
  for (i = 0; i < steps; i++) {
    PRINT_MSG(" %f", aubio_parameter_get_next_value(param));
  }
  PRINT_MSG("\n");

  PRINT_MSG("next 3 values:");
  for (i = 0; i < 3; i++) {
    PRINT_MSG(" %f", aubio_parameter_get_next_value(param));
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

  PRINT_MSG("target: max_value / 2\n");
  aubio_parameter_set_target_value(param, max_value);
  get_some_steps(param);

  PRINT_MSG("target: max_value / 2\n");
  aubio_parameter_set_target_value(param, max_value / 2);
  get_some_steps(param);

  PRINT_MSG("target: max_value * 2\n");
  aubio_parameter_set_target_value(param, max_value * 2);
  get_some_steps(param);

  PRINT_MSG("steps: 1, target: -max\n");
  aubio_parameter_set_steps(param, 1);
  aubio_parameter_set_target_value(param, -max_value);
  get_some_steps(param);

  PRINT_MSG("steps: 30, current value: max, target: min\n");
  aubio_parameter_set_current_value(param, max_value);
  aubio_parameter_set_target_value(param, min_value);
  aubio_parameter_set_steps(param, 7);
  get_some_steps(param);

  PRINT_MSG("steps: 30, max value: max * 2, min value: -max, current value: "
            "-max, target: max\n");
  aubio_parameter_set_min_value(param, -max_value);
  aubio_parameter_set_max_value(param, 2 * max_value);
  aubio_parameter_set_current_value(param, -max_value);
  aubio_parameter_set_target_value(param, max_value);
  aubio_parameter_set_steps(param, 10);
  get_some_steps(param);

  del_aubio_parameter(param);

  return test_constructor_steps() || test_refused_steps();
}
