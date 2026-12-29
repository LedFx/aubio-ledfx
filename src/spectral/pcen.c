/*
  Copyright (C) 2026 the aubio-ledfx contributors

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

/*
  The smoothing coefficient, the gain control and the compression below are
  ported from librosa.pcen (librosa/core/spectrum.py, librosa 1.1.0), which
  is distributed under the following licence:

  ISC License

  Copyright (c) 2013--2026, librosa development team.

  Permission to use, copy, modify, and/or distribute this software for any
  purpose with or without fee is hereby granted, provided that the above
  copyright notice and this permission notice appear in all copies.

  THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
  WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
  MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
  ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
  WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
  ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
  OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
*/

#include "aubio_priv.h"
#include "fvec.h"
#include "spectral/pcen.h"

#if !HAVE_AUBIO_DOUBLE
#define PCEN_LOG1P log1pf
#define PCEN_EXPM1 expm1f
#else
#define PCEN_LOG1P log1p
#define PCEN_EXPM1 expm1
#endif

/* librosa.pcen defaults */
#define AUBIO_PCEN_DEFAULT_TIME_CONSTANT ((smpl_t)0.4)
#define AUBIO_PCEN_DEFAULT_GAIN ((smpl_t)0.98)
#define AUBIO_PCEN_DEFAULT_BIAS ((smpl_t)2.)
#define AUBIO_PCEN_DEFAULT_POWER ((smpl_t)0.5)
#define AUBIO_PCEN_DEFAULT_EPS ((smpl_t)1.e-6)

struct _aubio_pcen_t {
  uint_t n_channels;
  uint_t hop_size;
  uint_t samplerate;
  smpl_t time_constant; /* seconds */
  smpl_t b;             /* smoothing coefficient */
  smpl_t gain;          /* exponent of the gain control */
  smpl_t bias;          /* bias of the compression */
  smpl_t power;         /* exponent of the compression */
  smpl_t eps;           /* floor added to the smoothed level */
  smpl_t bias_power;    /* bias ^ power */
  smpl_t *level;        /* smoothed level of each channel */
  uint_t seeded;        /* 0 until the first frame has set level */
};

aubio_pcen_t *new_aubio_pcen(uint_t n_channels, uint_t hop_size,
                             uint_t samplerate) {
  aubio_pcen_t *o;
  if ((sint_t)n_channels < 1) {
    AUBIO_ERR("pcen: got n_channels %d, but can not be < 1\n", n_channels);
    return NULL;
  }
  if ((sint_t)hop_size < 1) {
    AUBIO_ERR("pcen: got hop_size %d, but can not be < 1\n", hop_size);
    return NULL;
  }
  if ((sint_t)samplerate < 1) {
    AUBIO_ERR("pcen: got samplerate %d, but can not be < 1\n", samplerate);
    return NULL;
  }
  o = AUBIO_NEW(aubio_pcen_t);
  if (!o) {
    return NULL;
  }
  o->level = AUBIO_ARRAY(smpl_t, n_channels);
  if (!o->level) {
    AUBIO_FREE(o);
    return NULL;
  }
  o->n_channels = n_channels;
  o->hop_size = hop_size;
  o->samplerate = samplerate;
  o->gain = AUBIO_PCEN_DEFAULT_GAIN;
  o->bias = AUBIO_PCEN_DEFAULT_BIAS;
  o->power = AUBIO_PCEN_DEFAULT_POWER;
  o->eps = AUBIO_PCEN_DEFAULT_EPS;
  o->bias_power = POW(o->bias, o->power);
  aubio_pcen_set_time_constant(o, AUBIO_PCEN_DEFAULT_TIME_CONSTANT);
  aubio_pcen_reset(o);
  return o;
}

void del_aubio_pcen(aubio_pcen_t *o) {
  if (!o)
    return;
  AUBIO_FREE(o->level);
  AUBIO_FREE(o);
}

void aubio_pcen_reset(aubio_pcen_t *o) {
  uint_t j;
  for (j = 0; j < o->n_channels; j++) {
    o->level[j] = 0.;
  }
  o->seeded = 0;
}

void aubio_pcen_do(aubio_pcen_t *o, const fvec_t *in, fvec_t *out) {
  uint_t j;
  const smpl_t b = o->b, a = (smpl_t)1. - o->b;
  const smpl_t gain = o->gain, bias = o->bias, power = o->power;
  const smpl_t eps = o->eps, bias_power = o->bias_power;
  if (in->length != o->n_channels || out->length != o->n_channels) {
    AUBIO_ERR("pcen: expected %d channels, got an input of %d and an"
              " output of %d\n",
              o->n_channels, in->length, out->length);
    return;
  }
  for (j = 0; j < o->n_channels; j++) {
    smpl_t e = in->data[j], m, x;
    /* a negative, NaN or infinite value would stay in the smoother */
    if (!((double)e >= 0.) || !isfinite(e)) {
      e = 0.;
    }
    /* one-pole low-pass, as scipy.signal.lfilter([b], [1, b - 1]) */
    if (o->seeded) {
      m = b * e + a * o->level[j];
    } else {
      m = e;
    }
    o->level[j] = m;
    /* adaptive gain control: e / (eps + m) ^ gain */
    x = e * EXP(-gain * LOG(eps + m));
    /* dynamic range compression */
    if ((double)power == 0.) {
      out->data[j] = PCEN_LOG1P(x);
    } else if ((double)bias == 0.) {
      out->data[j] = POW(x, power);
    } else {
      out->data[j] = bias_power * PCEN_EXPM1(power * PCEN_LOG1P(x / bias));
    }
  }
  o->seeded = 1;
}

uint_t aubio_pcen_set_time_constant(aubio_pcen_t *o, smpl_t time_constant) {
  double t, b;
  if (!((double)time_constant > 0.) || !isfinite(time_constant)) {
    AUBIO_ERR("pcen: time_constant should be > 0, got %f\n",
              (double)time_constant);
    return AUBIO_FAIL;
  }
  /* time constant in frames */
  t = (double)time_constant * o->samplerate / o->hop_size;
  /* librosa: b = (sqrt(1 + 4 t^2) - 1) / (2 t^2), written here without the
     cancellation that loses precision for long time constants */
  b = 2. / (sqrt(1. + 4. * t * t) + 1.);
  if (!(b > 0.)) {
    AUBIO_ERR("pcen: time_constant %f is too long\n", (double)time_constant);
    return AUBIO_FAIL;
  }
  o->time_constant = time_constant;
  o->b = (smpl_t)b;
  return AUBIO_OK;
}

smpl_t aubio_pcen_get_time_constant(const aubio_pcen_t *o) {
  return o->time_constant;
}

uint_t aubio_pcen_set_smoothing(aubio_pcen_t *o, smpl_t b) {
  if (!((double)b > 0.) || !((double)b <= 1.)) {
    AUBIO_ERR("pcen: smoothing should be > 0 and <= 1, got %f\n", (double)b);
    return AUBIO_FAIL;
  }
  o->b = b;
  /* inverse of the formula above: t = sqrt(1 - b) / b frames */
  o->time_constant =
      (smpl_t)(sqrt(1. - (double)b) / (double)b * o->hop_size / o->samplerate);
  return AUBIO_OK;
}

smpl_t aubio_pcen_get_smoothing(const aubio_pcen_t *o) { return o->b; }

uint_t aubio_pcen_set_gain(aubio_pcen_t *o, smpl_t gain) {
  if (!((double)gain >= 0.) || !isfinite(gain)) {
    AUBIO_ERR("pcen: gain should be >= 0, got %f\n", (double)gain);
    return AUBIO_FAIL;
  }
  o->gain = gain;
  return AUBIO_OK;
}

smpl_t aubio_pcen_get_gain(const aubio_pcen_t *o) { return o->gain; }

uint_t aubio_pcen_set_bias(aubio_pcen_t *o, smpl_t bias) {
  if (!((double)bias >= 0.) || !isfinite(bias)) {
    AUBIO_ERR("pcen: bias should be >= 0, got %f\n", (double)bias);
    return AUBIO_FAIL;
  }
  o->bias = bias;
  o->bias_power = POW(o->bias, o->power);
  return AUBIO_OK;
}

smpl_t aubio_pcen_get_bias(const aubio_pcen_t *o) { return o->bias; }

uint_t aubio_pcen_set_power(aubio_pcen_t *o, smpl_t power) {
  if (!((double)power >= 0.) || !isfinite(power)) {
    AUBIO_ERR("pcen: power should be >= 0, got %f\n", (double)power);
    return AUBIO_FAIL;
  }
  o->power = power;
  o->bias_power = POW(o->bias, o->power);
  return AUBIO_OK;
}

smpl_t aubio_pcen_get_power(const aubio_pcen_t *o) { return o->power; }

uint_t aubio_pcen_set_eps(aubio_pcen_t *o, smpl_t eps) {
  if (!((double)eps > 0.) || !isfinite(eps)) {
    AUBIO_ERR("pcen: eps should be > 0, got %f\n", (double)eps);
    return AUBIO_FAIL;
  }
  o->eps = eps;
  return AUBIO_OK;
}

smpl_t aubio_pcen_get_eps(const aubio_pcen_t *o) { return o->eps; }
