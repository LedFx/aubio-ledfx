#include "aubio-types.h"

typedef struct {
  PyObject_HEAD aubio_filter_t *o;
  uint_t order;
  PyObject *out;
} Py_filter;

static char Py_filter_doc[] = ""
                              "digital_filter(order=7)\n"
                              "\n"
                              "Create a digital filter.\n"
                              "";

static char Py_filter_set_c_weighting_doc[] =
    ""
    "set_c_weighting(samplerate)\n"
    "\n"
    "Set filter coefficients to C-weighting.\n"
    "\n"
    "`samplerate` should be one of 8000, 11025, 16000, 22050, 24000, 32000,\n"
    "44100, 48000, 88200, 96000, or 192000. `order` of the filter should be "
    "5.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "samplerate : int\n"
    "    Sampling-rate of the input signal, in Hz.\n"
    "";

static char Py_filter_set_a_weighting_doc[] =
    ""
    "set_a_weighting(samplerate)\n"
    "\n"
    "Set filter coefficients to A-weighting.\n"
    "\n"
    "`samplerate` should be one of 8000, 11025, 16000, 22050, 24000, 32000,\n"
    "44100, 48000, 88200, 96000, or 192000. `order` of the filter should be "
    "7.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "samplerate : int\n"
    "    Sampling-rate of the input signal.\n"
    "";

static char Py_filter_set_biquad_doc[] =
    ""
    "set_biquad(b0, b1, b2, a1, a2)\n"
    "\n"
    "Set biquad coefficients. `order` of the filter should be 3.\n"
    "ValueError is raised, and the filter stays as it was, if one of them is\n"
    "NaN or infinite.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "b0 : float\n"
    "    Forward filter coefficient.\n"
    "b1 : float\n"
    "    Forward filter coefficient.\n"
    "b2 : float\n"
    "    Forward filter coefficient.\n"
    "a1 : float\n"
    "    Feedback filter coefficient.\n"
    "a2 : float\n"
    "    Feedback filter coefficient.\n"
    "";

static char Py_filter_reset_doc[] =
    ""
    "reset()\n"
    "\n"
    "Clear the filter memory (past inputs and outputs), as if the filter\n"
    "had only processed silence. The coefficients are kept.\n"
    "\n"
    "A non-finite output (NaN or infinity) already resets the memory at the\n"
    "end of the call that produced it, so the next call starts clean.\n"
    "";

static PyObject *Py_filter_new(PyTypeObject *type, PyObject *args,
                               PyObject *kwds) {
  int order = 0;
  Py_filter *self;
  static char *kwlist[] = {"order", NULL};

  if (!PyArg_ParseTupleAndKeywords(args, kwds, "|i", kwlist, &order)) {
    return NULL;
  }

  self = (Py_filter *)type->tp_alloc(type, 0);

  if (self == NULL) {
    return NULL;
  }

  self->order = 7;

  if (order > 0) {
    self->order = order;
  } else if (order < 0) {
    PyErr_SetString(PyExc_ValueError, "can not use negative order");
    Py_DECREF(self);
    return NULL;
  }

  return (PyObject *)self;
}

static int Py_filter_init(Py_filter *self, PyObject *Py_UNUSED(args),
                          PyObject *Py_UNUSED(kwds)) {
  aubio_filter_t *o = new_aubio_filter(self->order);
  // a failed second __init__ keeps the object other calls may be using
  if (o == NULL) {
    // the library says why, unless there was no memory
    if (PyErr_Occurred() == NULL)
      PyErr_NoMemory();
    return -1;
  }
  self->o = o;
  self->out = NULL;
  return 0;
}

static void Py_filter_del(Py_filter *self) {
  Py_XDECREF(self->out);
  if (self->o)
    del_aubio_filter(self->o);
  Py_TYPE(self)->tp_free((PyObject *)self);
}

static PyObject *Py_filter_do(Py_filter *self, PyObject *args,
                              PyObject *Py_UNUSED(kwds)) {
  PyObject *input, *owner, *out, *old = NULL;
  fvec_t vec, c_out;

  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }

  if (!PyArg_ParseTuple(args, "O:digital_filter.do", &input)) {
    return NULL;
  }

  if (input == NULL) {
    return NULL;
  }

  if (!PyAubio_ArrayToCFvecIn(input, &vec, &owner)) {
    return NULL;
  }

  // the output array is made on the first call, and made again when the
  // input length changes: the filter memory carries over either way
  if (self->out == NULL ||
      PyArray_SIZE((PyArrayObject *)self->out) != (npy_intp)vec.length) {
    out = new_py_fvec(vec.length);
    if (out == NULL) {
      Py_DECREF(owner);
      return NULL;
    }
    old = self->out;
    self->out = out;
  }
  // this call writes into and returns this array, even if another call gives
  // the filter a new one before it ends
  out = Py_NewRef(self->out);
  Py_XDECREF(old);

  if (!PyAubio_ArrayToCFvec(out, &c_out)) {
    Py_DECREF(owner);
    Py_DECREF(out);
    return NULL;
  }
  // compute the function
  aubio_filter_do_outplace(self->o, &vec, &c_out);
  Py_DECREF(owner);
  if (PyErr_Occurred() != NULL) {
    Py_DECREF(out);
    return NULL;
  }
  return out;
}

static PyObject *Py_filter_reset(Py_filter *self, PyObject *Py_UNUSED(unused)) {
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  aubio_filter_do_reset(self->o);
  Py_RETURN_NONE;
}

static PyObject *Py_filter_set_c_weighting(Py_filter *self, PyObject *args) {
  uint_t err = 0;
  int samplerate;
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  if (!PyArg_ParseTuple(args, "i", &samplerate)) {
    return NULL;
  }

  // aubio refuses a samplerate of 0 or less, and says why
  err = aubio_filter_set_c_weighting(self->o, (uint_t)samplerate);
  if (err > 0 || PyErr_Occurred() != NULL) {
    if (PyErr_Occurred() == NULL) {
      PyErr_SetString(PyExc_ValueError,
                      "error when setting filter to C-weighting");
    } else {
      // change the RuntimeError into ValueError
      PyObject *type, *value, *traceback;
      PyErr_Fetch(&type, &value, &traceback);
      Py_XDECREF(type);
      type = PyExc_ValueError;
      Py_XINCREF(type);
      PyErr_Restore(type, value, traceback);
    }
    return NULL;
  }
  Py_RETURN_NONE;
}

static PyObject *Py_filter_set_a_weighting(Py_filter *self, PyObject *args) {
  uint_t err = 0;
  int samplerate;
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  if (!PyArg_ParseTuple(args, "i", &samplerate)) {
    return NULL;
  }

  // aubio refuses a samplerate of 0 or less, and says why
  err = aubio_filter_set_a_weighting(self->o, (uint_t)samplerate);
  if (err > 0 || PyErr_Occurred() != NULL) {
    if (PyErr_Occurred() == NULL) {
      PyErr_SetString(PyExc_ValueError,
                      "error when setting filter to A-weighting");
    } else {
      // change the RuntimeError into ValueError
      PyObject *type, *value, *traceback;
      PyErr_Fetch(&type, &value, &traceback);
      Py_XDECREF(type);
      type = PyExc_ValueError;
      Py_XINCREF(type);
      PyErr_Restore(type, value, traceback);
    }
    return NULL;
  }
  Py_RETURN_NONE;
}

static PyObject *Py_filter_set_biquad(Py_filter *self, PyObject *args) {
  uint_t err = 0;
  /* doubles, as "d" writes: lsmp_t is a long double in double-precision
     builds, and aubio_filter_set_biquad converts them */
  double b0, b1, b2, a1, a2;
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  if (!PyArg_ParseTuple(args, "ddddd", &b0, &b1, &b2, &a1, &a2)) {
    return NULL;
  }

  err = aubio_filter_set_biquad(self->o, b0, b1, b2, a1, a2);
  if (err > 0 || PyErr_Occurred() != NULL) {
    if (PyErr_Occurred() == NULL) {
      PyErr_SetString(PyExc_ValueError,
                      "error when setting filter with biquad coefficients");
    } else {
      // change the RuntimeError into ValueError
      PyObject *type, *value, *traceback;
      PyErr_Fetch(&type, &value, &traceback);
      Py_XDECREF(type);
      type = PyExc_ValueError;
      Py_XINCREF(type);
      PyErr_Restore(type, value, traceback);
    }
    return NULL;
  }
  Py_RETURN_NONE;
}

static PyMemberDef Py_filter_members[] = {
    {"order", T_INT, offsetof(Py_filter, order), READONLY,
     "order of the filter"},
    {0} /* Sentinel */
};

PYAUBIO_LOCKED_SETTER(Py_filter, Py_filter_set_c_weighting)
PYAUBIO_LOCKED_SETTER(Py_filter, Py_filter_set_a_weighting)
PYAUBIO_LOCKED_SETTER(Py_filter, Py_filter_set_biquad)
PYAUBIO_LOCKED_METHOD(Py_filter, Py_filter_reset)
PYAUBIO_LOCKED_CALL(Py_filter, Py_filter_do)
PYAUBIO_LOCKED_INIT(Py_filter, Py_filter_init)

static PyMethodDef Py_filter_methods[] = {
    {"set_c_weighting", (PyCFunction)PYAUBIO_LOCKED(Py_filter_set_c_weighting),
     METH_VARARGS, Py_filter_set_c_weighting_doc},
    {"set_a_weighting", (PyCFunction)PYAUBIO_LOCKED(Py_filter_set_a_weighting),
     METH_VARARGS, Py_filter_set_a_weighting_doc},
    {"set_biquad", (PyCFunction)PYAUBIO_LOCKED(Py_filter_set_biquad),
     METH_VARARGS, Py_filter_set_biquad_doc},
    {"reset", (PyCFunction)PYAUBIO_LOCKED(Py_filter_reset), METH_NOARGS,
     Py_filter_reset_doc},
    {0}};

PyTypeObject Py_filterType = {
    PyVarObject_HEAD_INIT(NULL, 0).tp_name = "aubio.digital_filter",
    .tp_basicsize = sizeof(Py_filter),
    .tp_dealloc = (destructor)Py_filter_del,
    .tp_call = (ternaryfunc)PYAUBIO_LOCKED(Py_filter_do),
    .tp_flags = Py_TPFLAGS_DEFAULT,
    .tp_doc = Py_filter_doc,
    .tp_methods = Py_filter_methods,
    .tp_members = Py_filter_members,
    .tp_init = (initproc)PYAUBIO_LOCKED(Py_filter_init),
    .tp_new = Py_filter_new,
};
