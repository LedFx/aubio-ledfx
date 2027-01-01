/* the clock of tempo/livebeat.c, which runs on through what the network misses
   or finds too much. It is given beats, without a network. */
#include "tempo/livebeat.c"
#include "utils_tests.h"

#define SR 30000

static aubio_livebeat_t o;

static void begin(void) {
  static float x[64];
  memset(&o, 0, sizeof o);
  o.rate = SR;
  o.hop = 500;
  o.taps = 48;
  o.x = x;
  start(&o);
}

/* a beat, at this many seconds */
static void beat(double at) {
  uint_t i;
  for (i = KEPT - 1; i > 0; i--)
    o.beats[i] = o.beats[i - 1];
  o.beats[0] = at * SR;
  o.count++;
  tell(&o, o.beats[0], 0);
  set_clock(&o);
}

/* the position at this many seconds */
static double position(double at) {
  o.heard = (lsmp_t)(at * SR + .5);
  return aubio_livebeat_get_position(&o);
}

/* silence since the last sound, up to this many seconds */
static void quiet_until(double at) {
  while ((double)(o.heard + o.hop) <= at * SR + .5) {
    o.heard += o.hop;
    o.quiet += o.hop;
    heed_silence(&o);
  }
}

static int near_to(double a, double b) { return fabs(a - b) < 1e-3; }

static void steady(uint_t n) { /* 120 bpm */
  uint_t i;
  begin();
  for (i = 0; i < n; i++)
    beat(1. + .5 * i);
  position(1. + .5 * (n - 1));
}

int main(void) {
  uint_t i, k;
  begin();
  assert(position(3.) == 0.);
  steady(10); /* until 5.5 s */
  assert(near_to(position(5.5), 9.) && near_to(position(5.75), 9.5));
  assert(fabs((double)aubio_livebeat_get_bpm(&o) - 120.) < .01);
  assert(aubio_livebeat_get_confidence(&o) == 1);

  /* the beat at 6 s is missed */
  assert(near_to(position(6.25), 10.5));
  beat(6.5);
  assert(near_to(position(6.5), 11.));
  assert(fabs((double)aubio_livebeat_get_bpm(&o) - 120.) < .01);

  /* one is found where none is: the clock doesn't move */
  beat(6.75);
  assert(near_to(position(6.75), 11.5));
  beat(7.);
  assert(near_to(position(7.), 12.));

  /* a beat that is 40 ms late moves it by half of that */
  steady(10);
  beat(6.04);
  assert(near_to(position(6.04), 10.04));

  /* the music moves by half a beat: it follows from the second beat on */
  steady(10);
  beat(5.75 + .5);
  assert(near_to(position(6.25), 10.5));
  beat(6.75);
  assert(near_to(position(6.75), floor(position(6.75) + .5)));
  for (i = 0; i < 4; i++) {
    beat(7.25 + .5 * i);
    assert(near_to(off_beat(position(7.25 + .5 * i)), 0.));
  }

  /* silence: after a beat of it, it stays on the last beat */
  steady(10);
  quiet_until(5.9);
  assert(near_to(position(5.9), 9.8) && !aubio_livebeat_is_holding(&o));
  quiet_until(7.6);
  assert(position(7.6) == 10. && aubio_livebeat_get_confidence(&o) == 0);
  quiet_until(60.);
  assert(position(60.) == 10. && aubio_livebeat_get_count(&o) == 10);
  /* sound, and then a beat: it goes on from there, without a jump */
  o.quiet = 0;
  assert(position(60.2) == 10.);
  beat(60.3);
  assert(near_to(position(60.3), 11.) && near_to(position(60.55), 11.5));

  /* a hold of 2 s: the beats go on, and are said to be assumed */
  steady(10);
  assert(aubio_livebeat_set_hold_s(&o, 2) == 0);
  quiet_until(5.95);
  assert(!aubio_livebeat_is_holding(&o)); /* not between two hits */
  assert(aubio_livebeat_get_count(&o) == 10);
  quiet_until(6.);
  assert(aubio_livebeat_is_holding(&o)); /* also for the first one of them */
  assert(aubio_livebeat_get_count(&o) == 11);
  quiet_until(7.1); /* sound ended at 5.5 s: beats at 6, 6.5 and 7 s */
  assert(aubio_livebeat_is_holding(&o));
  assert(aubio_livebeat_get_count(&o) == 13);
  assert(near_to((double)aubio_livebeat_get_last_s(&o), 7.));
  assert(aubio_livebeat_get_last(&o) == 7 * SR);
  assert(near_to((double)aubio_livebeat_get_last_ms(&o) / 1000., 7.));
  assert(near_to(position(7.1), 12.2));
  /* the music is back, and so is its beat, once */
  o.quiet = 0;
  o.b[0] = 0.f;
  o.b[1] = 3.f;
  o.b[2] = 0.f;
  o.nframes = (unsigned long long)(7.01 * RATE / STEP) - AHEAD;
  find_beat(&o);
  assert(aubio_livebeat_get_count(&o) == 13);
  assert(!aubio_livebeat_is_holding(&o));
  assert(fabs(position(7.1) - 12.2) < .03);

  /* and it doesn't count that beat again if the hold has just ended */
  for (i = 0; i < 2; i++) {
    steady(10);
    aubio_livebeat_set_hold_s(&o, 2);
    quiet_until(i ? 7.55 : 7.5);
    assert(o.resting == i && aubio_livebeat_get_count(&o) == 14);
    o.quiet = 0;
    o.b[0] = 0.f;
    o.b[1] = 3.f;
    o.b[2] = 0.f;
    o.nframes = (unsigned long long)(7.54 * RATE / STEP + .5) - AHEAD;
    find_beat(&o);
    assert(!o.resting && aubio_livebeat_get_count(&o) == 14);
    assert(fabs(position(7.54) - 13.) < .1);
  }

  /* at its end it rests */
  steady(10);
  aubio_livebeat_set_hold_s(&o, (smpl_t)1.9);
  quiet_until(20.);
  assert(position(20.) == 12. && !aubio_livebeat_is_holding(&o));
  assert(aubio_livebeat_get_count(&o) == 13);

  /* nothing is assumed while the tempo isn't known */
  steady(1);
  aubio_livebeat_set_hold_s(&o, 10);
  quiet_until(5.);
  assert(aubio_livebeat_get_count(&o) == 1);

  /* slow music with silence between its hits, from the first beat on */
  begin();
  for (i = 0; i < 12; i++) {
    double at = 1. + .8 * i;
    o.quiet = 0;
    position(at);
    beat(at);
    quiet_until(at + .78);
    /* it never rests, and the network is always heard */
    assert(!o.resting && !aubio_livebeat_is_holding(&o));
    assert((double)o.quiet < longest_beat(&o));
    /* the tempo is known from the third beat on */
    if (i >= 2)
      assert(fabs(off_beat(position(at + .78) - .975)) < .01);
  }
  assert(fabs((double)aubio_livebeat_get_bpm(&o) - 75.) < .01);

  /* it counts the first beats at any tempo */
  for (k = 40; k <= 240; k += 20) {
    begin();
    for (i = 0; i < 8; i++) {
      beat(1. + 60. / k * i);
      assert(near_to(position(1. + 60. / k * i), i));
    }
  }

  /* a pause isn't the time between two beats */
  steady(2);
  beat(61.);
  assert(aubio_livebeat_get_bpm(&o) == 0);
  steady(10);
  quiet_until(30.);
  for (i = 0; i < 4; i++) {
    o.quiet = 0;
    position(30. + .5 * i);
    beat(30. + .5 * i);
    assert(fabs((double)aubio_livebeat_get_bpm(&o) - 120.) < .01);
  }
  aubio_livebeat_set_hold_s(&o, 2);
  quiet_until(60.);
  assert(o.resting && near_to(o.rest_at, floor(clock_position(&o, 33.5 * SR))));

  /* a hop that is longer than a beat tells each that is assumed */
  steady(10);
  o.hop = 2 * SR;
  aubio_livebeat_set_hold_s(&o, 3);
  o.heard += o.hop;
  o.quiet += o.hop;
  heed_silence(&o);
  assert(aubio_livebeat_get_count(&o) == 14 && aubio_livebeat_is_holding(&o));
  o.heard += o.hop;
  o.quiet += o.hop;
  heed_silence(&o); /* the hold ends within this one */
  assert(aubio_livebeat_get_count(&o) == 16 && aubio_livebeat_is_holding(&o));
  assert(aubio_livebeat_get_position(&o) == 15.);
  o.heard += o.hop;
  o.quiet += o.hop;
  heed_silence(&o);
  assert(aubio_livebeat_get_count(&o) == 16 && !aubio_livebeat_is_holding(&o));

  /* whatever the hold and the hop, each beat that is told in silence is said to
     be assumed, also when the hold ends in the same call */
  for (i = 0; i < 200; i++) {
    uint_t told = 10;
    steady(10);
    o.hop = 100 + 97 * i;
    aubio_livebeat_set_hold_s(&o, (smpl_t)(.25 * (1 + i % 16)));
    for (k = 0; k * o.hop < 6 * SR; k++) {
      o.heard += o.hop;
      o.quiet += o.hop;
      heed_silence(&o);
      assert(aubio_livebeat_get_count(&o) == told ||
             aubio_livebeat_is_holding(&o));
      told = aubio_livebeat_get_count(&o);
    }
    assert(told > 10 && !aubio_livebeat_is_holding(&o));
  }

  /* gaps of up to 3 s are from beat to beat */
  for (i = 0; i < 2; i++) {
    double gap = i ? 3.1 : 2.9;
    begin();
    beat(1.);
    beat(1. + gap);
    beat(1. + 2. * gap);
    assert(near_to((double)aubio_livebeat_get_period_s(&o), i ? 0. : gap));
  }

  /* the time in samples goes on past 32 bits */
  o.last = 4294967296. + 7.;
  assert(aubio_livebeat_get_last(&o) == 7);
  assert(aubio_livebeat_get_last_s(&o) > 143165);

  /* the output for a beat, from 0 to 1 */
  o.b[2] = 0.f;
  assert(aubio_livebeat_get_activation(&o) == (smpl_t).5);
  o.b[2] = 1.f;
  assert(near_to((double)aubio_livebeat_get_activation(&o), .7311));
  o.b[2] = NAN;
  assert(aubio_livebeat_get_activation(&o) == 0);

  /* another tempo after a rest is taken over */
  steady(10);
  quiet_until(10.);
  assert(o.resting);
  for (i = 0; i < 12; i++) {
    o.quiet = 0;
    position(20. + .8 * i);
    beat(20. + .8 * i);
  }
  assert(near_to(o.clock_period / SR, .8));

  assert(aubio_livebeat_set_hold_s(&o, 10) == 0);
  assert(aubio_livebeat_set_hold_s(&o, -1) != 0);
  assert(aubio_livebeat_set_hold_s(&o, 11) != 0);
  assert(aubio_livebeat_set_hold_s(&o, (smpl_t)NAN) != 0);
  assert(aubio_livebeat_get_hold_s(&o) == 10);
  return 0;
}
