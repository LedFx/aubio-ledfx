#include "aubio-types.h"

// aubio.notefinder is written by hand: its getters return arrays, which the
// generated wrappers (gen_code.py) can not.

static char Py_notefinder_doc[] = "" PYAUBIO_notefinder_doc "";

typedef struct {
  PyObject_HEAD aubio_notefinder_t *o;
  uint_t buf_size;
  uint_t samplerate;
  PyObject *out;
} Py_notefinder;

const PyAubio_TypeConstant Py_notefinder_constants[] = {
    {"MAXNOTES", AUBIO_NOTEFINDER_MAXNOTES},
    {"NBANDS", AUBIO_NOTEFINDER_NBANDS},
    {"BPO", AUBIO_NOTEFINDER_BPO},
    {NULL, 0} // sentinel
};

static PyObject *Py_notefinder_new(PyTypeObject *type, PyObject *args,
                                   PyObject *kwds) {
  int buf_size = 0, samplerate = 0;
  Py_notefinder *self;
  static char *kwlist[] = {"buf_size", "samplerate", NULL};

  if (!PyArg_ParseTupleAndKeywords(args, kwds, "|ii", kwlist, &buf_size,
                                   &samplerate)) {
    return NULL;
  }
  if (buf_size < 0 || samplerate < 0) {
    PyErr_SetString(PyExc_ValueError,
                    "can not use negative buf_size or samplerate");
    return NULL;
  }
  self = (Py_notefinder *)type->tp_alloc(type, 0);
  if (self == NULL) {
    return NULL;
  }
  self->buf_size = buf_size > 0 ? (uint_t)buf_size : Py_default_vector_length;
  self->samplerate =
      samplerate > 0 ? (uint_t)samplerate : Py_aubio_default_samplerate;
  return (PyObject *)self;
}

static int Py_notefinder_init(Py_notefinder *self, PyObject *Py_UNUSED(args),
                              PyObject *Py_UNUSED(kwds)) {
  aubio_notefinder_t *o;
  PyObject *out;

  o = new_aubio_notefinder(self->buf_size, self->samplerate);
  if (o == NULL) {
    if (PyErr_Occurred() == NULL)
      PyErr_Format(PyExc_RuntimeError, "failed creating notefinder");
    return -1;
  }
  // the object is set last: numpy can detach while it allocates the arrays,
  // and other calls must find the object complete or not at all
  out = new_py_fvec(12);
  if (out == NULL) {
    Py_XDECREF(out);
    del_aubio_notefinder(o);
    return -1;
  }
  self->out = out;
  self->o = o;
  return 0;
}

static void Py_notefinder_del(Py_notefinder *self) {
  Py_XDECREF(self->out);
  if (self->o) {
    del_aubio_notefinder(self->o);
  }
  Py_TYPE(self)->tp_free((PyObject *)self);
}

// the spectrum, checked against buf_size: release *arrays once it is used
static int Py_notefinder_spectrum(Py_notefinder *self, PyObject *py_spec,
                                  cvec_t *spec, PyAubio_CvecArrays *arrays) {
  if (!PyAubio_PyCvecToCCvec(py_spec, spec, arrays)) {
    return 0;
  }
  if (spec->length != self->buf_size / 2 + 1) {
    PyErr_Format(PyExc_ValueError,
                 "input size of notefinder should be %d, not %d",
                 self->buf_size / 2 + 1, spec->length);
    PyAubio_ReleaseCvec(arrays);
    return 0;
  }
  return 1;
}

static PyObject *Py_notefinder_do(Py_notefinder *self, PyObject *args,
                                  PyObject *Py_UNUSED(kwds)) {
  PyObject *py_spec;
  cvec_t c_spec;
  fvec_t c_out;
  PyAubio_CvecArrays arrays;

  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  if (!PyArg_ParseTuple(args, "O", &py_spec)) {
    return NULL;
  }
  if (!Py_notefinder_spectrum(self, py_spec, &c_spec, &arrays)) {
    return NULL;
  }
  if (!PyAubio_OutputToCFvec(self->out, 12, &c_out)) {
    PyAubio_ReleaseCvec(&arrays);
    return NULL;
  }
  aubio_notefinder_do(self->o, &c_spec, &c_out);
  PyAubio_ReleaseCvec(&arrays);
  if (PyErr_Occurred() != NULL) {
    return NULL;
  }
  Py_INCREF(self->out);
  return self->out;
}

static PyObject *Py_notefinder_do_activations(Py_notefinder *self,
                                              PyObject *args) {
  PyObject *py_spec, *py_act, *owner;
  cvec_t c_spec;
  fvec_t act, c_out;
  PyAubio_CvecArrays arrays;

  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  if (!PyArg_ParseTuple(args, "OO", &py_spec, &py_act)) {
    return NULL;
  }
  if (!Py_notefinder_spectrum(self, py_spec, &c_spec, &arrays)) {
    return NULL;
  }
  if (!PyAubio_ArrayToCFvecIn(py_act, &act, &owner)) {
    PyAubio_ReleaseCvec(&arrays);
    return NULL;
  }
  if (act.length != 12) {
    PyErr_Format(PyExc_ValueError,
                 "notefinder.do_activations expects 12 activations, not %d",
                 act.length);
    PyAubio_ReleaseCvec(&arrays);
    Py_DECREF(owner);
    return NULL;
  }
  if (!PyAubio_OutputToCFvec(self->out, 12, &c_out)) {
    PyAubio_ReleaseCvec(&arrays);
    Py_DECREF(owner);
    return NULL;
  }
  aubio_notefinder_do_activations(self->o, &c_spec, &act, &c_out);
  PyAubio_ReleaseCvec(&arrays);
  Py_DECREF(owner);
  if (PyErr_Occurred() != NULL) {
    return NULL;
  }
  Py_INCREF(self->out);
  return self->out;
}

// a new array of n values, filled by getter
#define PY_NF_ARRAY(name, n)                                                   \
  static PyObject *Py_notefinder_get_##name(Py_notefinder *self,               \
                                            PyObject *Py_UNUSED(unused)) {     \
    PyObject *out;                                                             \
    fvec_t c_out;                                                              \
    if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {                   \
      return NULL;                                                             \
    }                                                                          \
    out = new_py_fvec(n);                                                      \
    if (out == NULL) {                                                         \
      return NULL;                                                             \
    }                                                                          \
    if (!PyAubio_ArrayToCFvec(out, &c_out)) {                                  \
      Py_DECREF(out);                                                          \
      return NULL;                                                             \
    }                                                                          \
    aubio_notefinder_get_##name(self->o, &c_out);                              \
    return out;                                                                \
  }

PY_NF_ARRAY(positions, AUBIO_NOTEFINDER_MAXNOTES)
PY_NF_ARRAY(amplitudes, AUBIO_NOTEFINDER_MAXNOTES)
PY_NF_ARRAY(slow_amplitudes, AUBIO_NOTEFINDER_MAXNOTES)
PY_NF_ARRAY(ids, AUBIO_NOTEFINDER_MAXNOTES)
PY_NF_ARRAY(activations, 12)
PY_NF_ARRAY(spectrum, AUBIO_NOTEFINDER_NBANDS)
PY_NF_ARRAY(folded, AUBIO_NOTEFINDER_BPO)

static PyObject *Py_notefinder_get_count(Py_notefinder *self,
                                         PyObject *Py_UNUSED(unused)) {
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  return PyLong_FromUnsignedLong(aubio_notefinder_get_count(self->o));
}

// a setter refused its value: aubio's error, if it logged one, as a
// ValueError
static PyObject *Py_notefinder_value_error(const char *msg) {
  if (PyErr_Occurred() != NULL) {
    PyObject *type, *value, *traceback;
    PyErr_Fetch(&type, &value, &traceback);
    Py_XDECREF(type);
    type = PyExc_ValueError;
    Py_INCREF(type);
    PyErr_Restore(type, value, traceback);
  } else {
    PyErr_SetString(PyExc_ValueError, msg);
  }
  return NULL;
}

static PyObject *Py_notefinder_set_frontend(Py_notefinder *self,
                                            PyObject *args) {
  const char *s;
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  if (!PyArg_ParseTuple(args, "s", &s)) {
    return NULL;
  }
  if (aubio_notefinder_set_frontend(self->o, s) != 0) {
    return Py_notefinder_value_error("notefinder.set_frontend: unknown"
                                     " front end");
  }
  Py_RETURN_NONE;
}

static PyObject *Py_notefinder_get_frontend(Py_notefinder *self,
                                            PyObject *Py_UNUSED(u)) {
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  return PyUnicode_FromString(aubio_notefinder_get_frontend(self->o));
}

static PyObject *Py_notefinder_set_range(Py_notefinder *self, PyObject *args) {
  smpl_t a, b;
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  if (!PyArg_ParseTuple(args, AUBIO_NPY_SMPL_CHR AUBIO_NPY_SMPL_CHR, &a, &b)) {
    return NULL;
  }
  if (aubio_notefinder_set_range(self->o, a, b) != 0) {
    return Py_notefinder_value_error("notefinder.set_range: the range is"
                                     " not valid");
  }
  Py_RETURN_NONE;
}

#define PY_NF_PARAM(name)                                                      \
  static PyObject *Py_notefinder_set_##name(Py_notefinder *self,               \
                                            PyObject *args) {                  \
    smpl_t v;                                                                  \
    if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {                   \
      return NULL;                                                             \
    }                                                                          \
    if (!PyArg_ParseTuple(args, AUBIO_NPY_SMPL_CHR, &v)) {                     \
      return NULL;                                                             \
    }                                                                          \
    if (aubio_notefinder_set_##name(self->o, v) != 0) {                        \
      return Py_notefinder_value_error("notefinder.set_" #name                 \
                                       ": the value is out of range");         \
    }                                                                          \
    Py_RETURN_NONE;                                                            \
  }                                                                            \
  static PyObject *Py_notefinder_get_##name(Py_notefinder *self,               \
                                            PyObject *Py_UNUSED(u)) {          \
    if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {                   \
      return NULL;                                                             \
    }                                                                          \
    return PyFloat_FromDouble(aubio_notefinder_get_##name(self->o));           \
  }

PY_NF_PARAM(tuning)
PY_NF_PARAM(threshold)
PY_NF_PARAM(release)
PY_NF_PARAM(attack)
PY_NF_PARAM(smoothing)
PY_NF_PARAM(blur)
PY_NF_PARAM(contrast)
PY_NF_PARAM(exponent)
PY_NF_PARAM(jump)
PY_NF_PARAM(silence)

static PyObject *Py_notefinder_get_level(Py_notefinder *self,
                                         PyObject *Py_UNUSED(u)) {
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  return PyFloat_FromDouble(aubio_notefinder_get_level(self->o));
}

static PyObject *Py_notefinder_get_fmin(Py_notefinder *self,
                                        PyObject *Py_UNUSED(u)) {
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  return PyFloat_FromDouble(aubio_notefinder_get_fmin(self->o));
}

static PyObject *Py_notefinder_get_fmax(Py_notefinder *self,
                                        PyObject *Py_UNUSED(u)) {
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  return PyFloat_FromDouble(aubio_notefinder_get_fmax(self->o));
}

static PyObject *Py_notefinder_reset(Py_notefinder *self,
                                     PyObject *Py_UNUSED(unused)) {
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  aubio_notefinder_reset(self->o);
  Py_RETURN_NONE;
}

static PyMemberDef Py_notefinder_members[] = {
    {"buf_size", T_INT, offsetof(Py_notefinder, buf_size), READONLY,
     "int: size of the FFT window of the spectra, in samples"},
    {"samplerate", T_INT, offsetof(Py_notefinder, samplerate), READONLY,
     "int: sampling rate, in Hz"},
    {0} // sentinel
};

#define PY_NF_M(name, flags, doc)                                              \
  {#name, (PyCFunction)PYAUBIO_LOCKED(Py_notefinder_##name), flags, doc}

PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_do_activations)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_get_count)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_get_positions)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_get_amplitudes)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_get_slow_amplitudes)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_get_ids)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_get_activations)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_get_spectrum)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_get_folded)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_get_level)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_set_frontend)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_get_frontend)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_set_range)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_get_fmin)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_get_fmax)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_set_tuning)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_get_tuning)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_set_threshold)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_get_threshold)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_set_release)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_get_release)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_set_attack)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_get_attack)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_set_smoothing)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_get_smoothing)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_set_blur)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_get_blur)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_set_contrast)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_get_contrast)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_set_exponent)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_get_exponent)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_set_jump)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_get_jump)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_set_silence)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_get_silence)
PYAUBIO_LOCKED_METHOD(Py_notefinder, Py_notefinder_reset)
PYAUBIO_LOCKED_CALL(Py_notefinder, Py_notefinder_do)
PYAUBIO_LOCKED_INIT(Py_notefinder, Py_notefinder_init)

static PyMethodDef Py_notefinder_methods[] = {
    PY_NF_M(do_activations, METH_VARARGS,
            "do_activations(spectrum, activations)\n\n"
            "Like a call, with the 12 pitch class strengths (0 to 1, C first)\n"
            "given instead of found by the front end."),
    PY_NF_M(get_count, METH_NOARGS,
            "get_count()\n\nThe number of notes found at the last call."),
    PY_NF_M(get_positions, METH_NOARGS,
            "get_positions()\n\n"
            "Each slot's note position, from 0 (C) to 12, or -1 for an unused\n"
            "slot: MAXNOTES values. A note keeps its slot while it lasts."),
    PY_NF_M(get_amplitudes, METH_NOARGS,
            "get_amplitudes()\n\nEach slot's note strength, 0 to 1."),
    PY_NF_M(
        get_slow_amplitudes, METH_NOARGS,
        "get_slow_amplitudes()\n\n"
        "Each slot's slower strength, 0 to 1, for sizes rather than flashes."),
    PY_NF_M(get_ids, METH_NOARGS,
            "get_ids()\n\n"
            "Each slot's note number: the same while the note lasts, 0 for an\n"
            "unused slot."),
    PY_NF_M(
        get_activations, METH_NOARGS,
        "get_activations()\n\n"
        "The 12 pitch class strengths the front end gave at the last call."),
    PY_NF_M(
        get_spectrum, METH_NOARGS,
        "get_spectrum()\n\n"
        "The NBANDS bands of the last call, C1 first, 24 an octave: 1 for the\n"
        "loudest, 0 for 80 dB below it or less. The loudest band of a faint\n"
        "noise reads 1 too: get_level() tells silence."),
    PY_NF_M(
        get_folded, METH_NOARGS,
        "get_folded()\n\n"
        "The folded octave of the last call, BPO values from C, divided by\n"
        "the largest. All 0 when the level is under get_silence(). With a\n"
        "strong smoothing (0.9 and more) the sound before a pause still "
        "weighs\n"
        "when sound returns: reset() ends that."),
    PY_NF_M(get_level, METH_NOARGS,
            "get_level()\n\n"
            "The last call's loudest band, in dB: about 0 or less for a full\n"
            "scale sine, with a window of 23 ms or longer."),
    PY_NF_M(set_frontend, METH_VARARGS,
            "set_frontend(frontend)\n\n\"nn\" (default) or \"dsp\"."),
    PY_NF_M(get_frontend, METH_NOARGS, "get_frontend()\n\nThe front end."),
    PY_NF_M(set_range, METH_VARARGS,
            "set_range(fmin, fmax)\n\n"
            "The range the dsp front end folds, in Hz (default 100 to 1500)."),
    PY_NF_M(get_fmin, METH_NOARGS, "get_fmin()\n\nThe range's lowest, Hz."),
    PY_NF_M(get_fmax, METH_NOARGS, "get_fmax()\n\nThe range's highest, Hz."),
    PY_NF_M(
        set_tuning, METH_VARARGS,
        "set_tuning(a4)\n\nThe frequency of A4, 400 to 480 Hz (default 440)."),
    PY_NF_M(get_tuning, METH_NOARGS, "get_tuning()\n\nThe frequency of A4."),
    PY_NF_M(
        set_threshold, METH_VARARGS,
        "set_threshold(threshold)\n\n"
        "The strength a pitch class needs to start or hold a note, 0 to 1."),
    PY_NF_M(get_threshold, METH_NOARGS, "get_threshold()\n\nThe threshold."),
    PY_NF_M(set_release, METH_VARARGS,
            "set_release(release)\n\n"
            "The part of a note's strength lost each hop it finds nothing, 0 "
            "to 1."),
    PY_NF_M(get_release, METH_NOARGS, "get_release()\n\nThe release."),
    PY_NF_M(
        set_attack, METH_VARARGS,
        "set_attack(attack)\n\n"
        "How far a note moves towards what it finds each hop, above 0 to 1."),
    PY_NF_M(get_attack, METH_NOARGS, "get_attack()\n\nThe attack."),
    PY_NF_M(set_smoothing, METH_VARARGS,
            "set_smoothing(smoothing)\n\n"
            "The part of the last folded octave the dsp front end keeps, 0 to\n"
            "0.99."),
    PY_NF_M(get_smoothing, METH_NOARGS, "get_smoothing()\n\nThe smoothing."),
    PY_NF_M(set_blur, METH_VARARGS,
            "set_blur(blur)\n\n"
            "The part of each folded band the dsp front end takes from its\n"
            "neighbors, 0 to 1."),
    PY_NF_M(get_blur, METH_NOARGS, "get_blur()\n\nThe blur."),
    PY_NF_M(
        set_contrast, METH_VARARGS,
        "set_contrast(contrast)\n\n"
        "How many times the folded octave's mean a dsp peak needs to read 1."),
    PY_NF_M(get_contrast, METH_NOARGS, "get_contrast()\n\nThe contrast."),
    PY_NF_M(set_exponent, METH_VARARGS,
            "set_exponent(exponent)\n\n"
            "The exponent of the band magnitudes folded, 0.25 to 2."),
    PY_NF_M(get_exponent, METH_NOARGS, "get_exponent()\n\nThe exponent."),
    PY_NF_M(
        set_jump, METH_VARARGS,
        "set_jump(semitones)\n\nHow far a note can jump each hop, 0.1 to 3."),
    PY_NF_M(get_jump, METH_NOARGS, "get_jump()\n\nThe jump, in semitones."),
    PY_NF_M(set_silence, METH_VARARGS,
            "set_silence(db)\n\n"
            "The level, as get_level() gives it, under which a spectrum finds\n"
            "nothing: -150 to 0 dB. The folded octave is 0 then."),
    PY_NF_M(get_silence, METH_NOARGS, "get_silence()\n\nThe silence level."),
    PY_NF_M(reset, METH_NOARGS,
            "reset()\n\nForget all notes, to start on a new song."),
    {0} // sentinel
};

PyTypeObject Py_notefinderType = {
    PyVarObject_HEAD_INIT(NULL, 0).tp_name = "aubio.notefinder",
    .tp_basicsize = sizeof(Py_notefinder),
    .tp_dealloc = (destructor)Py_notefinder_del,
    .tp_call = (ternaryfunc)PYAUBIO_LOCKED(Py_notefinder_do),
    .tp_flags = Py_TPFLAGS_DEFAULT,
    .tp_doc = Py_notefinder_doc,
    .tp_methods = Py_notefinder_methods,
    .tp_members = Py_notefinder_members,
    .tp_init = (initproc)PYAUBIO_LOCKED(Py_notefinder_init),
    .tp_new = Py_notefinder_new,
};
