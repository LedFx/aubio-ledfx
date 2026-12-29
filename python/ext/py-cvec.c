#include "aubio-types.h"

/* cvec type definition

class cvec():
    def __new__(self, length = 1024):
        self.length = length / 2 + 1
        self.norm = np.zeros(length / 2 + 1)
        self.phas = np.zeros(length / 2 + 1)

*/

// special python type for cvec
typedef struct {
  PyObject_HEAD PyObject *norm;
  PyObject *phas;
  uint_t length;
} Py_cvec;

static char Py_cvec_doc[] =
    ""
    "cvec(length=1024)\n"
    "\n"
    "A container holding spectral data.\n"
    "\n"
    "Create one `cvec` to store the spectral information of a window\n"
    "of `length` points. The data will be stored  in two vectors,\n"
    ":attr:`phas` and :attr:`norm`, each of shape (:attr:`length`,),\n"
    "where the attribute `length` is half the window's, plus one.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "length : int\n"
    "   Size of the window, in samples.\n"
    "\n"
    "Examples\n"
    "--------\n"
    ">>> c = aubio.cvec(1024)\n"
    ">>> c\n"
    "aubio cvec of 513 elements\n"
    ">>> c.length\n"
    "513\n"
    ">>> c.norm.dtype, c.phas.dtype\n"
    "(dtype('float32'), dtype('float32'))\n"
    ">>> c.norm.shape, c.phas.shape\n"
    "((513,), (513,))\n"
    "\n"
    "See Also\n"
    "--------\n"
    "fvec, fft, pvoc\n"
    "";

PyObject *new_py_cvec(uint_t length) {
  npy_intp dims[] = {length / 2 + 1, 1};
  Py_cvec *vec = (Py_cvec *)PyObject_New(Py_cvec, &Py_cvecType);
  if (vec == NULL) {
    return NULL;
  }
  vec->length = length / 2 + 1;
  vec->norm = PyArray_ZEROS(1, dims, AUBIO_NPY_SMPL, 0);
  vec->phas = PyArray_ZEROS(1, dims, AUBIO_NPY_SMPL, 0);
  if (vec->norm == NULL || vec->phas == NULL) {
    Py_DECREF(vec);
    return NULL;
  }
  return (PyObject *)vec;
}

int PyAubio_PyCvecToCCvec(PyObject *input, cvec_t *out,
                          PyAubio_CvecArrays *arrays) {
  Py_cvec *in;

  arrays->norm = NULL;
  arrays->phas = NULL;
  if (input == NULL || !PyObject_TypeCheck(input, &Py_cvecType)) {
    PyErr_SetString(PyExc_ValueError, "input array should be aubio.cvec");
    return 0;
  }
  in = (Py_cvec *)input;
  // only take the references here: the setters swap the arrays under the
  // same lock, and the ones held stay alive whatever they do
  Py_BEGIN_CRITICAL_SECTION(input);
  arrays->norm = Py_NewRef(in->norm);
  arrays->phas = Py_NewRef(in->phas);
  Py_END_CRITICAL_SECTION();
  // their type can be changed in place too, and SIZE counts values of any type
  if (PyArray_TYPE((PyArrayObject *)arrays->norm) != AUBIO_NPY_SMPL ||
      PyArray_TYPE((PyArrayObject *)arrays->phas) != AUBIO_NPY_SMPL) {
    PyErr_SetString(PyExc_ValueError,
                    "cvec: norm and phas should be " AUBIO_NPY_SMPL_STR);
    PyAubio_ReleaseCvec(arrays);
    return 0;
  }
  // the arrays can be resized in place (ndarray.resize): never hand
  // aubio fewer values than the length it will read
  if (PyArray_SIZE((PyArrayObject *)arrays->norm) < (npy_intp)in->length ||
      PyArray_SIZE((PyArrayObject *)arrays->phas) < (npy_intp)in->length) {
    PyErr_SetString(PyExc_ValueError,
                    "cvec: norm and phas hold fewer values than its length");
    PyAubio_ReleaseCvec(arrays);
    return 0;
  }
  out->norm = (smpl_t *)PyArray_GETPTR1((PyArrayObject *)arrays->norm, 0);
  out->phas = (smpl_t *)PyArray_GETPTR1((PyArrayObject *)arrays->phas, 0);
  out->length = in->length;
  return 1;
}

static PyObject *Py_cvec_new(PyTypeObject *type, PyObject *args,
                             PyObject *kwds) {
  int length = 0;
  npy_intp dims[] = {0, 1};
  Py_cvec *self;
  static char *kwlist[] = {"length", NULL};

  if (!PyArg_ParseTupleAndKeywords(args, kwds, "|I", kwlist, &length)) {
    return NULL;
  }

  if (length < 0) {
    PyErr_SetString(PyExc_ValueError,
                    "can not use negative number of elements");
    return NULL;
  }

  self = (Py_cvec *)type->tp_alloc(type, 0);
  if (self == NULL) {
    return NULL;
  }

  self->length = Py_default_vector_length / 2 + 1;
  if (length > 0) {
    self->length = length / 2 + 1;
  }

  // the arrays are made here, not in __init__, so that an object made with
  // cvec.__new__(cvec) alone is complete too
  dims[0] = self->length;
  self->phas = PyArray_ZEROS(1, dims, AUBIO_NPY_SMPL, 0);
  self->norm = PyArray_ZEROS(1, dims, AUBIO_NPY_SMPL, 0);
  if (self->phas == NULL || self->norm == NULL) {
    Py_DECREF(self);
    return NULL;
  }

  return (PyObject *)self;
}

static void Py_cvec_del(Py_cvec *self) {
  Py_XDECREF(self->norm);
  Py_XDECREF(self->phas);
  Py_TYPE(self)->tp_free((PyObject *)self);
}

static PyObject *Py_cvec_repr(Py_cvec *self) {
  PyObject *format = NULL;
  PyObject *args = NULL;
  PyObject *result = NULL;

  format = PyUnicode_FromString("aubio cvec of %d elements");
  if (format == NULL) {
    goto fail;
  }

  args = PyLong_FromLong(self->length);
  if (args == NULL) {
    goto fail;
  }
  // hide actual norm / phas content

  result = PyUnicode_Format(format, args);

fail:
  Py_XDECREF(format);
  Py_XDECREF(args);

  return result;
}

static PyObject *Py_cvec_get_norm(Py_cvec *self, void *Py_UNUSED(closure)) {
  PyObject *array;
  // a new reference: self->norm must still exist after our caller returns it
  Py_BEGIN_CRITICAL_SECTION(self);
  array = Py_NewRef(self->norm);
  Py_END_CRITICAL_SECTION();
  return array;
}

static PyObject *Py_cvec_get_phas(Py_cvec *self, void *Py_UNUSED(closure)) {
  PyObject *array;
  // a new reference: self->phas must still exist after our caller returns it
  Py_BEGIN_CRITICAL_SECTION(self);
  array = Py_NewRef(self->phas);
  Py_END_CRITICAL_SECTION();
  return array;
}

static int Py_cvec_set_norm(Py_cvec *vec, PyObject *input,
                            void *Py_UNUSED(closure)) {
  npy_intp length;
  PyObject *array, *old;
  if (!PyAubio_IsValidVector(input)) {
    return -1;
  }
  length = PyArray_SIZE((PyArrayObject *)input);
  if (length != vec->length) {
    PyErr_Format(PyExc_ValueError,
                 "input array has length %" NPY_INTP_FMT
                 ", but cvec has length %d",
                 length, vec->length);
    return -1;
  }

  // aubio reads and writes this array for as long as the cvec holds it:
  // keep it if it is C-contiguous and writeable, else hold a copy that is
  array = PyArray_FromAny(input, PyArray_DescrFromType(AUBIO_NPY_SMPL), 1, 1,
                          NPY_ARRAY_CARRAY | NPY_ARRAY_NOTSWAPPED, NULL);
  if (array == NULL) {
    return -1;
  }
  Py_BEGIN_CRITICAL_SECTION(vec);
  old = vec->norm;
  vec->norm = array;
  Py_END_CRITICAL_SECTION();
  // outside the lock: freeing the old array can run Python code
  Py_XDECREF(old);
  return 0;
}

static int Py_cvec_set_phas(Py_cvec *vec, PyObject *input,
                            void *Py_UNUSED(closure)) {
  npy_intp length;
  PyObject *array, *old;
  if (!PyAubio_IsValidVector(input)) {
    return -1;
  }
  length = PyArray_SIZE((PyArrayObject *)input);
  if (length != vec->length) {
    PyErr_Format(PyExc_ValueError,
                 "input array has length %" NPY_INTP_FMT
                 ", but cvec has length %d",
                 length, vec->length);
    return -1;
  }

  // aubio reads and writes this array for as long as the cvec holds it:
  // keep it if it is C-contiguous and writeable, else hold a copy that is
  array = PyArray_FromAny(input, PyArray_DescrFromType(AUBIO_NPY_SMPL), 1, 1,
                          NPY_ARRAY_CARRAY | NPY_ARRAY_NOTSWAPPED, NULL);
  if (array == NULL) {
    return -1;
  }
  Py_BEGIN_CRITICAL_SECTION(vec);
  old = vec->phas;
  vec->phas = array;
  Py_END_CRITICAL_SECTION();
  // outside the lock: freeing the old array can run Python code
  Py_XDECREF(old);
  return 0;
}

static PyMemberDef Py_cvec_members[] = {
    // TODO remove READONLY flag and define getter/setter
    {"length", T_INT, offsetof(Py_cvec, length), READONLY,
     "int: Length of `norm` and `phas` vectors."},
    {0} /* Sentinel */
};

static PyMethodDef Py_cvec_methods[] = {{0}};

static PyGetSetDef Py_cvec_getseters[] = {
    {"norm", (getter)Py_cvec_get_norm, (setter)Py_cvec_set_norm,
     "numpy.ndarray: Vector of shape `(length,)` containing the magnitude.",
     NULL},
    {"phas", (getter)Py_cvec_get_phas, (setter)Py_cvec_set_phas,
     "numpy.ndarray: Vector of shape `(length,)` containing the phase.", NULL},
    {0} /* sentinel */
};

PyTypeObject Py_cvecType = {
    PyVarObject_HEAD_INIT(NULL, 0).tp_name = "aubio.cvec",
    .tp_basicsize = sizeof(Py_cvec),
    .tp_dealloc = (destructor)Py_cvec_del,
    .tp_repr = (reprfunc)Py_cvec_repr,
    .tp_flags = Py_TPFLAGS_DEFAULT,
    .tp_doc = Py_cvec_doc,
    .tp_methods = Py_cvec_methods,
    .tp_members = Py_cvec_members,
    .tp_getset = Py_cvec_getseters,
    .tp_new = Py_cvec_new,
};
