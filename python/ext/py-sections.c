#include "aubio-types.h"

// aubio.sections is written by hand: its do() also takes an aubio.tempo,
// which the generated wrappers (gen_code.py) can not pass.

static char Py_sections_doc[] = "" PYAUBIO_sections_doc "";

// the generated aubio.tempo object (gen_code.py, gen_struct) starts with its
// aubio object, right after the Python object header
typedef struct {
  PyObject_HEAD aubio_tempo_t *o;
} Py_tempo_head;

typedef struct {
  PyObject_HEAD aubio_sections_t *o;
  uint_t buf_size;
  uint_t hop_size;
  uint_t samplerate;
  PyObject *output;
} Py_sections;

// Where each value is in the output of a call: the type's OTHER, BUILDUP,
// ... constants. The four classes are also get_section()'s numbers.
enum {
  PY_SECTIONS_OTHER = 0,
  PY_SECTIONS_BUILDUP,
  PY_SECTIONS_DROP,
  PY_SECTIONS_BREAKDOWN,
  PY_SECTIONS_INTENSITY,
  PY_SECTIONS_BREAKDOWN_FLAG,
  PY_SECTIONS_DROP_START,
  PY_SECTIONS_RISER,
  PY_SECTIONS_NOUT
};

#if AUBIO_SECTIONS_NOUT != 8
#error "py-sections.c names 8 sections outputs: update its table"
#endif

const PyAubio_TypeConstant Py_sections_constants[] = {
    {"OTHER", PY_SECTIONS_OTHER},
    {"BUILDUP", PY_SECTIONS_BUILDUP},
    {"DROP", PY_SECTIONS_DROP},
    {"BREAKDOWN", PY_SECTIONS_BREAKDOWN},
    {"INTENSITY", PY_SECTIONS_INTENSITY},
    {"BREAKDOWN_FLAG", PY_SECTIONS_BREAKDOWN_FLAG},
    {"DROP_START", PY_SECTIONS_DROP_START},
    {"RISER", PY_SECTIONS_RISER},
    {"NOUT", AUBIO_SECTIONS_NOUT},
    {"NFEAT", AUBIO_SECTIONS_NFEAT},
    {"PROVISIONAL_NONE", aubio_sections_provisional_none},
    {"PROVISIONAL_STARTED", aubio_sections_provisional_started},
    {"PROVISIONAL_CONFIRMED", aubio_sections_provisional_confirmed},
    {"PROVISIONAL_WITHDRAWN", aubio_sections_provisional_withdrawn},
    {NULL, 0} // sentinel
};

static PyObject *Py_sections_new(PyTypeObject *type, PyObject *args,
                                 PyObject *kwds) {
  int buf_size = 0, hop_size = 0, samplerate = 0;
  Py_sections *self;
  static char *kwlist[] = {"buf_size", "hop_size", "samplerate", NULL};

  if (!PyArg_ParseTupleAndKeywords(args, kwds, "|iii", kwlist, &buf_size,
                                   &hop_size, &samplerate)) {
    return NULL;
  }
  if (buf_size < 0 || hop_size < 0 || samplerate < 0) {
    PyErr_SetString(PyExc_ValueError,
                    "can not use negative buf_size, hop_size or samplerate");
    return NULL;
  }
  self = (Py_sections *)type->tp_alloc(type, 0);
  if (self == NULL) {
    return NULL;
  }
  self->buf_size = buf_size > 0 ? (uint_t)buf_size : Py_default_vector_length;
  self->hop_size =
      hop_size > 0 ? (uint_t)hop_size : Py_default_vector_length / 2;
  self->samplerate =
      samplerate > 0 ? (uint_t)samplerate : Py_aubio_default_samplerate;
  return (PyObject *)self;
}

static int Py_sections_init(Py_sections *self, PyObject *Py_UNUSED(args),
                            PyObject *Py_UNUSED(kwds)) {
  aubio_sections_t *o;
  PyObject *output;

  o = new_aubio_sections(self->buf_size, self->hop_size, self->samplerate);
  if (o == NULL) {
    if (PyErr_Occurred() == NULL)
      PyErr_Format(PyExc_RuntimeError, "failed creating sections");
    return -1;
  }
  // a warning turned into an exception
  if (PyErr_Occurred()) {
    del_aubio_sections(o);
    return -1;
  }
  // the object is set last: numpy can detach while it allocates the arrays,
  // and other calls must find the object complete or not at all
  output = new_py_fvec(AUBIO_SECTIONS_NOUT);
  if (output == NULL) {
    Py_XDECREF(output);
    del_aubio_sections(o);
    return -1;
  }
  self->output = output;
  self->o = o;
  return 0;
}

static void Py_sections_del(Py_sections *self) {
  Py_XDECREF(self->output);
  if (self->o) {
    del_aubio_sections(self->o);
  }
  Py_TYPE(self)->tp_free((PyObject *)self);
}

static PyObject *Py_sections_do(Py_sections *self, PyObject *args,
                                PyObject *Py_UNUSED(kwds)) {
  PyObject *input, *py_tempo, *owner;
  aubio_tempo_t *tempo;
  fvec_t vecin, c_output;

  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  if (!PyArg_ParseTuple(args, "OO", &input, &py_tempo)) {
    return NULL;
  }
  if (!PyObject_TypeCheck(py_tempo, &Py_tempoType)) {
    PyErr_SetString(PyExc_TypeError,
                    "sections: the second argument must be an aubio.tempo");
    return NULL;
  }
  if (!PyAubio_IsInitialised(py_tempo, ((Py_tempo_head *)py_tempo)->o)) {
    return NULL;
  }
  if (!PyAubio_ArrayToCFvecIn(input, &vecin, &owner)) {
    return NULL;
  }
  if (vecin.length != self->hop_size) {
    PyErr_Format(PyExc_ValueError,
                 "input size of sections should be %d, not %d", self->hop_size,
                 vecin.length);
    Py_DECREF(owner);
    return NULL;
  }
  if (!PyAubio_OutputToCFvec(self->output, AUBIO_SECTIONS_NOUT, &c_output)) {
    Py_DECREF(owner);
    return NULL;
  }
  // read here: copying the input can have let the tempo's __init__ run
  tempo = ((Py_tempo_head *)py_tempo)->o;
  aubio_sections_do(self->o, &vecin, tempo, &c_output);
  Py_DECREF(owner);
  if (PyErr_Occurred() != NULL) {
    return NULL;
  }
  Py_INCREF(self->output);
  return self->output;
}

static PyObject *Py_sections_do_features(Py_sections *self, PyObject *args) {
  PyObject *input, *owner;
  fvec_t features, c_output;

  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  if (!PyArg_ParseTuple(args, "O", &input)) {
    return NULL;
  }
  if (!PyAubio_ArrayToCFvecIn(input, &features, &owner)) {
    return NULL;
  }
  if (features.length != AUBIO_SECTIONS_NFEAT) {
    PyErr_Format(PyExc_ValueError,
                 "sections.do_features expects %d features, not %d",
                 AUBIO_SECTIONS_NFEAT, features.length);
    Py_DECREF(owner);
    return NULL;
  }
  if (!PyAubio_OutputToCFvec(self->output, AUBIO_SECTIONS_NOUT, &c_output)) {
    Py_DECREF(owner);
    return NULL;
  }
  aubio_sections_do_features(self->o, &features, &c_output);
  Py_DECREF(owner);
  if (PyErr_Occurred() != NULL) {
    return NULL;
  }
  Py_INCREF(self->output);
  return self->output;
}

static PyObject *Py_sections_get_features(Py_sections *self,
                                          PyObject *Py_UNUSED(unused)) {
  PyObject *out;
  fvec_t c_out;
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  out = new_py_fvec(AUBIO_SECTIONS_NFEAT);
  if (out == NULL) {
    return NULL;
  }
  if (!PyAubio_ArrayToCFvec(out, &c_out)) {
    Py_DECREF(out);
    return NULL;
  }
  aubio_sections_get_features(self->o, &c_out);
  return out;
}

static PyObject *Py_sections_get_section(Py_sections *self,
                                         PyObject *Py_UNUSED(unused)) {
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  return PyLong_FromUnsignedLong(aubio_sections_get_section(self->o));
}

static PyObject *Py_sections_get_intensity(Py_sections *self,
                                           PyObject *Py_UNUSED(unused)) {
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  return PyFloat_FromDouble(aubio_sections_get_intensity(self->o));
}

static PyObject *Py_sections_get_breakdown(Py_sections *self,
                                           PyObject *Py_UNUSED(unused)) {
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  return PyLong_FromUnsignedLong(aubio_sections_get_breakdown(self->o));
}

static PyObject *Py_sections_get_beats(Py_sections *self,
                                       PyObject *Py_UNUSED(unused)) {
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  return PyLong_FromUnsignedLong(aubio_sections_get_beats(self->o));
}

// The getters of the last hop's values read the array the last call (or
// do_features) returned: no array, no copy.
static PyObject *Py_sections_get_probability(Py_sections *self,
                                             PyObject *args) {
  int section;
  double value;
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  if (!PyArg_ParseTuple(args, "i", &section)) {
    return NULL;
  }
  if (section < PY_SECTIONS_OTHER || section > PY_SECTIONS_BREAKDOWN) {
    PyErr_Format(PyExc_ValueError,
                 "sections.get_probability: section must be 0 to 3, not %d",
                 section);
    return NULL;
  }
  if (!PyAubio_OutputValue(self->output, section, &value)) {
    return NULL;
  }
  return PyFloat_FromDouble(value);
}

static PyObject *Py_sections_get_drop_start(Py_sections *self,
                                            PyObject *Py_UNUSED(unused)) {
  double value;
  if (!PyAubio_IsInitialised((PyObject *)self, self->o) ||
      !PyAubio_OutputValue(self->output, PY_SECTIONS_DROP_START, &value)) {
    return NULL;
  }
  return PyBool_FromLong(value > 0.);
}

static PyObject *Py_sections_get_riser(Py_sections *self,
                                       PyObject *Py_UNUSED(unused)) {
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  return PyFloat_FromDouble(aubio_sections_get_riser(self->o));
}

static PyObject *Py_sections_set_silence(Py_sections *self, PyObject *args) {
  smpl_t silence;
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  if (!PyArg_ParseTuple(args, AUBIO_NPY_SMPL_CHR, &silence)) {
    return NULL;
  }
  if (aubio_sections_set_silence(self->o, silence) != 0) {
    if (PyErr_Occurred() == NULL) {
      PyErr_SetString(PyExc_ValueError,
                      "the silence threshold must be at most 0 dB");
    } else {
      PyAubio_RaiseAsValueError();
    }
    return NULL;
  }
  Py_RETURN_NONE;
}

static PyObject *Py_sections_get_silence(Py_sections *self,
                                         PyObject *Py_UNUSED(unused)) {
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  return PyFloat_FromDouble(aubio_sections_get_silence(self->o));
}

static PyObject *Py_sections_set_provisional(Py_sections *self,
                                             PyObject *args) {
  int enable;
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  if (!PyArg_ParseTuple(args, "p", &enable)) {
    return NULL;
  }
  aubio_sections_set_provisional(self->o, enable);
  Py_RETURN_NONE;
}

static PyObject *Py_sections_get_provisional(Py_sections *self,
                                             PyObject *Py_UNUSED(unused)) {
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  return PyBool_FromLong(aubio_sections_get_provisional(self->o));
}

static PyObject *
Py_sections_get_provisional_drop_start(Py_sections *self,
                                       PyObject *Py_UNUSED(unused)) {
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  return PyLong_FromUnsignedLong(
      aubio_sections_get_provisional_drop_start(self->o));
}

static PyObject *
Py_sections_get_provisional_probability(Py_sections *self,
                                        PyObject *Py_UNUSED(unused)) {
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  return PyFloat_FromDouble(
      aubio_sections_get_provisional_probability(self->o));
}

static PyObject *Py_sections_reset(Py_sections *self,
                                   PyObject *Py_UNUSED(unused)) {
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  aubio_sections_reset(self->o);
  Py_RETURN_NONE;
}

static PyMemberDef Py_sections_members[] = {
    {"buf_size", T_INT, offsetof(Py_sections, buf_size), READONLY,
     "int: size of the FFT window, in samples"},
    {"hop_size", T_INT, offsetof(Py_sections, hop_size), READONLY,
     "int: samples given to each call"},
    {"samplerate", T_INT, offsetof(Py_sections, samplerate), READONLY,
     "int: sampling rate, in Hz"},
    {0} // sentinel
};

PYAUBIO_LOCKED_METHOD(Py_sections, Py_sections_get_section)
PYAUBIO_LOCKED_METHOD(Py_sections, Py_sections_get_intensity)
PYAUBIO_LOCKED_METHOD(Py_sections, Py_sections_get_breakdown)
PYAUBIO_LOCKED_METHOD(Py_sections, Py_sections_get_riser)
PYAUBIO_LOCKED_METHOD(Py_sections, Py_sections_get_beats)
PYAUBIO_LOCKED_METHOD(Py_sections, Py_sections_get_features)
PYAUBIO_LOCKED_METHOD(Py_sections, Py_sections_do_features)
PYAUBIO_LOCKED_METHOD(Py_sections, Py_sections_set_silence)
PYAUBIO_LOCKED_METHOD(Py_sections, Py_sections_get_silence)
PYAUBIO_LOCKED_METHOD(Py_sections, Py_sections_set_provisional)
PYAUBIO_LOCKED_METHOD(Py_sections, Py_sections_get_provisional)
PYAUBIO_LOCKED_METHOD(Py_sections, Py_sections_get_provisional_drop_start)
PYAUBIO_LOCKED_METHOD(Py_sections, Py_sections_get_provisional_probability)
PYAUBIO_LOCKED_METHOD(Py_sections, Py_sections_reset)
PYAUBIO_LOCKED_METHOD(Py_sections, Py_sections_get_probability)
PYAUBIO_LOCKED_METHOD(Py_sections, Py_sections_get_drop_start)

#ifdef Py_GIL_DISABLED
// Not PYAUBIO_LOCKED_CALL: the call also reads the tempo's aubio object, which
// calls on that tempo change, so it locks the tempo too.
static PyObject *Py_sections_do_locked(PyObject *self, PyObject *args,
                                       PyObject *kwds) {
  PyObject *result;
  PyObject *tempo = self;
  PyAubio_Call call;
  if (PyTuple_GET_SIZE(args) > 1 &&
      PyObject_TypeCheck(PyTuple_GET_ITEM(args, 1), &Py_tempoType)) {
    tempo = PyTuple_GET_ITEM(args, 1);
  }
  PyAubio_BeginCall(&call);
  Py_BEGIN_CRITICAL_SECTION2(self, tempo);
  result = Py_sections_do((Py_sections *)self, args, kwds);
  Py_END_CRITICAL_SECTION2();
  if (PyAubio_EndCall(&call, result == NULL) < 0) {
    Py_CLEAR(result);
  }
  return result;
}
#endif

PYAUBIO_LOCKED_INIT(Py_sections, Py_sections_init)

static PyMethodDef Py_sections_methods[] = {
    {"get_section", (PyCFunction)PYAUBIO_LOCKED(Py_sections_get_section),
     METH_NOARGS,
     "get_section()\n\nThe section at the last beat: 0 other, 1 buildup,\n"
     "2 drop, 3 breakdown (0 before the first beat)."},
    {"get_intensity", (PyCFunction)PYAUBIO_LOCKED(Py_sections_get_intensity),
     METH_NOARGS,
     "get_intensity()\n\nThe class probabilities weighted 0.4, 0.6, 1 and\n"
     "0, from 0 (breakdown) to 1 (drop)."},
    {"get_breakdown", (PyCFunction)PYAUBIO_LOCKED(Py_sections_get_breakdown),
     METH_NOARGS, "get_breakdown()\n\n1 while in a breakdown, 0 otherwise."},
    {"get_riser", (PyCFunction)PYAUBIO_LOCKED(Py_sections_get_riser),
     METH_NOARGS,
     "get_riser()\n\nThe tension before a drop, from 0 to 1: it passes 0.5\n"
     "when a drop is likely within the next 32 beats "
     "(output[sections.RISER])."},
    {"get_beats", (PyCFunction)PYAUBIO_LOCKED(Py_sections_get_beats),
     METH_NOARGS,
     "get_beats()\n\nThe number of beats analyzed since creation or the\n"
     "last reset."},
    {"get_features", (PyCFunction)PYAUBIO_LOCKED(Py_sections_get_features),
     METH_NOARGS,
     "get_features()\n\nThe 144 features of the last beat, as given to the\n"
     "classifier (all 0 before the first beat)."},
    {"do_features", (PyCFunction)PYAUBIO_LOCKED(Py_sections_do_features),
     METH_VARARGS,
     "do_features(features)\n\nClassify one beat from its 144 features\n"
     "instead of measuring them, and return the 8 outputs of a call."},
    {"set_silence", (PyCFunction)PYAUBIO_LOCKED(Py_sections_set_silence),
     METH_VARARGS,
     "set_silence(silence)\n\nSet the silence threshold in dB (at most 0,\n"
     "-70 by default): quieter hops are left out of the analysis."},
    {"get_silence", (PyCFunction)PYAUBIO_LOCKED(Py_sections_get_silence),
     METH_NOARGS, "get_silence()\n\nThe silence threshold, in dB."},
    {"set_provisional",
     (PyCFunction)PYAUBIO_LOCKED(Py_sections_set_provisional), METH_VARARGS,
     "set_provisional(enable)\n\n"
     "Listen for provisional drop starts (off by default): see\n"
     "get_provisional_drop_start(). The outputs of a call stay the same."},
    {"get_provisional",
     (PyCFunction)PYAUBIO_LOCKED(Py_sections_get_provisional), METH_NOARGS,
     "get_provisional()\n\nWhether it listens for provisional drop starts."},
    {"get_provisional_drop_start",
     (PyCFunction)PYAUBIO_LOCKED(Py_sections_get_provisional_drop_start),
     METH_NOARGS,
     "get_provisional_drop_start()\n\n"
     "An early signal, on the last hop: PROVISIONAL_STARTED when a drop may\n"
     "just have started, a second or so before get_drop_start() can say so.\n"
     "Then, on one later hop, PROVISIONAL_CONFIRMED with the drop start that\n"
     "confirms it, or PROVISIONAL_WITHDRAWN when none came; PROVISIONAL_NONE\n"
     "otherwise. More than half of the drop starts have no provisional one."},
    {"get_provisional_probability",
     (PyCFunction)PYAUBIO_LOCKED(Py_sections_get_provisional_probability),
     METH_NOARGS,
     "get_provisional_probability()\n\n"
     "The probability behind it on the last hop, 0 where no drop could "
     "follow."},
    {"reset", (PyCFunction)PYAUBIO_LOCKED(Py_sections_reset), METH_NOARGS,
     "reset()\n\nForget the past, to start on a new song."},
    {"get_probability",
     (PyCFunction)PYAUBIO_LOCKED(Py_sections_get_probability), METH_VARARGS,
     "get_probability(section)\n\n"
     "The probability of section (sections.OTHER, BUILDUP, DROP or\n"
     "BREAKDOWN) from the last call or do_features(): its output[section]."},
    {"get_drop_start", (PyCFunction)PYAUBIO_LOCKED(Py_sections_get_drop_start),
     METH_NOARGS,
     "get_drop_start()\n\n"
     "Whether a drop started on the last hop: its\n"
     "output[sections.DROP_START] is 1."},
    {0} // sentinel
};

PyTypeObject Py_sectionsType = {
    PyVarObject_HEAD_INIT(NULL, 0).tp_name = "aubio.sections",
    .tp_basicsize = sizeof(Py_sections),
    .tp_dealloc = (destructor)Py_sections_del,
    .tp_call = (ternaryfunc)PYAUBIO_LOCKED(Py_sections_do),
    .tp_flags = Py_TPFLAGS_DEFAULT,
    .tp_doc = Py_sections_doc,
    .tp_methods = Py_sections_methods,
    .tp_members = Py_sections_members,
    .tp_init = (initproc)PYAUBIO_LOCKED(Py_sections_init),
    .tp_new = Py_sections_new,
};
