/*
  Copyright (C) 2003-2009 Paul Brossier <piem@aubio.org>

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

#include "aubio_priv.h"
#include "fvec.h"
#include "cvec.h"
#include "mathutils.h"
#include "musicutils.h"
#include "spectral/phasevoc.h"
#include "spectral/spectral_priv.h"
#include "pitch/pitchmcomb.h"
#include "pitch/pitchyin.h"
#include "pitch/pitchfcomb.h"
#include "pitch/pitchschmitt.h"
#include "pitch/pitchyinfft.h"
#include "pitch/pitchyinfast.h"
#include "pitch/pitchspecacf.h"
#include "pitch/pitchpyinfft.h"
#include "pitch/pitch.h"

#define DEFAULT_PITCH_SILENCE -50.

/** pitch detection algorithms */
typedef enum {
  aubio_pitcht_yin,     /**< `yin`, YIN algorithm */
  aubio_pitcht_mcomb,   /**< `mcomb`, Multi-comb filter */
  aubio_pitcht_schmitt, /**< `schmitt`, Schmitt trigger */
  aubio_pitcht_fcomb,   /**< `fcomb`, Fast comb filter */
  aubio_pitcht_yinfft,  /**< `yinfft`, Spectral YIN */
  aubio_pitcht_yinfast, /**< `yinfast`, YIN fast */
  aubio_pitcht_specacf, /**< `specacf`, Spectral autocorrelation */
  aubio_pitcht_pyinfft, /**< `pyinfft`, probabilistic YIN on yinfft */
  aubio_pitcht_default = aubio_pitcht_yinfft, /**< `default` */
} aubio_pitch_type;

/** pitch detection output modes */
typedef enum {
  aubio_pitchm_freq, /**< Frequency (Hz) */
  aubio_pitchm_midi, /**< MIDI note (0.,127) */
  aubio_pitchm_cent, /**< Cent: cents above MIDI note 0 (8.1758 Hz), 100 x MIDI */
  aubio_pitchm_bin, /**< Frequency bin (0,bufsize) */
  /** the one used when "default" is asked */
  aubio_pitchm_default = aubio_pitchm_freq,
} aubio_pitch_mode;

/** callback to get pitch candidate, defined below */
typedef void (*aubio_pitch_detect_t)(aubio_pitch_t *p, const fvec_t *ibuf,
                                     fvec_t *obuf);

/** callback to convert pitch from one unit to another, defined below */
typedef smpl_t (*aubio_pitch_convert_t)(smpl_t value, uint_t samplerate,
                                        uint_t bufsize);

/** callback to fetch the confidence of the algorithm */
typedef smpl_t (*aubio_pitch_get_conf_t)(void *p);

/** generic pitch detection structure */
struct _aubio_pitch_t {
  aubio_pitch_type type;          /**< pitch detection mode */
  aubio_pitch_mode mode;          /**< pitch detection output mode */
  uint_t samplerate;              /**< samplerate */
  uint_t bufsize;                 /**< buffer size */
  void *p_object;                 /**< pointer to pitch object */
  aubio_pvoc_t *pv;               /**< phase vocoder for mcomb */
  cvec_t *fftgrain;               /**< spectral frame for mcomb */
  fvec_t *buf;                    /**< temporary buffer for yin */
  aubio_pitch_detect_t detect_cb; /**< callback to get the pitch candidates */
  /** callback to convert it to the desired unit */
  aubio_pitch_convert_t conv_cb;
  /** pointer to the current confidence callback */
  aubio_pitch_get_conf_t conf_cb;
  smpl_t silence; /**< silence threshold */
  /** 0 if the last block was read as silence, see aubio_pvoc_is_valid() */
  uint_t valid;
};

/* callback functions for pitch detection */
static void aubio_pitch_do_mcomb(aubio_pitch_t *p, const fvec_t *ibuf,
                                 fvec_t *obuf);
static void aubio_pitch_do_yin(aubio_pitch_t *p, const fvec_t *ibuf,
                               fvec_t *obuf);
static void aubio_pitch_do_schmitt(aubio_pitch_t *p, const fvec_t *ibuf,
                                   fvec_t *obuf);
static void aubio_pitch_do_fcomb(aubio_pitch_t *p, const fvec_t *ibuf,
                                 fvec_t *obuf);
static void aubio_pitch_do_yinfft(aubio_pitch_t *p, const fvec_t *ibuf,
                                  fvec_t *obuf);
static void aubio_pitch_do_yinfast(aubio_pitch_t *p, const fvec_t *ibuf,
                                   fvec_t *obuf);
static void aubio_pitch_do_specacf(aubio_pitch_t *p, const fvec_t *ibuf,
                                   fvec_t *obuf);
static void aubio_pitch_do_pyinfft(aubio_pitch_t *p, const fvec_t *ibuf,
                                   fvec_t *obuf);

/* The confidence of each method, as functions of the type of conf_cb: a call
 * through a pointer to another type of function is undefined. */
static smpl_t aubio_pitch_conf_yin(void *p) {
  return aubio_pitchyin_get_confidence(p);
}
static smpl_t aubio_pitch_conf_mcomb(void *p) {
  return aubio_pitchmcomb_get_confidence(p);
}
static smpl_t aubio_pitch_conf_yinfft(void *p) {
  return aubio_pitchyinfft_get_confidence(p);
}
static smpl_t aubio_pitch_conf_yinfast(void *p) {
  return aubio_pitchyinfast_get_confidence(p);
}
static smpl_t aubio_pitch_conf_specacf(void *p) {
  return aubio_pitchspecacf_get_confidence(p);
}
static smpl_t aubio_pitch_conf_fcomb(void *p) {
  return aubio_pitchfcomb_get_confidence(p);
}
static smpl_t aubio_pitch_conf_schmitt(void *p) {
  return aubio_pitchschmitt_get_confidence(p);
}
static smpl_t aubio_pitch_conf_pyinfft(void *p) {
  return aubio_pitchpyinfft_get_confidence(p);
}

/* internal functions for frequency conversion */
static smpl_t freqconvbin(smpl_t f, uint_t samplerate, uint_t bufsize);
static smpl_t freqconvmidi(smpl_t f, uint_t samplerate, uint_t bufsize);
static smpl_t freqconvcent(smpl_t f, uint_t samplerate, uint_t bufsize);
static smpl_t freqconvpass(smpl_t f, uint_t samplerate, uint_t bufsize);

/* the pitch in Hz of a period in samples, 0 when no pitch was found */
static smpl_t aubio_pitch_period_to_freq(const aubio_pitch_t *p, smpl_t period);

/* adapter to stack ibuf new samples at the end of buf, and trim `buf` to `bufsize` */
static void aubio_pitch_slideblock(aubio_pitch_t *p, const fvec_t *ibuf);

aubio_pitch_t *new_aubio_pitch(const char_t *pitch_mode, uint_t bufsize,
                               uint_t hopsize, uint_t samplerate) {
  aubio_pitch_t *p = AUBIO_NEW(aubio_pitch_t);
  aubio_pitch_type pitch_type;

  if (!p) {
    return NULL;
  }

  if (pitch_mode == NULL) {
    AUBIO_ERR("pitch: can not use ‘NULL‘ for pitch detection method\n");
    goto beach;
  }
  if (strcmp(pitch_mode, "mcomb") == 0)
    pitch_type = aubio_pitcht_mcomb;
  else if (strcmp(pitch_mode, "yinfast") == 0)
    pitch_type = aubio_pitcht_yinfast;
  else if (strcmp(pitch_mode, "yinfft") == 0)
    pitch_type = aubio_pitcht_yinfft;
  else if (strcmp(pitch_mode, "yin") == 0)
    pitch_type = aubio_pitcht_yin;
  else if (strcmp(pitch_mode, "schmitt") == 0)
    pitch_type = aubio_pitcht_schmitt;
  else if (strcmp(pitch_mode, "fcomb") == 0)
    pitch_type = aubio_pitcht_fcomb;
  else if (strcmp(pitch_mode, "specacf") == 0)
    pitch_type = aubio_pitcht_specacf;
  else if (strcmp(pitch_mode, "pyinfft") == 0)
    pitch_type = aubio_pitcht_pyinfft;
  else if (strcmp(pitch_mode, "default") == 0)
    pitch_type = aubio_pitcht_default;
  else {
    AUBIO_ERR("pitch: unknown pitch detection method '%s', should be default,"
              " yinfft, yin, yinfast, pyinfft, mcomb, fcomb, schmitt or"
              " specacf\n",
              pitch_mode);
    goto beach;
  }

  // check parameters are valid
  if ((sint_t)hopsize < 1) {
    AUBIO_ERR("pitch: got hopsize %d, but can not be < 1\n", hopsize);
    goto beach;
  } else if ((sint_t)bufsize < 1) {
    AUBIO_ERR("pitch: got buffer_size %d, but can not be < 1\n", bufsize);
    goto beach;
  } else if (bufsize < hopsize) {
    AUBIO_ERR("pitch: hop size (%d) is larger than win size (%d)\n", hopsize,
              bufsize);
    goto beach;
  } else if ((sint_t)samplerate < 1) {
    AUBIO_ERR("pitch: samplerate (%d) can not be < 1\n", samplerate);
    goto beach;
  }

  p->samplerate = samplerate;
  p->type = pitch_type;
  aubio_pitch_set_unit(p, "default");
  p->bufsize = bufsize;
  p->silence = DEFAULT_PITCH_SILENCE;
  p->conf_cb = NULL;
  switch (p->type) {
  case aubio_pitcht_yin:
    p->buf = new_fvec(bufsize);
    p->p_object = new_aubio_pitchyin(bufsize);
    if (!p->buf || !p->p_object)
      goto beach;
    p->detect_cb = aubio_pitch_do_yin;
    p->conf_cb = aubio_pitch_conf_yin;
    aubio_pitchyin_set_tolerance(p->p_object, (smpl_t)0.15);
    break;
  case aubio_pitcht_mcomb:
    p->pv = new_aubio_pvoc(bufsize, hopsize);
    p->fftgrain = new_cvec(bufsize);
    p->p_object = new_aubio_pitchmcomb(bufsize, hopsize);
    if (!p->pv || !p->fftgrain || !p->p_object)
      goto beach;
    p->detect_cb = aubio_pitch_do_mcomb;
    p->conf_cb = aubio_pitch_conf_mcomb;
    aubio_pitchmcomb_set_samplerate(p->p_object, samplerate);
    break;
  case aubio_pitcht_fcomb:
    p->buf = new_fvec(bufsize);
    p->p_object = new_aubio_pitchfcomb(bufsize, hopsize);
    if (!p->buf || !p->p_object)
      goto beach;
    p->detect_cb = aubio_pitch_do_fcomb;
    p->conf_cb = aubio_pitch_conf_fcomb;
    break;
  case aubio_pitcht_schmitt:
    p->buf = new_fvec(bufsize);
    p->p_object = new_aubio_pitchschmitt(bufsize);
    if (!p->buf || !p->p_object)
      goto beach;
    p->detect_cb = aubio_pitch_do_schmitt;
    p->conf_cb = aubio_pitch_conf_schmitt;
    break;
  case aubio_pitcht_yinfft:
    p->buf = new_fvec(bufsize);
    p->p_object = new_aubio_pitchyinfft(samplerate, bufsize);
    if (!p->buf || !p->p_object)
      goto beach;
    p->detect_cb = aubio_pitch_do_yinfft;
    p->conf_cb = aubio_pitch_conf_yinfft;
    aubio_pitchyinfft_set_tolerance(p->p_object, (smpl_t)0.85);
    break;
  case aubio_pitcht_yinfast:
    p->buf = new_fvec(bufsize);
    p->p_object = new_aubio_pitchyinfast(bufsize);
    if (!p->buf || !p->p_object)
      goto beach;
    p->detect_cb = aubio_pitch_do_yinfast;
    p->conf_cb = aubio_pitch_conf_yinfast;
    aubio_pitchyinfast_set_tolerance(p->p_object, (smpl_t)0.15);
    break;
  case aubio_pitcht_specacf:
    p->buf = new_fvec(bufsize);
    p->p_object = new_aubio_pitchspecacf(bufsize);
    if (!p->buf || !p->p_object)
      goto beach;
    p->detect_cb = aubio_pitch_do_specacf;
    p->conf_cb = aubio_pitch_conf_specacf;
    break;
  case aubio_pitcht_pyinfft:
    p->buf = new_fvec(bufsize);
    p->p_object = new_aubio_pitchpyinfft(samplerate, bufsize, hopsize);
    if (!p->buf || !p->p_object)
      goto beach;
    p->detect_cb = aubio_pitch_do_pyinfft;
    p->conf_cb = aubio_pitch_conf_pyinfft;
    break;
  default:
    break;
  }
  return p;

beach:
  // p->type is set before anything is allocated, and every member is NULL
  // until it is: del_aubio_pitch frees exactly what was created
  del_aubio_pitch(p);
  return NULL;
}

void del_aubio_pitch(aubio_pitch_t *p) {
  if (!p)
    return;
  if (p->buf)
    del_fvec(p->buf);
  if (p->pv)
    del_aubio_pvoc(p->pv);
  if (p->fftgrain)
    del_cvec(p->fftgrain);
  if (p->p_object) {
    switch (p->type) {
    case aubio_pitcht_yin:
      del_aubio_pitchyin(p->p_object);
      break;
    case aubio_pitcht_mcomb:
      del_aubio_pitchmcomb(p->p_object);
      break;
    case aubio_pitcht_schmitt:
      del_aubio_pitchschmitt(p->p_object);
      break;
    case aubio_pitcht_fcomb:
      del_aubio_pitchfcomb(p->p_object);
      break;
    case aubio_pitcht_yinfft:
      del_aubio_pitchyinfft(p->p_object);
      break;
    case aubio_pitcht_yinfast:
      del_aubio_pitchyinfast(p->p_object);
      break;
    case aubio_pitcht_specacf:
      del_aubio_pitchspecacf(p->p_object);
      break;
    case aubio_pitcht_pyinfft:
      del_aubio_pitchpyinfft(p->p_object);
      break;
    default:
      break;
    }
  }
  AUBIO_FREE(p);
}

void aubio_pitch_reset(aubio_pitch_t *p) {
  if (p->buf)
    fvec_zeros(p->buf);
  if (p->pv)
    aubio_pvoc_reset(p->pv);
  switch (p->type) {
  case aubio_pitcht_yin:
    aubio_pitchyin_reset(p->p_object);
    break;
  case aubio_pitcht_mcomb:
    aubio_pitchmcomb_reset(p->p_object);
    break;
  case aubio_pitcht_schmitt:
    aubio_pitchschmitt_reset(p->p_object);
    break;
  case aubio_pitcht_fcomb:
    aubio_pitchfcomb_reset(p->p_object);
    break;
  case aubio_pitcht_yinfft:
    aubio_pitchyinfft_reset(p->p_object);
    break;
  case aubio_pitcht_yinfast:
    aubio_pitchyinfast_reset(p->p_object);
    break;
  case aubio_pitcht_specacf:
    aubio_pitchspecacf_reset(p->p_object);
    break;
  case aubio_pitcht_pyinfft:
    aubio_pitchpyinfft_reset(p->p_object);
    break;
  default:
    break;
  }
}

static void aubio_pitch_slideblock(aubio_pitch_t *p, const fvec_t *ibuf) {
  uint_t overlap_size = p->buf->length - ibuf->length;
  uint_t j;
  for (j = 0; j < overlap_size; j++) {
    p->buf->data[j] = p->buf->data[j + ibuf->length];
  }
  for (j = 0; j < ibuf->length; j++) {
    p->buf->data[j + overlap_size] = p->valid ? ibuf->data[j] : 0;
  }
}

uint_t aubio_pitch_set_unit(aubio_pitch_t *p, const char_t *pitch_unit) {
  aubio_pitch_mode pitch_mode;
  if (pitch_unit == NULL) {
    AUBIO_ERR("pitch: can not use NULL for the pitch detection unit\n");
    return AUBIO_FAIL;
  }
  if (strcmp(pitch_unit, "freq") == 0)
    pitch_mode = aubio_pitchm_freq;
  else if (strcmp(pitch_unit, "hertz") == 0)
    pitch_mode = aubio_pitchm_freq;
  else if (strcmp(pitch_unit, "Hertz") == 0)
    pitch_mode = aubio_pitchm_freq;
  else if (strcmp(pitch_unit, "Hz") == 0)
    pitch_mode = aubio_pitchm_freq;
  else if (strcmp(pitch_unit, "f0") == 0)
    pitch_mode = aubio_pitchm_freq;
  else if (strcmp(pitch_unit, "midi") == 0)
    pitch_mode = aubio_pitchm_midi;
  else if (strcmp(pitch_unit, "cent") == 0)
    pitch_mode = aubio_pitchm_cent;
  else if (strcmp(pitch_unit, "bin") == 0)
    pitch_mode = aubio_pitchm_bin;
  else if (strcmp(pitch_unit, "default") == 0)
    pitch_mode = aubio_pitchm_default;
  else {
    AUBIO_ERR("pitch: unknown pitch detection unit '%s', should be Hz, midi, "
              "cent or bin\n",
              pitch_unit);
    return AUBIO_FAIL;
  }
  p->mode = pitch_mode;
  switch (p->mode) {
  case aubio_pitchm_freq:
    p->conv_cb = freqconvpass;
    break;
  case aubio_pitchm_midi:
    p->conv_cb = freqconvmidi;
    break;
  case aubio_pitchm_cent:
    p->conv_cb = freqconvcent;
    break;
  case aubio_pitchm_bin:
    p->conv_cb = freqconvbin;
    break;
  default:
    break;
  }
  return AUBIO_OK;
}

const char_t *aubio_pitch_get_unit(const aubio_pitch_t *p) {
  switch (p->mode) {
  case aubio_pitchm_midi:
    return "midi";
  case aubio_pitchm_cent:
    return "cent";
  case aubio_pitchm_bin:
    return "bin";
  default:
    return "Hz";
  }
}

uint_t aubio_pitch_set_tolerance(aubio_pitch_t *p, smpl_t tol) {
  if (!isfinite(tol)) {
    AUBIO_ERR("pitch: tolerance must be a finite number\n");
    return AUBIO_FAIL;
  }
  switch (p->type) {
  case aubio_pitcht_yin:
    return aubio_pitchyin_set_tolerance(p->p_object, tol);
  case aubio_pitcht_yinfft:
    return aubio_pitchyinfft_set_tolerance(p->p_object, tol);
  case aubio_pitcht_yinfast:
    return aubio_pitchyinfast_set_tolerance(p->p_object, tol);
  case aubio_pitcht_specacf:
    return aubio_pitchspecacf_set_tolerance(p->p_object, tol);
  case aubio_pitcht_fcomb:
    return aubio_pitchfcomb_set_tolerance(p->p_object, tol);
  case aubio_pitcht_schmitt:
    return aubio_pitchschmitt_set_tolerance(p->p_object, tol);
  default:
    break;
  }
  return AUBIO_OK;
}

smpl_t aubio_pitch_get_tolerance(aubio_pitch_t *p) {
  smpl_t tolerance = 1.;
  switch (p->type) {
  case aubio_pitcht_yin:
    tolerance = aubio_pitchyin_get_tolerance(p->p_object);
    break;
  case aubio_pitcht_yinfft:
    tolerance = aubio_pitchyinfft_get_tolerance(p->p_object);
    break;
  case aubio_pitcht_yinfast:
    tolerance = aubio_pitchyinfast_get_tolerance(p->p_object);
    break;
  case aubio_pitcht_specacf:
    tolerance = aubio_pitchspecacf_get_tolerance(p->p_object);
    break;
  case aubio_pitcht_fcomb:
    tolerance = aubio_pitchfcomb_get_tolerance(p->p_object);
    break;
  case aubio_pitcht_schmitt:
    tolerance = aubio_pitchschmitt_get_tolerance(p->p_object);
    break;
  default:
    break;
  }
  return tolerance;
}

uint_t aubio_pitch_set_silence(aubio_pitch_t *p, smpl_t silence) {
  if (silence <= 0 && silence >= -200) {
    p->silence = silence;
    return AUBIO_OK;
  } else {
    AUBIO_ERR("pitch: silence should be from -200 to 0 dB, got %g\n",
              (double)silence);
    return AUBIO_FAIL;
  }
}

smpl_t aubio_pitch_get_silence(aubio_pitch_t *p) { return p->silence; }

/* do method, calling the detection callback, then the conversion callback */
void aubio_pitch_do(aubio_pitch_t *p, const fvec_t *ibuf, fvec_t *obuf) {
  /* a method takes a block to slide into its buffer, or one hop (mcomb) */
  if (p->buf && ibuf->length > p->buf->length) {
    AUBIO_ERR("pitch: expected a block of at most %d samples, got %d\n",
              p->buf->length, ibuf->length);
    obuf->data[0] = 0;
    return;
  }
  if (p->pv && ibuf->length < aubio_pvoc_get_hop(p->pv)) {
    AUBIO_ERR("pitch: expected a block of at least %d samples, got %d\n",
              aubio_pvoc_get_hop(p->pv), ibuf->length);
    obuf->data[0] = 0;
    return;
  }
  /* a broken value spoils the methods' sums and spectra for as long as it is in
   * their window. mcomb's phase vocoder makes the same check */
  p->valid = aubio_pvoc_is_valid(ibuf->data, ibuf->length);
  p->detect_cb(p, ibuf, obuf);
  if (!p->valid || aubio_silence_detection(ibuf, p->silence) == 1) {
    obuf->data[0] = 0.;
  }
  obuf->data[0] = p->conv_cb(obuf->data[0], p->samplerate, p->bufsize);
}

/* do method for each algorithm */
void aubio_pitch_do_mcomb(aubio_pitch_t *p, const fvec_t *ibuf, fvec_t *obuf) {
  aubio_pvoc_do_norm(p->pv, ibuf, p->fftgrain);
  aubio_pitchmcomb_do(p->p_object, p->fftgrain, obuf);
  obuf->data[0] =
      aubio_bintofreq(obuf->data[0], (smpl_t)p->samplerate, (smpl_t)p->bufsize);
}

void aubio_pitch_do_yin(aubio_pitch_t *p, const fvec_t *ibuf, fvec_t *obuf) {
  aubio_pitch_slideblock(p, ibuf);
  aubio_pitchyin_do(p->p_object, p->buf, obuf);
  obuf->data[0] = aubio_pitch_period_to_freq(p, obuf->data[0]);
}

void aubio_pitch_do_yinfft(aubio_pitch_t *p, const fvec_t *ibuf, fvec_t *obuf) {
  aubio_pitch_slideblock(p, ibuf);
  aubio_pitchyinfft_do(p->p_object, p->buf, obuf);
  obuf->data[0] = aubio_pitch_period_to_freq(p, obuf->data[0]);
}

void aubio_pitch_do_yinfast(aubio_pitch_t *p, const fvec_t *ibuf,
                            fvec_t *obuf) {
  aubio_pitch_slideblock(p, ibuf);
  aubio_pitchyinfast_do(p->p_object, p->buf, obuf);
  obuf->data[0] = aubio_pitch_period_to_freq(p, obuf->data[0]);
}

void aubio_pitch_do_specacf(aubio_pitch_t *p, const fvec_t *ibuf, fvec_t *out) {
  aubio_pitch_slideblock(p, ibuf);
  aubio_pitchspecacf_do(p->p_object, p->buf, out);
  out->data[0] = aubio_pitch_period_to_freq(p, out->data[0]);
}

void aubio_pitch_do_pyinfft(aubio_pitch_t *p, const fvec_t *ibuf, fvec_t *out) {
  // pyinfft returns Hz, or 0 when unvoiced
  aubio_pitch_slideblock(p, ibuf);
  aubio_pitchpyinfft_do(p->p_object, p->buf, out);
}

void aubio_pitch_do_fcomb(aubio_pitch_t *p, const fvec_t *ibuf, fvec_t *out) {
  aubio_pitch_slideblock(p, ibuf);
  aubio_pitchfcomb_do(p->p_object, p->buf, out);
  out->data[0] =
      aubio_bintofreq(out->data[0], (smpl_t)p->samplerate, (smpl_t)p->bufsize);
}

void aubio_pitch_do_schmitt(aubio_pitch_t *p, const fvec_t *ibuf, fvec_t *out) {
  aubio_pitch_slideblock(p, ibuf);
  aubio_pitchschmitt_do(p->p_object, p->buf, out);
  out->data[0] = aubio_pitch_period_to_freq(p, out->data[0]);
}

smpl_t aubio_pitch_period_to_freq(const aubio_pitch_t *p, smpl_t period) {
  if (period > 0) {
    return (smpl_t)p->samplerate / period;
  }
  return 0.;
}

/* conversion callbacks */
smpl_t freqconvbin(smpl_t f, uint_t samplerate, uint_t bufsize) {
  return aubio_freqtobin(f, (smpl_t)samplerate, (smpl_t)bufsize);
}

smpl_t freqconvmidi(smpl_t f, uint_t samplerate UNUSED, uint_t bufsize UNUSED) {
  return aubio_freqtomidi(f);
}

/* cents above MIDI note 0 (8.1758 Hz): 6900 for A4 (440 Hz), 0 when no
 * pitch was found, as for "midi" */
smpl_t freqconvcent(smpl_t f, uint_t samplerate UNUSED, uint_t bufsize UNUSED) {
  return 100 * aubio_freqtomidi(f);
}

smpl_t freqconvpass(smpl_t f, uint_t samplerate UNUSED, uint_t bufsize UNUSED) {
  return f;
}

/* confidence callbacks */
smpl_t aubio_pitch_get_confidence(aubio_pitch_t *p) {
  if (p->conf_cb) {
    return p->conf_cb(p->p_object);
  }
  return 0.;
}
