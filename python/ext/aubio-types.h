#include <Python.h>
#include <structmember.h>

#include "aubio-docstrings.h"
#include "aubio-generated.h"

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

#define Py_default_vector_length 1024

#define Py_aubio_default_samplerate 44100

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

#ifndef PATH_MAX
#ifdef MAX_PATH
#define PATH_MAX MAX_PATH
#else
#define PATH_MAX 1024
#endif
#endif

// compat with Python < 2.6
#ifndef Py_TYPE
#define Py_TYPE(ob) (((PyObject *)(ob))->ob_type)
#endif

extern PyTypeObject Py_cvecType;

// An object made with X.__new__(X) and never passed to __init__ holds no
// aubio object: its methods must raise instead of dereferencing NULL.
static inline int PyAubio_IsInitialised(PyObject *self, const void *o) {
  if (o == NULL) {
    PyErr_Format(PyExc_RuntimeError, "%s object is not initialised",
                 Py_TYPE(self)->tp_name);
    return 0;
  }
  return 1;
}

// A copy of a string argument: the char* that PyArg_Parse* returns for "s"
// belongs to the Python str and dies with it. Release with PyMem_Free.
static inline char_t *PyAubio_StrDup(const char_t *s) {
  size_t len = strlen(s);
  char_t *copy = (char_t *)PyMem_Malloc(len + 1);
  if (copy == NULL) {
    PyErr_NoMemory();
    return NULL;
  }
  memcpy(copy, s, len + 1);
  return copy;
}

// Free-threaded Python (3.13t and later) runs two calls on one object at once.
// There, every entry point in a type table, tp_init too, holds a critical
// section on the object: the table has PYAUBIO_LOCKED (name), the wrapper
// name_locked that one of the macros below defines. With the GIL it has name
// itself, and no wrapper is compiled.
//
// A critical section is suspended when its thread detaches: to wait for
// another lock, while numpy copies a large array, or to run Python code. So a
// call keeps its views of the arrays in locals, with references to them, and
// the call into aubio must not detach: it runs no Python.
#ifndef Py_BEGIN_CRITICAL_SECTION // before Python 3.13
#define Py_BEGIN_CRITICAL_SECTION(op) {
#define Py_END_CRITICAL_SECTION() }
#endif

#ifdef Py_GIL_DISABLED

// aubio gives a warning in the middle of a call into it, and PyErr_WarnEx
// runs Python code, which suspends the section. So the wrappers open a
// PyAubio_Call around the section: the warnings are kept in it (see
// aubiomodule.c) and given once the call is over.
typedef struct PyAubio_Warning PyAubio_Warning;

typedef struct PyAubio_Call {
  struct PyAubio_Call *outer;
  PyAubio_Warning *first;
  PyAubio_Warning **last;
} PyAubio_Call;

extern void PyAubio_BeginCall(PyAubio_Call *call);
// gives the call's warnings. -1 if the call had not failed and a warning
// became an exception, which is then set.
extern int PyAubio_EndCall(PyAubio_Call *call, int failed);

// the setters raise what aubio reports as a ValueError, warnings too
static inline void PyAubio_RaiseAsValueError(void) {
  PyObject *type, *value, *traceback;
  PyErr_Fetch(&type, &value, &traceback);
  Py_XDECREF(type);
  PyErr_Restore(Py_NewRef(PyExc_ValueError), value, traceback);
}

#define PYAUBIO_LOCKED(name) name##_locked

// a METH_VARARGS or METH_NOARGS method
#define PYAUBIO_LOCKED_METHOD(type, name)                                      \
  static PyObject *name##_locked(PyObject *self, PyObject *args) {             \
    PyObject *result;                                                          \
    PyAubio_Call call;                                                         \
    PyAubio_BeginCall(&call);                                                  \
    Py_BEGIN_CRITICAL_SECTION(self);                                           \
    result = name((type *)self, args);                                         \
    Py_END_CRITICAL_SECTION();                                                 \
    if (PyAubio_EndCall(&call, result == NULL) < 0) {                          \
      Py_CLEAR(result);                                                        \
    }                                                                          \
    return result;                                                             \
  }

// a setter, which turns any exception of its own into a ValueError
#define PYAUBIO_LOCKED_SETTER(type, name)                                      \
  static PyObject *name##_locked(PyObject *self, PyObject *args) {             \
    PyObject *result;                                                          \
    PyAubio_Call call;                                                         \
    PyAubio_BeginCall(&call);                                                  \
    Py_BEGIN_CRITICAL_SECTION(self);                                           \
    result = name((type *)self, args);                                         \
    Py_END_CRITICAL_SECTION();                                                 \
    if (PyAubio_EndCall(&call, result == NULL) < 0) {                          \
      Py_CLEAR(result);                                                        \
      PyAubio_RaiseAsValueError();                                             \
    }                                                                          \
    return result;                                                             \
  }

// a tp_call
#define PYAUBIO_LOCKED_CALL(type, name)                                        \
  static PyObject *name##_locked(PyObject *self, PyObject *args,               \
                                 PyObject *kwds) {                             \
    PyObject *result;                                                          \
    PyAubio_Call call;                                                         \
    PyAubio_BeginCall(&call);                                                  \
    Py_BEGIN_CRITICAL_SECTION(self);                                           \
    result = name((type *)self, args, kwds);                                   \
    Py_END_CRITICAL_SECTION();                                                 \
    if (PyAubio_EndCall(&call, result == NULL) < 0) {                          \
      Py_CLEAR(result);                                                        \
    }                                                                          \
    return result;                                                             \
  }

// a tp_init: it can be called again on an object another thread is using
#define PYAUBIO_LOCKED_INIT(type, name)                                        \
  static int name##_locked(PyObject *self, PyObject *args, PyObject *kwds) {   \
    int result;                                                                \
    PyAubio_Call call;                                                         \
    PyAubio_BeginCall(&call);                                                  \
    Py_BEGIN_CRITICAL_SECTION(self);                                           \
    result = name((type *)self, args, kwds);                                   \
    Py_END_CRITICAL_SECTION();                                                 \
    if (PyAubio_EndCall(&call, result < 0) < 0) {                              \
      result = -1;                                                             \
    }                                                                          \
    return result;                                                             \
  }

#else

#define PYAUBIO_LOCKED(name) name
#define PYAUBIO_LOCKED_METHOD(type, name)
#define PYAUBIO_LOCKED_SETTER(type, name)
#define PYAUBIO_LOCKED_CALL(type, name)
#define PYAUBIO_LOCKED_INIT(type, name)

#endif

PyObject *new_py_fvec(uint_t length);
PyObject *new_py_cvec(uint_t length);
PyObject *new_py_fmat(uint_t height, uint_t length);

// defined in aubio-proxy.c
extern int PyAubio_IsValidVector(PyObject *input);

extern PyObject *PyAubio_CFvecToArray(fvec_t *self);
// arrays aubio writes into: used in place, must be writeable and contiguous
extern int PyAubio_ArrayToCFvec(PyObject *self, fvec_t *out);
// an output array an object keeps: also refused unless it still has length
// values, since a caller can resize it in place
extern int PyAubio_OutputToCFvec(PyObject *array, uint_t length, fvec_t *out);
// arrays aubio only reads: copied when strided; release *owner afterwards
extern int PyAubio_ArrayToCFvecIn(PyObject *input, fvec_t *out,
                                  PyObject **owner);

// The two arrays of a cvec, held while aubio uses its data: cvec.norm = ...
// on another thread can replace them during a call.
typedef struct {
  PyObject *norm;
  PyObject *phas;
} PyAubio_CvecArrays;

// points *out into the cvec input; release *arrays once aubio is done
extern int PyAubio_PyCvecToCCvec(PyObject *input, cvec_t *out,
                                 PyAubio_CvecArrays *arrays);

// the same for a cvec an object keeps and aubio writes into: also refused if
// norm or phas is read-only or longer than its length
extern int PyAubio_OutputToCCvec(PyObject *cvec, cvec_t *out,
                                 PyAubio_CvecArrays *arrays);

static inline void PyAubio_ReleaseCvec(PyAubio_CvecArrays *arrays) {
  Py_CLEAR(arrays->norm);
  Py_CLEAR(arrays->phas);
}

extern PyObject *PyAubio_CFmatToArray(const fmat_t *self);
extern int PyAubio_ArrayToCFmat(PyObject *input, fmat_t *out);
extern int PyAubio_ArrayToCFmatIn(PyObject *input, fmat_t *out,
                                  PyObject **owner);

// The value at index k of an output array the object made (new_py_fvec),
// for the getters that name its values: no copy, no new array. A caller
// holds that array and could have resized it (ndarray.resize) or changed its
// dtype or strides: then raise ValueError, return 0, and read nothing.
static inline int PyAubio_OutputValue(PyObject *array, npy_intp k,
                                      double *value) {
  PyArrayObject *a = (PyArrayObject *)array;
  if (a == NULL) {
    PyErr_SetString(PyExc_RuntimeError, "object is not initialised");
    return 0;
  }
  if (PyArray_NDIM(a) != 1 || PyArray_TYPE(a) != AUBIO_NPY_SMPL || k < 0 ||
      PyArray_DIM(a, 0) <= k) {
    PyErr_SetString(
        PyExc_ValueError,
        "the output array was resized or retyped: its values are gone");
    return 0;
  }
  *value = (double)*(const smpl_t *)PyArray_GETPTR1(a, k);
  return 1;
}

// An int constant of a type, as aubio.drums.KICK: a table ends with a NULL
// name. Set once on the ready type, before the module exposes it.
typedef struct {
  const char *name;
  long value;
} PyAubio_TypeConstant;

extern int PyAubio_AddTypeConstants(PyTypeObject *type,
                                    const PyAubio_TypeConstant *constants);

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

// hand written wrappers
extern PyTypeObject Py_filterType;

extern PyTypeObject Py_filterbankType;

extern PyTypeObject Py_fftType;

extern PyTypeObject Py_pvocType;

extern PyTypeObject Py_drumsType;
extern PyTypeObject Py_notefinderType;
extern const PyAubio_TypeConstant Py_notefinder_constants[];
extern const PyAubio_TypeConstant Py_drums_constants[];
extern PyTypeObject Py_sectionsType;
extern const PyAubio_TypeConstant Py_sections_constants[];
