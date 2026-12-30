#include <Python.h>

#include "legacy.h"

#define NPY_NO_DEPRECATED_API NPY_1_7_API_VERSION

// define numpy unique symbols for aubio
#define PY_ARRAY_UNIQUE_SYMBOL PYAUBIO_ARRAY_API
#define PY_UFUNC_UNIQUE_SYMBOL PYAUBIO_UFUNC_API

// only import array and ufunc from main module
#ifndef PY_AUBIO_MODULE_MAIN
#define NO_IMPORT_ARRAY
#endif
#include <numpy/arrayobject.h>
#ifndef PY_AUBIO_MODULE_UFUNC
#define NO_IMPORT_UFUNC
#else
#include <numpy/ufuncobject.h>
#endif

// #include <numpy/npy_3kcompat.h>

// import aubio
#define AUBIO_UNSTABLE 1
#ifdef USE_LOCAL_AUBIO
#include "aubio.h"
#else
#include <aubio/aubio.h>
#endif

#if HAVE_AUBIO_DOUBLE
// 64 bit precision with HAVE_AUBIO_DOUBLE=1
#define AUBIO_NPY_SMPL NPY_DOUBLE
#define AUBIO_NPY_SMPL_STR "float64"
#define AUBIO_NPY_SMPL_CHR "d"
#else
// default is 32 bit precision
#define AUBIO_NPY_SMPL NPY_FLOAT
#define AUBIO_NPY_SMPL_STR "float32"
#define AUBIO_NPY_SMPL_CHR "f"
#endif

// window() raises what aubio reports as a ValueError, warnings too
static inline void PyAubio_RaiseAsValueError(void) {
  PyObject *type, *value, *traceback;
  PyErr_Fetch(&type, &value, &traceback);
  Py_XDECREF(type);
  PyErr_Restore(Py_NewRef(PyExc_ValueError), value, traceback);
}

// defined in aubioproxy.c
extern PyObject *PyAubio_CFvecToArray(fvec_t *self);
// arrays aubio writes into: used in place, must be writeable and contiguous
extern int PyAubio_ArrayToCFvec(PyObject *self, fvec_t *out);
// arrays aubio only reads: copied when strided; release *owner afterwards
extern int PyAubio_ArrayToCFvecIn(PyObject *input, fvec_t *out,
                                  PyObject **owner);

// the module functions of py-musicutils.c
extern PyObject *Py_aubio_window(PyObject *self, PyObject *args);
extern PyObject *Py_aubio_level_lin(PyObject *self, PyObject *args);
extern PyObject *Py_aubio_db_spl(PyObject *self, PyObject *args);
extern PyObject *Py_aubio_silence_detection(PyObject *self, PyObject *args);
extern PyObject *Py_aubio_level_detection(PyObject *self, PyObject *args);
extern PyObject *Py_aubio_shift(PyObject *self, PyObject *args);
extern PyObject *Py_aubio_ishift(PyObject *self, PyObject *args);
extern PyObject *Py_aubio_hztomel(PyObject *self, PyObject *args,
                                  PyObject *kwds);
extern PyObject *Py_aubio_meltohz(PyObject *self, PyObject *args,
                                  PyObject *kwds);
extern PyObject *Py_aubio_hztomel_htk(PyObject *self, PyObject *args);
extern PyObject *Py_aubio_meltohz_htk(PyObject *self, PyObject *args);

// ufuncs.c
extern int add_ufuncs(PyObject *m);

// turns the pending exception, if there is one, into an ImportError that
// keeps its text. Defined in aubiomodule.c
extern void PyAubio_RaiseNumpyImportError(void);
