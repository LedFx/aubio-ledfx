#define AUBIO_UNSTABLE 1

#include <aubio.h>
#include "utils_tests.h"
#include "onset/peakpicker_priv.h"

static int test_low_latency(void);
static int test_spike_recovery(void);
static int test_louder_before(void);
static int test_masking(void);
static int test_mean_before(void);

int main(void) {
  uint_t win_s = 1024;          // window size
  fvec_t *in = new_fvec(win_s); // input buffer
  fvec_t *out = new_fvec(1);    // input buffer
  aubio_peakpicker_t *o = new_aubio_peakpicker();
  aubio_peakpicker_set_threshold(o, (smpl_t)0.3);

  aubio_peakpicker_do(o, in, out);
  aubio_peakpicker_do(o, in, out);
  aubio_peakpicker_do(o, in, out);
  aubio_peakpicker_do(o, in, out);

  del_aubio_peakpicker(o);
  del_fvec(out);
  del_fvec(in);
  return test_low_latency() || test_spike_recovery() || test_louder_before() ||
         test_masking() || test_mean_before();
}

// The frames that the low-latency picker reports of the peaks at `frames`,
// with these heights, in an input of n frames that is 0 elsewhere: a bit each
static uint_t found_peaks(aubio_peakpicker_t *p, const uint_t *frames,
                          const double *heights, uint_t n_peaks, uint_t n) {
  fvec_t *in = new_fvec(1), *out = new_fvec(1);
  uint_t i, j, found = 0;
  for (i = 0; i < n; i++) {
    in->data[0] = 0;
    for (j = 0; j < n_peaks; j++)
      if (frames[j] == i)
        in->data[0] = (smpl_t)heights[j];
    aubio_peakpicker_do(p, in, out);
    for (j = 0; j < n_peaks; j++)
      if (out->data[0] > 0 && frames[j] == i)
        found |= 1U << j;
  }
  del_fvec(in);
  del_fvec(out);
  return found;
}

// After a peak of 10, one of 3 is hidden 4 frames later and found 24 frames
// later: the threshold is higher by what the first stood out, 8.6, which has
// fallen to 3.5 and then to 0.04 by a factor of .8 a frame.
static int test_masking(void) {
  const uint_t frames[] = {20, 24, 44};
  const double heights[] = {10., 3., 3.};
  const smpl_t decays[] = {0., (smpl_t).8};
  const uint_t expected[] = {7, 5};
  uint_t c, k, err = 0;
  for (c = 0; c < 2; c++) {
    aubio_peakpicker_t *p = new_aubio_peakpicker();
    if (!p)
      return 1;
    aubio_peakpicker_set_threshold(p, (smpl_t).1);
    if (aubio_peakpicker_set_masking(p, decays[c]) ||
        aubio_peakpicker_set_low_latency(p, 1, 2, 6, (smpl_t).999))
      return 1;
    // refused, and the decay stays
    EXPECT_LOGGED(if (!aubio_peakpicker_set_masking(p, 1.)) return 1);
    EXPECT_LOGGED(if (!aubio_peakpicker_set_masking(p, -1.)) return 1);
    // the second time, after a peak of 10 on the last frame and a reset: then
    // nothing hides the first peak
    for (k = 0; k < 2; k++) {
      const uint_t last = 49;
      const double ten = 10.;
      uint_t found = found_peaks(p, frames, heights, 3, 50);
      if (found != expected[c]) {
        PRINT_ERR("masking %f: found peaks %x, expected %x\n",
                  (double)decays[c], found, expected[c]);
        err = 1;
      }
      found_peaks(p, &last, &ten, 1, 50);
      aubio_peakpicker_reset(p);
      {
        const uint_t first = 0;
        const double three = 3.;
        if (found_peaks(p, &first, &three, 1, 1) != 1) {
          PRINT_ERR("masking %f: a reset left the last onset\n",
                    (double)decays[c]);
          err = 1;
        }
      }
      aubio_peakpicker_reset(p);
    }
    del_aubio_peakpicker(p);
  }
  return err;
}

// A lone peak of 1 stands out by 1 from the frames before it, and by 2/3 from
// a mean that holds it too
static int test_mean_before(void) {
  const uint_t frame = 10;
  const double height = 1.;
  // 0 is the mean that holds the peak. 100 is more than there are: it takes 2
  const uint_t before[] = {0, 1, 2, 100};
  uint_t c, err = 0;
  for (c = 0; c < 4; c++) {
    aubio_peakpicker_t *p = new_aubio_peakpicker();
    if (!p)
      return 1;
    aubio_peakpicker_set_threshold(p, (smpl_t).8);
    aubio_peakpicker_set_mean_before(p, before[c]);
    if (aubio_peakpicker_set_low_latency(p, 1, 2, 2, (smpl_t).999))
      return 1;
    if (found_peaks(p, &frame, &height, 1, 20) != (before[c] > 0)) {
      PRINT_ERR("mean of %d frames before: wrong peaks\n", before[c]);
      err = 1;
    }
    del_aubio_peakpicker(p);
  }
  return err;
}

// A peak of 1 every 8 frames, each below a third of a peak of 10 at frame 40
// that hides them. SPIKE: the input is 20 dB louder for that frame only, and
// the peaks come back once the picker has forgotten it. The others are not
// lone spikes, and must keep the running maximum up: PAD, the input stays
// loud after the peak; PAD_ENDS, for 40 frames only; STOP, it was loud before;
// OFF, no recovery is set.
static int test_spike_recovery(void) {
  enum { SPIKE, PAD, PAD_ENDS, STOP, OFF, N_CASES };
  const uint_t hold = 30, settle = 3, gap = 12, spike = 40, n = 160;
  uint_t c, i, err = 0;
  fvec_t *in = new_fvec(1), *out = new_fvec(1);
  if (!in || !out)
    return 1;
  for (c = 0; c < N_CASES; c++) {
    uint_t early = 0, late = 0, before = 0;
    aubio_peakpicker_t *p = new_aubio_peakpicker();
    if (!p)
      return 1;
    aubio_peakpicker_set_threshold(p, (smpl_t).3);
    if (aubio_peakpicker_set_low_latency(p, 1, 2, 6, (smpl_t).998))
      return 1;
    if (aubio_peakpicker_set_spike_recovery(p, c == OFF ? 0 : hold, settle, gap,
                                            0))
      return 1;
    // a peak must be over before the frames after it can tell anything: this
    // is refused, and changes nothing
    EXPECT_LOGGED(
        if (!aubio_peakpicker_set_spike_recovery(p, 3, 3, gap, 0)) return 1);
    for (i = 0; i < n; i++) {
      smpl_t level = (smpl_t).01;
      in->data[0] = i == spike ? (smpl_t)10. : (smpl_t)(i % 8 == 4);
      if (i == spike || (c == PAD && i > spike) || (c == STOP && i < spike) ||
          (c == PAD_ENDS && i > spike && i <= spike + 40))
        level = 1.;
      aubio_peakpicker_do_level(p, in, level, out);
      if (out->data[0] == 0)
        continue;
      if (i < spike)
        before++;
      else if (i > spike + hold)
        late++;
      else if (i > spike)
        early++;
    }
    PRINT_MSG("spike recovery, case %d: %d peaks before, %d in the %d frames "
              "after, %d later\n",
              c, before, early, hold, late);
    if (before != 5 || early != 0)
      err = 1;
    if (late != (c == SPIKE ? 11 : 0))
      err = 1;
    del_aubio_peakpicker(p);
  }
  del_fvec(in);
  del_fvec(out);
  return err;
}

// A peak every 8 frames, of 10 up to frame 99 in an input with a level of 1,
// then of 1 in a quieter one. They come back once it has been more than 15 dB
// quieter for 60 frames. ACCENTS: a frame in 48 is as loud as before, as the
// first beat of a bar, so they stay hidden. TWICE: it gets 20 dB quieter again
// at frame 110, with peaks of .1, and the 60 frames count from there too.
// POP: a lone spike in the first of those frames, forgotten after another 30.
// TAIL: a lone spike with a tail, in quiet music. The peak of the tail is
// forgotten with the spike, and must not come back from the last 60 frames.
static int test_louder_before(void) {
  enum { DROP_12, DROP_18, DROP_40, ACCENTS, TWICE, POP, TAIL, N_CASES };
  const uint_t hold = 30, settle = 3, gap = 12, forget = 60, drop = 100;
  const double quiet[N_CASES] = {.063, .0158, 1e-4, 1e-3, 1e-2, 1e-3, 1e-4};
  // the first peak found after the drop, 0 for none
  const uint_t expected[N_CASES] = {0, 164, 164, 0, 172, 196, 164};
  uint_t c, i, err = 0;
  fvec_t *in = new_fvec(1), *out = new_fvec(1);
  if (!in || !out)
    return 1;
  for (c = 0; c < N_CASES; c++) {
    uint_t first = 0, missed = 0;
    aubio_peakpicker_t *p = new_aubio_peakpicker();
    if (!p)
      return 1;
    aubio_peakpicker_set_threshold(p, (smpl_t).3);
    if (aubio_peakpicker_set_low_latency(p, 1, 2, 6, (smpl_t).998))
      return 1;
    if (aubio_peakpicker_set_spike_recovery(p, hold, settle, gap, forget))
      return 1;
    // refused, as above: the first of these frames still hold the louder music
    EXPECT_LOGGED(if (!aubio_peakpicker_set_spike_recovery(p, hold, settle, gap,
                                                           settle)) return 1);
    for (i = 0; i < 260; i++) {
      double level = i < drop ? 1. : quiet[c], peak = i < drop ? 10. : 1.;
      if (c == ACCENTS && i % 48 == 0)
        level = 1.;
      if (c == TWICE && i >= 110) {
        level = 1e-4;
        peak = .1;
      }
      if (c == POP && i == 108) {
        level = .015;
        peak = 5.;
      }
      if (c == TAIL) {
        level = i == drop ? 1. : i > drop && i < 112 ? 1e-2 : 1e-4;
        peak = i == drop ? 100. : i == 108 ? 10. : 1.;
      }
      in->data[0] = (smpl_t)(i % 8 == 4 ? peak : 0.);
      aubio_peakpicker_do_level(p, in, (smpl_t)level, out);
      if (i < 112 || i % 8 != 4)
        continue;
      if (out->data[0] == 0)
        missed += first != 0;
      else if (!first)
        first = i;
    }
    PRINT_MSG("louder before, case %d: first peak at frame %d, expected %d, "
              "%d missed after it\n",
              c, first, expected[c], missed);
    if (first != expected[c] || missed)
      err = 1;
    del_aubio_peakpicker(p);
  }
  del_fvec(in);
  del_fvec(out);
  return err;
}

// the low-latency mode reports a peak on the frame that holds it; the
// default picker reports it two frames later
static int test_low_latency(void) {
  const double values[] = {0, 0, 0, 1,  .5, .2, 0, 0, 0,
                           0, 0, 0, .1, .8, .3, 0, 0, 0};
  const uint_t n = sizeof(values) / sizeof(values[0]);
  const uint_t peaks[] = {3, 13};
  uint_t i, found[2] = {0, 0}, mode, err = 0;
  fvec_t *in = new_fvec(1), *out = new_fvec(1);
  aubio_peakpicker_t *p = new_aubio_peakpicker();
  if (!in || !out || !p)
    return 1;

  // pre_max must not exceed pre_avg, pre_avg must be at least 1, and the
  // decay must be in (0, 1]
  EXPECT_LOGGED(
      if (!aubio_peakpicker_set_low_latency(p, 1, 3, 2, .5)) return 1);
  EXPECT_LOGGED(
      if (!aubio_peakpicker_set_low_latency(p, 1, 0, 0, .5)) return 1);
  EXPECT_LOGGED(if (!aubio_peakpicker_set_low_latency(p, 1, 1, 2, 0)) return 1);
  EXPECT_LOGGED(if (!aubio_peakpicker_set_low_latency(p, 1, 1, 2, 2)) return 1);
  if (aubio_peakpicker_get_low_latency(p) != 0)
    return 1;

  for (mode = 0; mode < 2; mode++) {
    del_aubio_peakpicker(p);
    p = new_aubio_peakpicker();
    aubio_peakpicker_set_threshold(p, (smpl_t)(mode ? 0.1 : 0.3));
    if (mode && aubio_peakpicker_set_low_latency(p, 1, 2, 6, (smpl_t).99))
      return 1;
    if (aubio_peakpicker_get_low_latency(p) != mode)
      return 1;
    found[0] = found[1] = 0;
    for (i = 0; i < n; i++) {
      in->data[0] = (smpl_t)values[i];
      aubio_peakpicker_do(p, in, out);
      if (out->data[0] != 0) {
        uint_t k = (i < 9) ? 0 : 1;
        // low latency: on the peak; default: two frames after it
        uint_t expected = peaks[k] + (mode ? 0 : 2);
        PRINT_MSG("%s picker: peak %d found at frame %d\n",
                  mode ? "low-latency" : "default", peaks[k], i);
        if (i != expected) {
          PRINT_ERR("peak %d found at frame %d, expected %d\n", peaks[k], i,
                    expected);
          err = 1;
        }
        found[k]++;
      }
    }
    if (found[0] != 1 || found[1] != 1) {
      PRINT_ERR("%s picker found %d and %d peaks, expected 1 and 1\n",
                mode ? "low-latency" : "default", found[0], found[1]);
      err = 1;
    }
  }
  del_aubio_peakpicker(p);
  del_fvec(in);
  del_fvec(out);
  return err;
}
