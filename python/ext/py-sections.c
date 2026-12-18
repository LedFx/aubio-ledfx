#include "aubio-types.h"

// aubio.sections is written by hand: its do() also takes an aubio.tempo,
// which the generated wrappers (gen_code.py) can not pass.

static char Py_sections_doc[] = ""
PYAUBIO_sections_doc
"";

// the generated aubio.tempo object (gen_code.py, gen_struct) starts with its
// aubio object, right after the Python object header
typedef struct
{
  PyObject_HEAD
  aubio_tempo_t *o;
} Py_tempo_head;

typedef struct
{
  PyObject_HEAD
  aubio_sections_t *o;
  uint_t buf_size;
  uint_t hop_size;
  uint_t samplerate;
  fvec_t vecin;
  PyObject *output;
  fvec_t c_output;
} Py_sections;

static PyObject *
Py_sections_new (PyTypeObject * type, PyObject * args, PyObject * kwds)
{
  int buf_size = 0, hop_size = 0, samplerate = 0;
  Py_sections *self;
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
  self = (Py_sections *) type->tp_alloc (type, 0);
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
Py_sections_init (Py_sections * self, PyObject * Py_UNUSED(args),
    PyObject * Py_UNUSED(kwds))
{
  self->o = new_aubio_sections (self->buf_size, self->hop_size,
      self->samplerate);
  if (self->o == NULL) {
    if (PyErr_Occurred () == NULL)
      PyErr_Format (PyExc_RuntimeError, "failed creating sections");
    return -1;
  }
  self->output = new_py_fvec (AUBIO_SECTIONS_NOUT);
  if (self->output == NULL) {
    return -1;
  }
  return 0;
}

static void
Py_sections_del (Py_sections * self)
{
  Py_XDECREF (self->output);
  if (self->o) {
    del_aubio_sections (self->o);
  }
  Py_TYPE (self)->tp_free ((PyObject *) self);
}

static PyObject *
Py_sections_do (Py_sections * self, PyObject * args,
    PyObject * Py_UNUSED(kwds))
{
  PyObject *input, *py_tempo, *owner;
  aubio_tempo_t *tempo;

  if (!PyAubio_IsInitialised ((PyObject *)self, self->o)) {
    return NULL;
  }
  if (!PyArg_ParseTuple (args, "OO", &input, &py_tempo)) {
    return NULL;
  }
  if (!PyObject_TypeCheck (py_tempo, &Py_tempoType)) {
    PyErr_SetString (PyExc_TypeError,
        "sections: the second argument must be an aubio.tempo");
    return NULL;
  }
  tempo = ((Py_tempo_head *) py_tempo)->o;
  if (!PyAubio_IsInitialised (py_tempo, tempo)) {
    return NULL;
  }
  if (!PyAubio_ArrayToCFvecIn (input, &(self->vecin), &owner)) {
    return NULL;
  }
  if (self->vecin.length != self->hop_size) {
    PyErr_Format (PyExc_ValueError,
        "input size of sections should be %d, not %d",
        self->hop_size, self->vecin.length);
    Py_DECREF (owner);
    return NULL;
  }
  if (!PyAubio_ArrayToCFvec (self->output, &(self->c_output))) {
    Py_DECREF (owner);
    return NULL;
  }
  aubio_sections_do (self->o, &(self->vecin), tempo, &(self->c_output));
  Py_DECREF (owner);
  if (PyErr_Occurred () != NULL) {
    return NULL;
  }
  Py_INCREF (self->output);
  return self->output;
}

static PyObject *
Py_sections_do_features (Py_sections * self, PyObject * args)
{
  PyObject *input, *owner;
  fvec_t features;

  if (!PyAubio_IsInitialised ((PyObject *)self, self->o)) {
    return NULL;
  }
  if (!PyArg_ParseTuple (args, "O", &input)) {
    return NULL;
  }
  if (!PyAubio_ArrayToCFvecIn (input, &features, &owner)) {
    return NULL;
  }
  if (features.length != AUBIO_SECTIONS_NFEAT) {
    PyErr_Format (PyExc_ValueError,
        "sections.do_features expects %d features, not %d",
        AUBIO_SECTIONS_NFEAT, features.length);
    Py_DECREF (owner);
    return NULL;
  }
  if (!PyAubio_ArrayToCFvec (self->output, &(self->c_output))) {
    Py_DECREF (owner);
    return NULL;
  }
  aubio_sections_do_features (self->o, &features, &(self->c_output));
  Py_DECREF (owner);
  if (PyErr_Occurred () != NULL) {
    return NULL;
  }
  Py_INCREF (self->output);
  return self->output;
}

static PyObject *
Py_sections_get_features (Py_sections * self, PyObject * Py_UNUSED(unused))
{
  PyObject *out;
  fvec_t c_out;
  if (!PyAubio_IsInitialised ((PyObject *)self, self->o)) {
    return NULL;
  }
  out = new_py_fvec (AUBIO_SECTIONS_NFEAT);
  if (out == NULL) {
    return NULL;
  }
  if (!PyAubio_ArrayToCFvec (out, &c_out)) {
    Py_DECREF (out);
    return NULL;
  }
  aubio_sections_get_features (self->o, &c_out);
  return out;
}

static PyObject *
Py_sections_get_section (Py_sections * self, PyObject * Py_UNUSED(unused))
{
  if (!PyAubio_IsInitialised ((PyObject *)self, self->o)) {
    return NULL;
  }
  return PyLong_FromLong ((long) aubio_sections_get_section (self->o));
}

static PyObject *
Py_sections_get_intensity (Py_sections * self, PyObject * Py_UNUSED(unused))
{
  if (!PyAubio_IsInitialised ((PyObject *)self, self->o)) {
    return NULL;
  }
  return PyFloat_FromDouble (aubio_sections_get_intensity (self->o));
}

static PyObject *
Py_sections_get_breakdown (Py_sections * self, PyObject * Py_UNUSED(unused))
{
  if (!PyAubio_IsInitialised ((PyObject *)self, self->o)) {
    return NULL;
  }
  return PyLong_FromLong ((long) aubio_sections_get_breakdown (self->o));
}

static PyObject *
Py_sections_get_beats (Py_sections * self, PyObject * Py_UNUSED(unused))
{
  if (!PyAubio_IsInitialised ((PyObject *)self, self->o)) {
    return NULL;
  }
  return PyLong_FromLong ((long) aubio_sections_get_beats (self->o));
}

static PyObject *
Py_sections_reset (Py_sections * self, PyObject * Py_UNUSED(unused))
{
  if (!PyAubio_IsInitialised ((PyObject *)self, self->o)) {
    return NULL;
  }
  aubio_sections_reset (self->o);
  Py_RETURN_NONE;
}

static PyMemberDef Py_sections_members[] = {
  {"buf_size", T_INT, offsetof (Py_sections, buf_size), READONLY,
    "int: size of the FFT window, in samples"},
  {"hop_size", T_INT, offsetof (Py_sections, hop_size), READONLY,
    "int: samples given to each call"},
  {"samplerate", T_INT, offsetof (Py_sections, samplerate), READONLY,
    "int: sampling rate, in Hz"},
  {0} // sentinel
};

static PyMethodDef Py_sections_methods[] = {
  {"get_section", (PyCFunction) Py_sections_get_section, METH_NOARGS,
    "get_section()\n\nThe section at the last beat: 0 other, 1 buildup,\n"
    "2 drop, 3 breakdown (0 before the first beat)."},
  {"get_intensity", (PyCFunction) Py_sections_get_intensity, METH_NOARGS,
    "get_intensity()\n\nThe class probabilities weighted 0.4, 0.6, 1 and\n"
    "0, from 0 (breakdown) to 1 (drop)."},
  {"get_breakdown", (PyCFunction) Py_sections_get_breakdown, METH_NOARGS,
    "get_breakdown()\n\n1 while in a breakdown, 0 otherwise."},
  {"get_beats", (PyCFunction) Py_sections_get_beats, METH_NOARGS,
    "get_beats()\n\nThe number of beats analysed since creation or the\n"
    "last reset."},
  {"get_features", (PyCFunction) Py_sections_get_features, METH_NOARGS,
    "get_features()\n\nThe 144 features of the last beat, as given to the\n"
    "classifier (all 0 before the first beat)."},
  {"do_features", (PyCFunction) Py_sections_do_features, METH_VARARGS,
    "do_features(features)\n\nClassify one beat from its 144 features\n"
    "instead of measuring them, and return the 7 outputs of a call."},
  {"reset", (PyCFunction) Py_sections_reset, METH_NOARGS,
    "reset()\n\nForget the past, to start on a new song."},
  {0} // sentinel
};

PyTypeObject Py_sectionsType = {
  PyVarObject_HEAD_INIT (NULL, 0)
  .tp_name = "aubio.sections",
  .tp_basicsize = sizeof (Py_sections),
  .tp_dealloc = (destructor) Py_sections_del,
  .tp_call = (ternaryfunc) Py_sections_do,
  .tp_flags = Py_TPFLAGS_DEFAULT,
  .tp_doc = Py_sections_doc,
  .tp_methods = Py_sections_methods,
  .tp_members = Py_sections_members,
  .tp_init = (initproc) Py_sections_init,
  .tp_new = Py_sections_new,
};
