#include "aubio-types.h"
#include "spectral/filterbank_priv.h"

static char Py_filterbank_doc[] =
    ""
    "filterbank(n_filters=40, win_s=1024)\n"
    "\n"
    "Create a bank of spectral filters. Each instance is a callable\n"
    "that holds a matrix of coefficients.\n"
    "\n"
    "See also :meth:`set_mel_coeffs`, :meth:`set_mel_coeffs_htk`,\n"
    ":meth:`set_mel_coeffs_slaney`, :meth:`set_triangle_bands`, and\n"
    ":meth:`set_coeffs`.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "n_filters : int\n"
    "    Number of filters to create.\n"
    "win_s : int\n"
    "    Size of the input spectrum to process.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> f = aubio.filterbank(128, 1024)\n"
    ">>> f.set_mel_coeffs(44100, 0, 10000)\n"
    ">>> c = aubio.cvec(1024)\n"
    ">>> f(c).shape\n"
    "(128,)\n"
    "";

static char Py_filterbank_set_triangle_bands_doc[] =
    ""
    "set_triangle_bands(freqs, samplerate)\n"
    "\n"
    "Set triangular bands. The coefficients will be set to triangular\n"
    "overlapping windows using the boundaries specified by `freqs`.\n"
    "\n"
    "`freqs` should contain `n_filters + 2` frequencies in Hz, ordered\n"
    "by value, from smallest to largest. The first element should be greater\n"
    "or equal to zero; the last element should be smaller or equal to\n"
    "`samplerate / 2`.\n"
    "\n"
    "ValueError is raised, and the filters stay as they were, when a\n"
    "frequency is NaN, infinite, below 0 or lower than the one before it,\n"
    "and when `samplerate` isn't a finite number above 0.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "freqs: fvec\n"
    "    List of frequencies, in Hz.\n"
    "samplerate : float\n"
    "    Sampling-rate of the expected input.\n"
    "\n"
    "Example\n"
    "-------\n"
    ">>> fb = aubio.filterbank(n_filters=100, win_s=2048)\n"
    ">>> samplerate = 44100; freqs = np.linspace(0, 20200, 102)\n"
    ">>> fb.set_triangle_bands(aubio.fvec(freqs), samplerate)\n"
    "";

static char Py_filterbank_set_mel_coeffs_slaney_doc[] =
    ""
    "set_mel_coeffs_slaney(samplerate)\n"
    "\n"
    "Set coefficients of filterbank to match Slaney's Auditory Toolbox.\n"
    "\n"
    "The filter coefficients will be set as in Malcolm Slaney's\n"
    "implementation. The filterbank should have been created with\n"
    "`n_filters = 40`.\n"
    "\n"
    "This is approximately equivalent to using :meth:`set_mel_coeffs` with\n"
    "`fmin = 400./3., fmax = 6853.84`.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "samplerate : float\n"
    "    Sampling-rate of the expected input.\n"
    "\n"
    "References\n"
    "----------\n"
    "\n"
    "Malcolm Slaney, `Auditory Toolbox Version 2, Technical Report #1998-010\n"
    "<https://engineering.purdue.edu/~malcolm/interval/1998-010/>`_\n"
    "";

static char Py_filterbank_set_mel_coeffs_doc[] =
    ""
    "set_mel_coeffs(samplerate, fmin, fmax)\n"
    "\n"
    "Set coefficients of filterbank to linearly spaced mel scale.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "samplerate : float\n"
    "    Sampling-rate of the expected input.\n"
    "fmin : float\n"
    "    Lower frequency boundary of the first filter.\n"
    "fmax : float\n"
    "    Upper frequency boundary of the last filter.\n"
    "\n"
    "See also\n"
    "--------\n"
    "hztomel\n"
    "";

static char Py_filterbank_set_mel_coeffs_htk_doc[] =
    ""
    "set_mel_coeffs_htk(samplerate, fmin, fmax)\n"
    "\n"
    "Set coefficients of the filters to be linearly spaced in the HTK mel "
    "scale.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "samplerate : float\n"
    "    Sampling-rate of the expected input.\n"
    "fmin : float\n"
    "    Lower frequency boundary of the first filter.\n"
    "fmax : float\n"
    "    Upper frequency boundary of the last filter.\n"
    "\n"
    "See also\n"
    "--------\n"
    "hztomel with `htk=True`\n"
    "";

static char Py_filterbank_get_coeffs_doc[] =
    ""
    "get_coeffs()\n"
    "\n"
    "Get coefficients matrix of filterbank.\n"
    "\n"
    "Returns\n"
    "-------\n"
    "array_like\n"
    "    Array of shape (n_filters, win_s/2+1) containing the coefficients.\n"
    "";

static char Py_filterbank_set_coeffs_doc[] =
    ""
    "set_coeffs(coeffs)\n"
    "\n"
    "Set coefficients of filterbank.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "coeffs : fmat\n"
    "    Array of shape (n_filters, win_s/2+1) containing the coefficients.\n"
    "";

static char Py_filterbank_set_power_doc[] =
    ""
    "set_power(power)\n"
    "\n"
    "Set power applied to input spectrum of filterbank.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "power : float\n"
    "    Power to raise input spectrum to before computing the filters.\n"
    "    ValueError is raised if it is NaN or infinite.\n"
    "";

static char Py_filterbank_get_power_doc[] = ""
                                            "get_power()\n"
                                            "\n"
                                            "Get power applied to filterbank.\n"
                                            "\n"
                                            "Returns\n"
                                            "-------\n"
                                            "float\n"
                                            "    Power parameter.\n"
                                            "";

static char Py_filterbank_set_norm_doc[] =
    ""
    "set_norm(norm)\n"
    "\n"
    "Set norm parameter. If set to `0`, the filters will not be normalized.\n"
    "If set to `1`, each triangular filter is scaled to an area of 1 over\n"
    "frequency in Hz. Default to `1`.\n"
    "\n"
    "This function should be called *before* :meth:`set_triangle_bands`,\n"
    ":meth:`set_mel_coeffs`, :meth:`set_mel_coeffs_htk`, or\n"
    ":meth:`set_mel_coeffs_slaney`.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "norm : int\n"
    "   `0` to disable, `1` to enable\n"
    "";

static char Py_filterbank_get_norm_doc[] = ""
                                           "get_norm()\n"
                                           "\n"
                                           "Get norm parameter of filterbank.\n"
                                           "\n"
                                           "Returns\n"
                                           "-------\n"
                                           "float\n"
                                           "    Norm parameter.\n"
                                           "";

typedef struct {
  PyObject_HEAD aubio_filterbank_t *o;
  uint_t n_filters;
  uint_t win_s;
  // set_coeffs's row table, kept here to be reused. Unlike the other inputs
  // it can be: it is filled after the last point where the call can be
  // interrupted, and used at once.
  fmat_t coeffs;
  PyObject *out;
} Py_filterbank;

static PyObject *Py_filterbank_new(PyTypeObject *type, PyObject *args,
                                   PyObject *kwds) {
  int win_s = 0, n_filters = 0;
  Py_filterbank *self;
  static char *kwlist[] = {"n_filters", "win_s", NULL};

  if (!PyArg_ParseTupleAndKeywords(args, kwds, "|ii", kwlist, &n_filters,
                                   &win_s)) {
    return NULL;
  }

  self = (Py_filterbank *)type->tp_alloc(type, 0);

  if (self == NULL) {
    return NULL;
  }

  self->win_s = Py_default_vector_length;
  if (win_s > 0) {
    self->win_s = win_s;
  } else if (win_s < 0) {
    PyErr_SetString(PyExc_ValueError, "can not use negative window size");
    Py_DECREF(self);
    return NULL;
  }

  self->n_filters = 40;
  if (n_filters > 0) {
    self->n_filters = n_filters;
  } else if (n_filters < 0) {
    PyErr_SetString(PyExc_ValueError, "can not use negative number of filters");
    Py_DECREF(self);
    return NULL;
  }

  return (PyObject *)self;
}

static int Py_filterbank_init(Py_filterbank *self, PyObject *Py_UNUSED(args),
                              PyObject *Py_UNUSED(kwds)) {
  aubio_filterbank_t *o;
  PyObject *out;

  o = new_aubio_filterbank(self->n_filters, self->win_s);
  if (o == NULL) {
    PyErr_Format(PyExc_RuntimeError,
                 "error creating filterbank with"
                 " n_filters=%d, win_s=%d",
                 self->n_filters, self->win_s);
    return -1;
  }
  // the object is set last: numpy can detach while it allocates the arrays,
  // and other calls must find the object complete or not at all
  out = new_py_fvec(self->n_filters);
  if (out == NULL) {
    Py_XDECREF(out);
    del_aubio_filterbank(o);
    return -1;
  }
  self->out = out;
  self->o = o;

  return 0;
}

static void Py_filterbank_del(Py_filterbank *self) {
  free(self->coeffs.data);
  if (self->o) {
    del_aubio_filterbank(self->o);
  }
  Py_XDECREF(self->out);
  Py_TYPE(self)->tp_free((PyObject *)self);
}

static PyObject *Py_filterbank_do(Py_filterbank *self, PyObject *args,
                                  PyObject *Py_UNUSED(kwds)) {
  PyObject *input;
  cvec_t vec;
  fvec_t c_out;
  PyAubio_CvecArrays arrays;

  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }

  if (!PyArg_ParseTuple(args, "O", &input)) {
    return NULL;
  }

  if (!PyAubio_PyCvecToCCvec(input, &vec, &arrays)) {
    return NULL;
  }

  if (vec.length != self->win_s / 2 + 1) {
    PyErr_Format(PyExc_ValueError,
                 "input cvec has length %d, but filterbank expects length %d",
                 vec.length, self->win_s / 2 + 1);
    PyAubio_ReleaseCvec(&arrays);
    return NULL;
  }

  if (!PyAubio_OutputToCFvec(self->out, self->n_filters, &c_out)) {
    PyAubio_ReleaseCvec(&arrays);
    return NULL;
  }
  // compute the function
  aubio_filterbank_do(self->o, &vec, &c_out);
  PyAubio_ReleaseCvec(&arrays);
  if (PyErr_Occurred() != NULL) {
    return NULL;
  }
  Py_INCREF(self->out);
  return self->out;
}

static PyMemberDef Py_filterbank_members[] = {
    {"win_s", T_INT, offsetof(Py_filterbank, win_s), READONLY,
     "size of the window"},
    {"n_filters", T_INT, offsetof(Py_filterbank, n_filters), READONLY,
     "number of filters"},
    {0} /* sentinel */
};

static PyObject *Py_filterbank_set_triangle_bands(Py_filterbank *self,
                                                  PyObject *args) {
  uint_t err = 0;

  PyObject *input, *owner;
  fvec_t freqs;
  smpl_t samplerate;
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }

  if (!PyArg_ParseTuple(args, "O" AUBIO_NPY_SMPL_CHR, &input, &samplerate)) {
    return NULL;
  }

  if (input == NULL) {
    return NULL;
  }

  if (!PyAubio_ArrayToCFvecIn(input, &freqs, &owner)) {
    return NULL;
  }

  err = aubio_filterbank_set_triangle_bands(self->o, &freqs, samplerate);
  Py_DECREF(owner);
  if (err > 0 || PyErr_Occurred() != NULL) {
    if (PyErr_Occurred() == NULL) {
      PyErr_SetString(PyExc_ValueError, "error running set_triangle_bands");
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

static PyObject *Py_filterbank_set_mel_coeffs_slaney(Py_filterbank *self,
                                                     PyObject *args) {
  uint_t err = 0;

  smpl_t samplerate;
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }

  if (!PyArg_ParseTuple(args, AUBIO_NPY_SMPL_CHR, &samplerate)) {
    return NULL;
  }

  err = aubio_filterbank_set_mel_coeffs_slaney(self->o, samplerate);
  if (err > 0 || PyErr_Occurred() != NULL) {
    if (PyErr_Occurred() == NULL) {
      PyErr_SetString(PyExc_ValueError, "error running set_mel_coeffs_slaney");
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

static PyObject *Py_filterbank_set_mel_coeffs(Py_filterbank *self,
                                              PyObject *args) {
  uint_t err = 0;

  smpl_t samplerate;
  smpl_t freq_min;
  smpl_t freq_max;
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }

  if (!PyArg_ParseTuple(
          args, AUBIO_NPY_SMPL_CHR AUBIO_NPY_SMPL_CHR AUBIO_NPY_SMPL_CHR,
          &samplerate, &freq_min, &freq_max)) {
    return NULL;
  }

  err =
      aubio_filterbank_set_mel_coeffs(self->o, samplerate, freq_min, freq_max);
  if (err > 0 || PyErr_Occurred() != NULL) {
    if (PyErr_Occurred() == NULL) {
      PyErr_SetString(PyExc_ValueError, "error running set_mel_coeffs");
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

static PyObject *Py_filterbank_set_mel_coeffs_htk(Py_filterbank *self,
                                                  PyObject *args) {
  uint_t err = 0;

  smpl_t samplerate;
  smpl_t freq_min;
  smpl_t freq_max;
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }

  if (!PyArg_ParseTuple(
          args, AUBIO_NPY_SMPL_CHR AUBIO_NPY_SMPL_CHR AUBIO_NPY_SMPL_CHR,
          &samplerate, &freq_min, &freq_max)) {
    return NULL;
  }

  err = aubio_filterbank_set_mel_coeffs_htk(self->o, samplerate, freq_min,
                                            freq_max);
  if (err > 0 || PyErr_Occurred() != NULL) {
    if (PyErr_Occurred() == NULL) {
      PyErr_SetString(PyExc_ValueError, "error running set_mel_coeffs_htk");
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

static PyObject *Py_filterbank_set_coeffs(Py_filterbank *self, PyObject *args) {
  uint_t err = 0;

  PyObject *input, *owner;
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }

  if (!PyArg_ParseTuple(args, "O", &input)) {
    return NULL;
  }

  if (!PyAubio_ArrayToCFmatIn(input, &(self->coeffs), &owner)) {
    return NULL;
  }

  if (self->coeffs.height != self->n_filters ||
      self->coeffs.length != self->win_s / 2 + 1) {
    PyErr_Format(PyExc_ValueError,
                 "filterbank.set_coeffs expects coefficients"
                 " of shape (%d, %d), got (%d, %d)",
                 self->n_filters, self->win_s / 2 + 1, self->coeffs.height,
                 self->coeffs.length);
    Py_DECREF(owner);
    return NULL;
  }

  err = aubio_filterbank_set_coeffs(self->o, &(self->coeffs));
  Py_DECREF(owner);

  if (err > 0 || PyErr_Occurred() != NULL) {
    if (PyErr_Occurred() == NULL) {
      PyErr_SetString(PyExc_ValueError,
                      "error when setting filter coefficients");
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

static PyObject *Py_filterbank_get_coeffs(Py_filterbank *self,
                                          PyObject *Py_UNUSED(unused)) {
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  /* a copy: Python never writes through the matrix, so the filterbank
     keeps multiplying each filter's nonzero span only */
  return (PyObject *)PyAubio_CFmatToArray(
      aubio_filterbank_peek_coeffs(self->o));
}

static PyObject *Py_filterbank_set_power(Py_filterbank *self, PyObject *args) {
  smpl_t power;

  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }

  if (!PyArg_ParseTuple(args, AUBIO_NPY_SMPL_CHR, &power)) {
    return NULL;
  }
  if (aubio_filterbank_set_power(self->o, power) || PyErr_Occurred() != NULL) {
    if (PyErr_Occurred() == NULL) {
      PyErr_SetString(PyExc_ValueError, "error running filterbank.set_power");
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

static PyObject *Py_filterbank_get_power(Py_filterbank *self,
                                         PyObject *Py_UNUSED(unused)) {
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  return (PyObject *)PyFloat_FromDouble(aubio_filterbank_get_power(self->o));
}

static PyObject *Py_filterbank_set_norm(Py_filterbank *self, PyObject *args) {
  smpl_t norm;

  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }

  if (!PyArg_ParseTuple(args, AUBIO_NPY_SMPL_CHR, &norm)) {
    return NULL;
  }
  if (aubio_filterbank_set_norm(self->o, norm) || PyErr_Occurred() != NULL) {
    if (PyErr_Occurred() == NULL) {
      PyErr_SetString(PyExc_ValueError, "error running filterbank.set_norm");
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

static PyObject *Py_filterbank_get_norm(Py_filterbank *self,
                                        PyObject *Py_UNUSED(unused)) {
  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }
  return (PyObject *)PyFloat_FromDouble(aubio_filterbank_get_norm(self->o));
}

PYAUBIO_LOCKED_SETTER(Py_filterbank, Py_filterbank_set_triangle_bands)
PYAUBIO_LOCKED_SETTER(Py_filterbank, Py_filterbank_set_mel_coeffs_slaney)
PYAUBIO_LOCKED_SETTER(Py_filterbank, Py_filterbank_set_mel_coeffs)
PYAUBIO_LOCKED_SETTER(Py_filterbank, Py_filterbank_set_mel_coeffs_htk)
PYAUBIO_LOCKED_METHOD(Py_filterbank, Py_filterbank_get_coeffs)
PYAUBIO_LOCKED_SETTER(Py_filterbank, Py_filterbank_set_coeffs)
PYAUBIO_LOCKED_SETTER(Py_filterbank, Py_filterbank_set_power)
PYAUBIO_LOCKED_METHOD(Py_filterbank, Py_filterbank_get_power)
PYAUBIO_LOCKED_SETTER(Py_filterbank, Py_filterbank_set_norm)
PYAUBIO_LOCKED_METHOD(Py_filterbank, Py_filterbank_get_norm)
PYAUBIO_LOCKED_CALL(Py_filterbank, Py_filterbank_do)
PYAUBIO_LOCKED_INIT(Py_filterbank, Py_filterbank_init)

static PyMethodDef Py_filterbank_methods[] = {
    {"set_triangle_bands",
     (PyCFunction)PYAUBIO_LOCKED(Py_filterbank_set_triangle_bands),
     METH_VARARGS, Py_filterbank_set_triangle_bands_doc},
    {"set_mel_coeffs_slaney",
     (PyCFunction)PYAUBIO_LOCKED(Py_filterbank_set_mel_coeffs_slaney),
     METH_VARARGS, Py_filterbank_set_mel_coeffs_slaney_doc},
    {"set_mel_coeffs",
     (PyCFunction)PYAUBIO_LOCKED(Py_filterbank_set_mel_coeffs), METH_VARARGS,
     Py_filterbank_set_mel_coeffs_doc},
    {"set_mel_coeffs_htk",
     (PyCFunction)PYAUBIO_LOCKED(Py_filterbank_set_mel_coeffs_htk),
     METH_VARARGS, Py_filterbank_set_mel_coeffs_htk_doc},
    {"get_coeffs", (PyCFunction)PYAUBIO_LOCKED(Py_filterbank_get_coeffs),
     METH_NOARGS, Py_filterbank_get_coeffs_doc},
    {"set_coeffs", (PyCFunction)PYAUBIO_LOCKED(Py_filterbank_set_coeffs),
     METH_VARARGS, Py_filterbank_set_coeffs_doc},
    {"set_power", (PyCFunction)PYAUBIO_LOCKED(Py_filterbank_set_power),
     METH_VARARGS, Py_filterbank_set_power_doc},
    {"get_power", (PyCFunction)PYAUBIO_LOCKED(Py_filterbank_get_power),
     METH_NOARGS, Py_filterbank_get_power_doc},
    {"set_norm", (PyCFunction)PYAUBIO_LOCKED(Py_filterbank_set_norm),
     METH_VARARGS, Py_filterbank_set_norm_doc},
    {"get_norm", (PyCFunction)PYAUBIO_LOCKED(Py_filterbank_get_norm),
     METH_NOARGS, Py_filterbank_get_norm_doc},
    {0}};

PyTypeObject Py_filterbankType = {
    PyVarObject_HEAD_INIT(NULL, 0).tp_name = "aubio.filterbank",
    .tp_basicsize = sizeof(Py_filterbank),
    .tp_dealloc = (destructor)Py_filterbank_del,
    .tp_call = (ternaryfunc)PYAUBIO_LOCKED(Py_filterbank_do),
    .tp_flags = Py_TPFLAGS_DEFAULT,
    .tp_doc = Py_filterbank_doc,
    .tp_methods = Py_filterbank_methods,
    .tp_members = Py_filterbank_members,
    .tp_init = (initproc)PYAUBIO_LOCKED(Py_filterbank_init),
    .tp_new = Py_filterbank_new,
};
