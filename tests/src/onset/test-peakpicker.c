#define AUBIO_UNSTABLE 1

#include <aubio.h>
#include "utils_tests.h"
#include "onset/peakpicker_priv.h"

static int test_low_latency (void);
static int test_spike_recovery (void);

int main (void)
{
  uint_t win_s = 1024; // window size
  fvec_t * in = new_fvec (win_s); // input buffer
  fvec_t * out = new_fvec (1); // input buffer
  aubio_peakpicker_t * o = new_aubio_peakpicker();
  aubio_peakpicker_set_threshold (o, (smpl_t)0.3);

  aubio_peakpicker_do(o, in, out);
  aubio_peakpicker_do(o, in, out);
  aubio_peakpicker_do(o, in, out);
  aubio_peakpicker_do(o, in, out);

  del_aubio_peakpicker(o);
  del_fvec(out);
  del_fvec(in);
  return test_low_latency () || test_spike_recovery ();
}

// A peak of 1 every 8 frames, each below a third of a peak of 10 at frame 40
// that hides them. SPIKE: the input is 20 dB louder for that frame only, and
// the peaks come back once the picker has forgotten it. The others are not
// lone spikes, and must keep the running maximum up: PAD, the input stays
// loud after the peak; PAD_ENDS, for 40 frames only; STOP, it was loud before;
// OFF, no recovery is set. With a drop decay, the running maximum falls once
// the input has got quieter, and the peaks come back later: DROP, as STOP;
// DROP_PAD, as PAD_ENDS; both only once it has been quieter for 2 * hold
// frames. Not while it stays loud: LOUD, as PAD; nor in digital silence:
// DROP_SILENT.
static int test_spike_recovery (void)
{
  enum { SPIKE, PAD, PAD_ENDS, STOP, OFF, DROP, DROP_PAD, LOUD, DROP_SILENT,
    N_CASES };
  const uint_t hold = 30, settle = 3, gap = 12, spike = 40, n = 200;
  // the frames after the spike that hide every peak, and the peaks after them
  const uint_t hidden[N_CASES] = { hold, hold, hold, hold, hold, 2 * hold,
    40 + 2 * hold, hold, hold };
  const uint_t late_expected[N_CASES] = { 16, 0, 0, 0, 0, 10, 3, 0, 0 };
  uint_t c, i, err = 0;
  fvec_t *in = new_fvec (1), *out = new_fvec (1);
  if (!in || !out) return 1;
  for (c = 0; c < N_CASES; c++) {
    uint_t early = 0, late = 0, before = 0;
    aubio_peakpicker_t *p = new_aubio_peakpicker ();
    if (!p) return 1;
    aubio_peakpicker_set_threshold (p, (smpl_t).3);
    if (aubio_peakpicker_set_low_latency (p, 1, 2, 6, (smpl_t).998)) return 1;
    if (aubio_peakpicker_set_spike_recovery (p, c == OFF ? 0 : hold, settle,
          gap, (smpl_t)(c >= DROP ? .95 : 1.))) return 1;
    // a peak must be over before the frames after it can tell anything: this
    // is refused, and changes nothing
    if (!aubio_peakpicker_set_spike_recovery (p, 3, 3, gap, 1.)) return 1;
    // and so is a decay that is not in ]0, 1]
    if (!aubio_peakpicker_set_spike_recovery (p, hold, settle, gap, 0.)
        || !aubio_peakpicker_set_spike_recovery (p, hold, settle, gap, 2.))
      return 1;
    for (i = 0; i < n; i++) {
      smpl_t level = (smpl_t).01;
      in->data[0] = i == spike ? (smpl_t)10. : (smpl_t)(i % 8 == 4);
      if (i == spike || ((c == PAD || c == LOUD) && i > spike)
          || ((c == STOP || c == DROP || c == DROP_SILENT) && i < spike)
          || ((c == PAD_ENDS || c == DROP_PAD) && i > spike
            && i <= spike + 40))
        level = 1.;
      else if (c == DROP_SILENT) level = 0.;
      aubio_peakpicker_do_level (p, in, level, out);
      if (out->data[0] == 0) continue;
      if (i < spike) before++;
      else if (i > spike + hidden[c]) late++;
      else if (i > spike) early++;
    }
    PRINT_MSG ("spike recovery, case %d: %d peaks before, %d in the %d frames "
        "after, %d later\n", c, before, early, hidden[c], late);
    if (before != 5 || early != 0) err = 1;
    if (late != late_expected[c]) err = 1;
    del_aubio_peakpicker (p);
  }
  del_fvec (in);
  del_fvec (out);
  return err;
}

// the low-latency mode reports a peak on the frame that holds it; the
// default picker reports it two frames later
static int test_low_latency (void)
{
  const double values[] = { 0, 0, 0, 1, .5, .2, 0, 0, 0, 0, 0, 0, .1, .8,
    .3, 0, 0, 0 };
  const uint_t n = sizeof (values) / sizeof (values[0]);
  const uint_t peaks[] = { 3, 13 };
  uint_t i, found[2] = { 0, 0 }, mode, err = 0;
  fvec_t *in = new_fvec (1), *out = new_fvec (1);
  aubio_peakpicker_t *p = new_aubio_peakpicker ();
  if (!in || !out || !p) return 1;

  // pre_max must not exceed pre_avg, pre_avg must be at least 1, and the
  // decay must be in (0, 1]
  EXPECT_LOGGED (if (!aubio_peakpicker_set_low_latency (p, 1, 3, 2, .5))
      return 1);
  EXPECT_LOGGED (if (!aubio_peakpicker_set_low_latency (p, 1, 0, 0, .5))
      return 1);
  EXPECT_LOGGED (if (!aubio_peakpicker_set_low_latency (p, 1, 1, 2, 0))
      return 1);
  EXPECT_LOGGED (if (!aubio_peakpicker_set_low_latency (p, 1, 1, 2, 2))
      return 1);
  if (aubio_peakpicker_get_low_latency (p) != 0) return 1;

  for (mode = 0; mode < 2; mode++) {
    del_aubio_peakpicker (p);
    p = new_aubio_peakpicker ();
    aubio_peakpicker_set_threshold (p, (smpl_t)(mode ? 0.1 : 0.3));
    if (mode && aubio_peakpicker_set_low_latency (p, 1, 2, 6,
          (smpl_t).99)) return 1;
    if (aubio_peakpicker_get_low_latency (p) != mode) return 1;
    found[0] = found[1] = 0;
    for (i = 0; i < n; i++) {
      in->data[0] = (smpl_t)values[i];
      aubio_peakpicker_do (p, in, out);
      if (out->data[0] != 0) {
        uint_t k = (i < 9) ? 0 : 1;
        // low latency: on the peak; default: two frames after it
        uint_t expected = peaks[k] + (mode ? 0 : 2);
        PRINT_MSG ("%s picker: peak %d found at frame %d\n",
            mode ? "low-latency" : "default", peaks[k], i);
        if (i != expected) {
          PRINT_ERR ("peak %d found at frame %d, expected %d\n", peaks[k],
              i, expected);
          err = 1;
        }
        found[k]++;
      }
    }
    if (found[0] != 1 || found[1] != 1) {
      PRINT_ERR ("%s picker found %d and %d peaks, expected 1 and 1\n",
          mode ? "low-latency" : "default", found[0], found[1]);
      err = 1;
    }
  }
  del_aubio_peakpicker (p);
  del_fvec (in);
  del_fvec (out);
  return err;
}
