#include "aubio-types.h"

// aubio.drums is written by hand: its do_kick() takes a spectrum and the
// hop's samples, which the generated wrappers (gen_code.py) can not pass.

static char Py_drums_doc[] = ""
PYAUBIO_drums_doc
"";

typedef struct
{
  PyObject_HEAD
  aubio_drums_t *o;
  uint_t buf_size;
  uint_t hop_size;
  uint_t samplerate;
  cvec_t c_spec;
  fvec_t c_input;
  PyObject *out;
  fvec_t c_out;
  PyObject *kick_out;
  fvec_t c_kick_out;
} Py_drums;

static PyObject *
Py_drums_new (PyTypeObject * type, PyObject * args, PyObject * kwds)
{
  int buf_size = 0, hop_size = 0, samplerate = 0;
  Py_drums *self;
  static char *kwlist[] = { "buf_size", "hop_size", "samplerate", NULL };

  if (!PyArg_ParseTupleAndKeywords (args, kwds, "|iii", kwlist,
          &buf_size, &hop_size, &samplerate)) {
    return NULL;
  }
  if (buf_size < 0 || hop_size < 0 || samplerate < 0) {
    PyErr_SetString (PyExc_ValueError,
        "can not use negative buf_size, hop_size or samplerate");
    return NULL;
  }
  self = (Py_drums *) type->tp_alloc (type, 0);
  if (self == NULL) {
    return NULL;
  }
  self->buf_size = buf_size > 0 ? (uint_t)buf_size : Py_default_vector_length;
  self->hop_size = hop_size > 0 ? (uint_t)hop_size
    : Py_default_vector_length / 2;
  self->samplerate = samplerate > 0 ? (uint_t)samplerate
    : Py_aubio_default_samplerate;
  return (PyObject *) self;
}

static int
Py_drums_init (Py_drums * self, PyObject * Py_UNUSED(args),
    PyObject * Py_UNUSED(kwds))
{
  self->o = new_aubio_drums (self->buf_size, self->hop_size,
      self->samplerate);
  if (self->o == NULL) {
    if (PyErr_Occurred () == NULL)
      PyErr_Format (PyExc_RuntimeError, "failed creating drums");
    return -1;
  }
  self->out = new_py_fvec (6);
  self->kick_out = new_py_fvec (AUBIO_DRUMS_KICK_NOUT);
  if (self->out == NULL || self->kick_out == NULL) {
    return -1;
  }
  return 0;
}

static void
Py_drums_del (Py_drums * self)
{
  Py_XDECREF (self->out);
  Py_XDECREF (self->kick_out);
  if (self->o) {
    del_aubio_drums (self->o);
  }
  Py_TYPE (self)->tp_free ((PyObject *) self);
}

// the spectrum, checked against buf_size
static int
Py_drums_spectrum (Py_drums * self, PyObject * py_spec)
{
  if (!PyAubio_PyCvecToCCvec (py_spec, &(self->c_spec))) {
    return 0;
  }
  if (self->c_spec.length != self->buf_size / 2 + 1) {
    PyErr_Format (PyExc_ValueError,
        "input size of drums should be %d, not %d",
        self->buf_size / 2 + 1, self->c_spec.length);
    return 0;
  }
  return 1;
}

static PyObject *
Py_drums_do (Py_drums * self, PyObject * args, PyObject * Py_UNUSED(kwds))
{
  PyObject *py_spec;

  if (!PyAubio_IsInitialised ((PyObject *)self, self->o)) {
    return NULL;
  }
  if (!PyArg_ParseTuple (args, "O", &py_spec)) {
    return NULL;
  }
  if (!Py_drums_spectrum (self, py_spec)) {
    return NULL;
  }
  if (!PyAubio_ArrayToCFvec (self->out, &(self->c_out))) {
    return NULL;
  }
  aubio_drums_do (self->o, &(self->c_spec), &(self->c_out));
  if (PyErr_Occurred () != NULL) {
    return NULL;
  }
  Py_INCREF (self->out);
  return self->out;
}

static PyObject *
Py_drums_do_kick (Py_drums * self, PyObject * args)
{
  PyObject *py_spec, *py_input, *owner;

  if (!PyAubio_IsInitialised ((PyObject *)self, self->o)) {
    return NULL;
  }
  if (!PyArg_ParseTuple (args, "OO", &py_spec, &py_input)) {
    return NULL;
  }
  if (!Py_drums_spectrum (self, py_spec)) {
    return NULL;
  }
  if (!PyAubio_ArrayToCFvecIn (py_input, &(self->c_input), &owner)) {
    return NULL;
  }
  if (self->c_input.length != self->hop_size) {
    PyErr_Format (PyExc_ValueError,
        "drums.do_kick expects %d samples, not %d",
        self->hop_size, self->c_input.length);
    Py_DECREF (owner);
    return NULL;
  }
  if (!PyAubio_ArrayToCFvec (self->kick_out, &(self->c_kick_out))) {
    Py_DECREF (owner);
    return NULL;
  }
  aubio_drums_do_kick (self->o, &(self->c_spec), &(self->c_input),
      &(self->c_kick_out));
  Py_DECREF (owner);
  if (PyErr_Occurred () != NULL) {
    return NULL;
  }
  Py_INCREF (self->kick_out);
  return self->kick_out;
}

static PyObject *
Py_drums_get_kick_features (Py_drums * self, PyObject * Py_UNUSED(unused))
{
  PyObject *out;
  fvec_t c_out;
  if (!PyAubio_IsInitialised ((PyObject *)self, self->o)) {
    return NULL;
  }
  out = new_py_fvec (AUBIO_DRUMS_KICK_NFEAT);
  if (out == NULL) {
    return NULL;
  }
  if (!PyAubio_ArrayToCFvec (out, &c_out)) {
    Py_DECREF (out);
    return NULL;
  }
  aubio_drums_get_kick_features (self->o, &c_out);
  return out;
}

static PyObject *
Py_drums_kick_probability (Py_drums * self, PyObject * args)
{
  PyObject *input, *owner;
  fvec_t features;
  smpl_t p;

  if (!PyAubio_IsInitialised ((PyObject *)self, self->o)) {
    return NULL;
  }
  if (!PyArg_ParseTuple (args, "O", &input)) {
    return NULL;
  }
  if (!PyAubio_ArrayToCFvecIn (input, &features, &owner)) {
    return NULL;
  }
  if (features.length != AUBIO_DRUMS_KICK_NFEAT) {
    PyErr_Format (PyExc_ValueError,
        "drums.kick_probability expects %d features, not %d",
        AUBIO_DRUMS_KICK_NFEAT, features.length);
    Py_DECREF (owner);
    return NULL;
  }
  p = aubio_drums_kick_probability (self->o, &features);
  Py_DECREF (owner);
  if (PyErr_Occurred () != NULL) {
    return NULL;
  }
  return PyFloat_FromDouble (p);
}

// a setter refused its value: aubio's error, if it logged one, as a
// ValueError
static PyObject *
Py_drums_value_error (const char *msg)
{
  if (PyErr_Occurred () != NULL) {
    PyObject *type, *value, *traceback;
    PyErr_Fetch (&type, &value, &traceback);
    Py_XDECREF (type);
    type = PyExc_ValueError;
    Py_INCREF (type);
    PyErr_Restore (type, value, traceback);
  } else {
    PyErr_SetString (PyExc_ValueError, msg);
  }
  return NULL;
}

static PyObject *
Py_drums_set_threshold (Py_drums * self, PyObject * args)
{
  smpl_t v;
  if (!PyAubio_IsInitialised ((PyObject *)self, self->o)) {
    return NULL;
  }
  if (!PyArg_ParseTuple (args, AUBIO_NPY_SMPL_CHR, &v)) {
    return NULL;
  }
  if (aubio_drums_set_threshold (self->o, v) != 0) {
    return Py_drums_value_error ("drums.set_threshold: the factor must be"
        " between 0.25 and 4");
  }
  Py_RETURN_NONE;
}

static PyObject *
Py_drums_get_threshold (Py_drums * self, PyObject * Py_UNUSED(unused))
{
  if (!PyAubio_IsInitialised ((PyObject *)self, self->o)) {
    return NULL;
  }
  return PyFloat_FromDouble (aubio_drums_get_threshold (self->o));
}

static PyObject *
Py_drums_set_kick_threshold (Py_drums * self, PyObject * args)
{
  smpl_t v;
  if (!PyAubio_IsInitialised ((PyObject *)self, self->o)) {
    return NULL;
  }
  if (!PyArg_ParseTuple (args, AUBIO_NPY_SMPL_CHR, &v)) {
    return NULL;
  }
  if (aubio_drums_set_kick_threshold (self->o, v) != 0) {
    return Py_drums_value_error ("drums.set_kick_threshold: the threshold"
        " must be between 0 and 1");
  }
  Py_RETURN_NONE;
}

static PyObject *
Py_drums_get_kick_threshold (Py_drums * self, PyObject * Py_UNUSED(unused))
{
  if (!PyAubio_IsInitialised ((PyObject *)self, self->o)) {
    return NULL;
  }
  return PyFloat_FromDouble (aubio_drums_get_kick_threshold (self->o));
}

static PyObject *
Py_drums_get_kick_delay (Py_drums * self, PyObject * Py_UNUSED(unused))
{
  if (!PyAubio_IsInitialised ((PyObject *)self, self->o)) {
    return NULL;
  }
  return PyLong_FromLong ((long) aubio_drums_get_kick_delay (self->o));
}

static PyObject *
Py_drums_reset (Py_drums * self, PyObject * Py_UNUSED(unused))
{
  if (!PyAubio_IsInitialised ((PyObject *)self, self->o)) {
    return NULL;
  }
  aubio_drums_reset (self->o);
  Py_RETURN_NONE;
}

static PyMemberDef Py_drums_members[] = {
  {"buf_size", T_INT, offsetof (Py_drums, buf_size), READONLY,
    "int: size of the FFT window of the spectra, in samples"},
  {"hop_size", T_INT, offsetof (Py_drums, hop_size), READONLY,
    "int: samples between two spectra"},
  {"samplerate", T_INT, offsetof (Py_drums, samplerate), READONLY,
    "int: sampling rate, in Hz"},
  {0} // sentinel
};

static PyMethodDef Py_drums_methods[] = {
  {"do_kick", (PyCFunction) Py_drums_do_kick, METH_VARARGS,
    "do_kick(spectrum, samples)\n\n"
    "Analyse one hop from its spectrum (a cvec of buf_size // 2 + 1 bins)\n"
    "and its hop_size samples, and return 8 values: the 6 of a call, then,\n"
    "for the kick hit get_kick_delay() hops ago, the probability that it\n"
    "was a kick drum and not a bass note (0 to 1, or 0 if that hop had no\n"
    "kick hit) and the filtered kick: that hit's strength if its\n"
    "probability reached get_kick_threshold(), else 0. Both come\n"
    "get_kick_delay() hops after the hit (2 hops: 33 ms at a hop of 500\n"
    "at 30 kHz, 23 ms at 512 at 44.1 kHz). Use either this or a call on\n"
    "one object, not both."},
  {"set_kick_threshold", (PyCFunction) Py_drums_set_kick_threshold,
    METH_VARARGS,
    "set_kick_threshold(threshold)\n\n"
    "The probability a kick hit needs to pass as a filtered kick, 0 to 1\n"
    "(default 0.3)."},
  {"get_kick_threshold", (PyCFunction) Py_drums_get_kick_threshold,
    METH_NOARGS,
    "get_kick_threshold()\n\nThe kick threshold of do_kick()."},
  {"get_kick_delay", (PyCFunction) Py_drums_get_kick_delay, METH_NOARGS,
    "get_kick_delay()\n\n"
    "Hops between a kick hit and its probability in do_kick() (2);\n"
    "times hop_size / samplerate for seconds."},
  {"get_kick_features", (PyCFunction) Py_drums_get_kick_features,
    METH_NOARGS,
    "get_kick_features()\n\n"
    "The 183 features of the last kick hit do_kick() classified, as given\n"
    "to the classifier: the hit's own 114, then the 69 template features\n"
    "of the second stage (all 0 before the first hit)."},
  {"kick_probability", (PyCFunction) Py_drums_kick_probability,
    METH_VARARGS,
    "kick_probability(features)\n\n"
    "Classify one kick hit from its 183 features (as get_kick_features()\n"
    "gives them, template features included) instead of measuring them."},
  {"set_threshold", (PyCFunction) Py_drums_set_threshold, METH_VARARGS,
    "set_threshold(sensitivity)\n\n"
    "Scale the three onset thresholds, 0.25 to 4 (default 1): above 1\n"
    "fewer hits, below 1 more."},
  {"get_threshold", (PyCFunction) Py_drums_get_threshold, METH_NOARGS,
    "get_threshold()\n\nThe threshold factor."},
  {"reset", (PyCFunction) Py_drums_reset, METH_NOARGS,
    "reset()\n\nForget the past, to start on a new song."},
  {0} // sentinel
};

PyTypeObject Py_drumsType = {
  PyVarObject_HEAD_INIT (NULL, 0)
  .tp_name = "aubio.drums",
  .tp_basicsize = sizeof (Py_drums),
  .tp_dealloc = (destructor) Py_drums_del,
  .tp_call = (ternaryfunc) Py_drums_do,
  .tp_flags = Py_TPFLAGS_DEFAULT,
  .tp_doc = Py_drums_doc,
  .tp_methods = Py_drums_methods,
  .tp_members = Py_drums_members,
  .tp_init = (initproc) Py_drums_init,
  .tp_new = Py_drums_new,
};
