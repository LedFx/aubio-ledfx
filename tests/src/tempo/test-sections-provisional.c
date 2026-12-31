/* the provisional drop start of aubio_sections_t */
#include <aubio.h>
#include "utils_tests.h"
#include "src/tempo/sections-provisional-fixture.h"

// the synthetic signal of the fixture (scripts/sections/
// export_provisional.py, fixture_signal): kick, hats and bass, a pad alone
// from beat PFIX_QUIET, and the first part again, louder, from beat
// PFIX_LOUD
static void fixture_signal(fvec_t *x) {
  const double two_pi = 6.283185307179586, beat = 60. / PFIX_BPM;
  uint_t i, seed = 1;
  for (i = 0; i < x->length; i++) {
    double t = (double)i / PFIX_SR, tb = fmod(t, beat);
    double th = fmod(t + beat / 2, beat), noise, s = 0.;
    noise = utils_lcg_noise(&seed);
    if (t < PFIX_QUIET * beat || t >= PFIX_LOUD * beat) {
      double g = t < PFIX_QUIET * beat ? 1. : 3.;
      s += g * 0.5 * exp(-tb / 0.05) * sin(two_pi * 55. * tb);
      s += g * 0.08 * noise * exp(-th / 0.015);
      s += g * 0.2 * sin(two_pi * 55. * t) * (1. - exp(-tb / 0.1));
    } else {
      s += 0.1 * (sin(two_pi * 220. * t) + sin(two_pi * 277.2 * t) +
                  sin(two_pi * 329.6 * t));
    }
    x->data[i] = (smpl_t)s;
  }
}

typedef struct {
  uint_t n[4], first[4]; /* how often each state came, and when first */
  uint_t order;          /* non-zero: a state out of its order */
  uint_t unconfirmed;    /* confirmed without a drop start */
  uint_t moved;          /* a beat analysed on another hop than in the
                            fixture */
  double sum;            /* of the probabilities */
} seen_t;

// run x through sections with a tempo object of its own; hops from stop on
// are silent. outs: the outputs of each hop (hops x AUBIO_SECTIONS_NOUT),
// prob: the probabilities
static seen_t run(const fvec_t *x, aubio_sections_t *s, uint_t stop,
                  fmat_t *outs, fvec_t *prob) {
  uint_t hop = PFIX_HOP, n, i, waiting = 0, nbeats = 0;
  seen_t r = {{0, 0, 0, 0}, {0, 0, 0, 0}, 0, 0, 0, 0.};
  aubio_tempo_t *t = new_aubio_tempo("specflux", 4096, hop, PFIX_SR);
  fvec_t *in = new_fvec(hop), *tout = new_fvec(1);
  fvec_t *out = new_fvec(AUBIO_SECTIONS_NOUT);
  for (n = 0; (n + 1) * hop <= x->length; n++) {
    uint_t state;
    double p;
    for (i = 0; i < hop; i++)
      in->data[i] = n < stop ? x->data[n * hop + i] : (smpl_t)0.;
    aubio_tempo_do(t, in, tout);
    aubio_sections_do(s, in, t, out);
    if (aubio_sections_get_beats(s) != nbeats) {
      if (nbeats >= PFIX_NBEATS || pfix_beat_hop[nbeats] != n)
        r.moved = 1;
      nbeats = aubio_sections_get_beats(s);
    }
    state = aubio_sections_get_provisional_drop_start(s);
    p = aubio_sections_get_provisional_probability(s);
    if (state > 3 || !(p >= 0. && p <= 1.)) {
      r.order = 1;
      state = 0;
    }
    r.sum += p;
    if (r.n[state]++ == 0)
      r.first[state] = n;
    /* started, then one of confirmed and withdrawn */
    if (state && (state == aubio_sections_provisional_started) == waiting)
      r.order = 1;
    if (state)
      waiting = state == aubio_sections_provisional_started;
    if (state == aubio_sections_provisional_confirmed && out->data[6] != 1.)
      r.unconfirmed++;
    if (outs)
      for (i = 0; i < AUBIO_SECTIONS_NOUT; i++)
        outs->data[n][i] = out->data[i];
    if (prob)
      prob->data[n] = (smpl_t)p;
  }
  del_aubio_tempo(t);
  del_fvec(in);
  del_fvec(tout);
  del_fvec(out);
  return r;
}

int main(void) {
  uint_t nhops = PFIX_SR * PFIX_SECONDS / PFIX_HOP, n, i, k, err = 0;
  uint_t noff = 0;
  double maxdiff = 0.;
  fvec_t *x = new_fvec(PFIX_SR * PFIX_SECONDS), *prob = new_fvec(nhops);
  fmat_t *a = new_fmat(nhops, AUBIO_SECTIONS_NOUT);
  fmat_t *b = new_fmat(nhops, AUBIO_SECTIONS_NOUT);
  aubio_sections_t *off = new_aubio_sections(1024, PFIX_HOP, PFIX_SR);
  aubio_sections_t *on = new_aubio_sections(1024, PFIX_HOP, PFIX_SR);
  seen_t r, q;
  fixture_signal(x);

  // off by default: no state, no probability
  if (aubio_sections_get_provisional(off))
    err = 1;
  r = run(x, off, nhops, a, NULL);
  if (r.n[0] != nhops || r.sum != 0.)
    err = 1;

  // on: the outputs of aubio_sections_do() are the same, to the bit
  if (aubio_sections_set_provisional(on, 1) ||
      !aubio_sections_get_provisional(on))
    err = 1;
  r = run(x, on, nhops, b, prob);
  for (n = 0; n < nhops; n++)
    for (i = 0; i < AUBIO_SECTIONS_NOUT; i++)
      if (a->data[n][i] != b->data[n][i])
        err = 1;
  if (err)
    PRINT_MSG("on and off differ\n");
  if (r.order || r.unconfirmed)
    err = 1;

  // the probabilities and the states are those of the reference in Python,
  // as long as the beats fall on the hops of the export. Trees give steps: a
  // feature that rounds to the other side of a split with another compiler
  // or libm moves the probability of a hop a little, so a few hops may differ
  for (n = 0, k = 0; n < nhops; n++) {
    double want = 0., d;
    if (k < PFIX_NPROB && pfix_hop[k] == n)
      want = (double)pfix_prob[k++];
    d = fabs((double)prob->data[n] - want);
    if (d > 1e-4)
      noff++;
    if (d > maxdiff)
      maxdiff = d;
  }
  PRINT_MSG("fixture: %d hops with a probability, %d off by over 1e-4,"
            " max |C - Python| %.2e\n",
            PFIX_NPROB, noff, maxdiff);
  if (r.moved) {
    PRINT_MSG("the beats are not on the hops of the export, so the"
              " comparison is skipped; if the beat tracker changed, rerun"
              " scripts/sections/export_provisional.py\n");
  } else {
    if (noff > PFIX_NPROB / 10 || maxdiff > 0.1)
      err = 1;
    if (r.n[1] + r.n[2] + r.n[3] != PFIX_NEVENTS)
      err = 1;
    for (k = 0; k < 2 && k < PFIX_NEVENTS; k++)
      if (r.first[pfix_events[2 * k + 1]] != pfix_events[2 * k])
        err = 1;
  }
  if (r.n[1] == 0 || r.n[2] == 0) {
    PRINT_MSG("no provisional drop start was confirmed\n");
    err = 1;
  }

  // after a reset it stays on, and gives what a new object gives
  aubio_sections_reset(on);
  if (!aubio_sections_get_provisional(on) ||
      aubio_sections_get_provisional_drop_start(on) ||
      aubio_sections_get_provisional_probability(on) != 0.)
    err = 1;
  q = run(x, on, nhops, NULL, NULL);
  if (q.sum != r.sum || q.n[1] != r.n[1] || q.first[1] != r.first[1] ||
      q.first[2] != r.first[2]) {
    PRINT_MSG("after a reset the provisional drop starts differ\n");
    err = 1;
  }

  // the music stops right after a provisional drop start: it is withdrawn,
  // within 2 s, and silence brings no other
  aubio_sections_reset(on);
  q = run(x, on, r.first[1] + 1, NULL, NULL);
  if (q.n[1] != 1 || q.n[2] != 0 || q.n[3] != 1 || q.order ||
      q.first[3] > r.first[1] + 2 * PFIX_SR / PFIX_HOP) {
    PRINT_MSG("in silence: %d started, %d confirmed, %d withdrawn\n", q.n[1],
              q.n[2], q.n[3]);
    err = 1;
  }

  // turned off again: no state, no probability
  aubio_sections_set_provisional(on, 0);
  r = run(x, on, nhops, NULL, NULL);
  if (r.n[0] != nhops)
    err = 1;

  // other rates and hops run
  {
    aubio_sections_t *s = new_aubio_sections(2048, 1024, 44100);
    aubio_tempo_t *t = new_aubio_tempo("specflux", 4096, 1024, 44100);
    fvec_t *in = new_fvec(1024), *tout = new_fvec(1);
    fvec_t *out = new_fvec(AUBIO_SECTIONS_NOUT);
    uint_t seed = 1;
    aubio_sections_set_provisional(s, 1);
    for (n = 0; n < 2000; n++) {
      for (i = 0; i < in->length; i++)
        in->data[i] = (smpl_t)(utils_lcg_noise(&seed) *
                               exp(-(double)((n * 1024 + i) % 21000) / 2000.));
      aubio_tempo_do(t, in, tout);
      aubio_sections_do(s, in, t, out);
      if (!(aubio_sections_get_provisional_probability(s) <= 1.))
        err = 1;
    }
    del_aubio_sections(s);
    del_aubio_tempo(t);
    del_fvec(in);
    del_fvec(tout);
    del_fvec(out);
  }

  del_aubio_sections(off);
  del_aubio_sections(on);
  del_fvec(x);
  del_fvec(prob);
  del_fmat(a);
  del_fmat(b);
  aubio_cleanup();
  return err;
}
