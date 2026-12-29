#include "aubio-types.h"

static char Py_fft_doc[] = ""
                           "fft(win_s=1024)\n"
                           "\n"
                           "Compute Fast Fourier Transforms.\n"
                           "\n"
                           "Parameters\n"
                           "----------\n"
                           "win_s : int\n"
                           "    size of the FFT to compute\n"
                           "\n"
                           "Example\n"
                           "-------\n"
                           ">>> x = aubio.fvec(512)\n"
                           ">>> f = aubio.fft(512)\n"
                           ">>> c = f(x); c\n"
                           "aubio cvec of 257 elements\n"
                           ">>> x2 = f.rdo(c); x2.shape\n"
                           "(512,)\n"
                           "";

typedef struct {
  PyObject_HEAD aubio_fft_t *o;
  uint_t win_s;
  // do / rdo output results
  PyObject *doout;
  PyObject *rdoout;
} Py_fft;

static PyObject *Py_fft_new(PyTypeObject *type, PyObject *args,
                            PyObject *kwds) {
  int win_s = 0;
  Py_fft *self;
  static char *kwlist[] = {"win_s", NULL};

  if (!PyArg_ParseTupleAndKeywords(args, kwds, "|I", kwlist, &win_s)) {
    return NULL;
  }

  self = (Py_fft *)type->tp_alloc(type, 0);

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

  return (PyObject *)self;
}

static int Py_fft_init(Py_fft *self, PyObject *Py_UNUSED(args),
                       PyObject *Py_UNUSED(kwds)) {
  aubio_fft_t *o;
  PyObject *doout, *rdoout;

  o = new_aubio_fft(self->win_s);
  if (o == NULL) {
    // PyErr_Format(PyExc_RuntimeError, ...) was set above by new_ which called
    // AUBIO_ERR when failing, unless there was no memory
    if (PyErr_Occurred() == NULL)
      PyErr_NoMemory();
    return -1;
  }

  // the object is set last: numpy can detach while it allocates the arrays,
  // and other calls must find the object complete or not at all
  doout = new_py_cvec(self->win_s);
  rdoout = new_py_fvec(self->win_s);
  if (doout == NULL || rdoout == NULL) {
    Py_XDECREF(doout);
    Py_XDECREF(rdoout);
    del_aubio_fft(o);
    return -1;
  }
  self->doout = doout;
  self->rdoout = rdoout;
  self->o = o;

  return 0;
}

static void Py_fft_del(Py_fft *self) {
  Py_XDECREF(self->doout);
  Py_XDECREF(self->rdoout);
  if (self->o) {
    del_aubio_fft(self->o);
  }
  Py_TYPE(self)->tp_free((PyObject *)self);
}

static PyObject *Py_fft_do(Py_fft *self, PyObject *args,
                           PyObject *Py_UNUSED(kwds)) {
  PyObject *input, *owner;
  fvec_t vecin;
  cvec_t c_out;
  PyAubio_CvecArrays arrays;

  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }

  if (!PyArg_ParseTuple(args, "O", &input)) {
    return NULL;
  }

  if (!PyAubio_ArrayToCFvecIn(input, &vecin, &owner)) {
    return NULL;
  }

  if (vecin.length != self->win_s) {
    PyErr_Format(PyExc_ValueError,
                 "input array has length %d, but fft expects length %d",
                 vecin.length, self->win_s);
    Py_DECREF(owner);
    return NULL;
  }

  if (!PyAubio_OutputToCCvec(self->doout, &c_out, &arrays)) {
    Py_DECREF(owner);
    return NULL;
  }
  // compute the function
  aubio_fft_do(self->o, &vecin, &c_out);
  Py_DECREF(owner);
  PyAubio_ReleaseCvec(&arrays);
  if (PyErr_Occurred() != NULL) {
    return NULL;
  }
  Py_INCREF(self->doout);
  return self->doout;
}

static PyMemberDef Py_fft_members[] = {
    {"win_s", T_INT, offsetof(Py_fft, win_s), READONLY, "size of the window"},
    {0}};

static PyObject *Py_fft_rdo(Py_fft *self, PyObject *args) {
  PyObject *input;
  cvec_t cvecin;
  fvec_t out;
  PyAubio_CvecArrays arrays;

  if (!PyAubio_IsInitialised((PyObject *)self, self->o)) {
    return NULL;
  }

  if (!PyArg_ParseTuple(args, "O", &input)) {
    return NULL;
  }

  if (!PyAubio_PyCvecToCCvec(input, &cvecin, &arrays)) {
    return NULL;
  }

  if (cvecin.length != self->win_s / 2 + 1) {
    PyErr_Format(PyExc_ValueError,
                 "input cvec has length %d, but fft expects length %d",
                 cvecin.length, self->win_s / 2 + 1);
    PyAubio_ReleaseCvec(&arrays);
    return NULL;
  }

  if (!PyAubio_OutputToCFvec(self->rdoout, self->win_s, &out)) {
    PyAubio_ReleaseCvec(&arrays);
    return NULL;
  }
  // compute the function
  aubio_fft_rdo(self->o, &cvecin, &out);
  PyAubio_ReleaseCvec(&arrays);
  if (PyErr_Occurred() != NULL) {
    return NULL;
  }
  Py_INCREF(self->rdoout);
  return self->rdoout;
}

PYAUBIO_LOCKED_METHOD(Py_fft, Py_fft_rdo)
PYAUBIO_LOCKED_CALL(Py_fft, Py_fft_do)
PYAUBIO_LOCKED_INIT(Py_fft, Py_fft_init)

static PyMethodDef Py_fft_methods[] = {
    {"rdo", (PyCFunction)PYAUBIO_LOCKED(Py_fft_rdo), METH_VARARGS,
     "synthesis of spectral grain"},
    {0}};

PyTypeObject Py_fftType = {
    PyVarObject_HEAD_INIT(NULL, 0).tp_name = "aubio.fft",
    .tp_basicsize = sizeof(Py_fft),
    .tp_dealloc = (destructor)Py_fft_del,
    .tp_call = (ternaryfunc)PYAUBIO_LOCKED(Py_fft_do),
    .tp_flags = Py_TPFLAGS_DEFAULT,
    .tp_doc = Py_fft_doc,
    .tp_methods = Py_fft_methods,
    .tp_members = Py_fft_members,
    .tp_init = (initproc)PYAUBIO_LOCKED(Py_fft_init),
    .tp_new = Py_fft_new,
};
