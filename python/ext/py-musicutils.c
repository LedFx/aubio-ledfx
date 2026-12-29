#include "aubio-types.h"

PyObject *Py_aubio_window(PyObject *Py_UNUSED(self), PyObject *args) {
  const char_t *wintype = NULL;
  int winlen = 0;
  fvec_t *window = NULL;
  PyObject *array;

  if (!PyArg_ParseTuple(args, "|si", &wintype, &winlen)) {
    return NULL;
  }
  if (winlen < 0) {
    PyErr_SetString(PyExc_ValueError, "can not use negative window size");
    return NULL;
  }

  window = new_aubio_window(wintype, winlen);
  if (window == NULL) {
    if (PyErr_Occurred() == NULL) {
      PyErr_SetString(PyExc_ValueError, "failed computing window");
    } else {
      PyAubio_RaiseAsValueError();
    }
    return NULL;
  }

  array = PyAubio_CFvecToArray(window);
  del_fvec(window);
  return array;
}

PyObject *Py_aubio_level_lin(PyObject *Py_UNUSED(self), PyObject *args) {
  PyObject *input;
  fvec_t vec;
  PyObject *owner;
  PyObject *level_lin;

  if (!PyArg_ParseTuple(args, "O:level_lin", &input)) {
    return NULL;
  }

  if (input == NULL) {
    return NULL;
  }

  if (!PyAubio_ArrayToCFvecIn(input, &vec, &owner)) {
    return NULL;
  }

  level_lin = PyFloat_FromDouble(aubio_level_lin(&vec));
  Py_DECREF(owner);
  if (level_lin == NULL) {
    PyErr_SetString(PyExc_ValueError, "failed computing level_lin");
    return NULL;
  }

  return level_lin;
}

PyObject *Py_aubio_db_spl(PyObject *Py_UNUSED(self), PyObject *args) {
  PyObject *input;
  fvec_t vec;
  PyObject *owner;
  PyObject *db_spl;

  if (!PyArg_ParseTuple(args, "O:db_spl", &input)) {
    return NULL;
  }

  if (input == NULL) {
    return NULL;
  }

  if (!PyAubio_ArrayToCFvecIn(input, &vec, &owner)) {
    return NULL;
  }

  db_spl = PyFloat_FromDouble(aubio_db_spl(&vec));
  Py_DECREF(owner);
  if (db_spl == NULL) {
    PyErr_SetString(PyExc_ValueError, "failed computing db_spl");
    return NULL;
  }

  return db_spl;
}

PyObject *Py_aubio_silence_detection(PyObject *Py_UNUSED(self),
                                     PyObject *args) {
  PyObject *input;
  fvec_t vec;
  PyObject *owner;
  PyObject *silence_detection;
  smpl_t threshold;

  if (!PyArg_ParseTuple(args, "O" AUBIO_NPY_SMPL_CHR ":silence_detection",
                        &input, &threshold)) {
    return NULL;
  }

  if (input == NULL) {
    return NULL;
  }

  if (!PyAubio_ArrayToCFvecIn(input, &vec, &owner)) {
    return NULL;
  }

  silence_detection = PyLong_FromLong(aubio_silence_detection(&vec, threshold));
  Py_DECREF(owner);
  if (silence_detection == NULL) {
    PyErr_SetString(PyExc_ValueError, "failed computing silence_detection");
    return NULL;
  }

  return silence_detection;
}

PyObject *Py_aubio_level_detection(PyObject *Py_UNUSED(self), PyObject *args) {
  PyObject *input;
  fvec_t vec;
  PyObject *owner;
  PyObject *level_detection;
  smpl_t threshold;

  if (!PyArg_ParseTuple(args, "O" AUBIO_NPY_SMPL_CHR ":level_detection", &input,
                        &threshold)) {
    return NULL;
  }

  if (input == NULL) {
    return NULL;
  }

  if (!PyAubio_ArrayToCFvecIn(input, &vec, &owner)) {
    return NULL;
  }

  level_detection = PyFloat_FromDouble(aubio_level_detection(&vec, threshold));
  Py_DECREF(owner);
  if (level_detection == NULL) {
    PyErr_SetString(PyExc_ValueError, "failed computing level_detection");
    return NULL;
  }

  return level_detection;
}

PyObject *Py_aubio_shift(PyObject *Py_UNUSED(self), PyObject *args) {
  PyObject *input;
  fvec_t vec;

  if (!PyArg_ParseTuple(args, "O:shift", &input)) {
    return NULL;
  }

  if (input == NULL) {
    return NULL;
  }

  if (!PyAubio_ArrayToCFvec(input, &vec)) {
    return NULL;
  }

  fvec_shift(&vec);

  // a view of the array, not of vec's data alone: it keeps the array alive
  return PyArray_View((PyArrayObject *)input, NULL, &PyArray_Type);
}

PyObject *Py_aubio_ishift(PyObject *Py_UNUSED(self), PyObject *args) {
  PyObject *input;
  fvec_t vec;

  if (!PyArg_ParseTuple(args, "O:ishift", &input)) {
    return NULL;
  }

  if (input == NULL) {
    return NULL;
  }

  if (!PyAubio_ArrayToCFvec(input, &vec)) {
    return NULL;
  }

  fvec_ishift(&vec);

  // a view of the array, not of vec's data alone: it keeps the array alive
  return PyArray_View((PyArrayObject *)input, NULL, &PyArray_Type);
}

PyObject *Py_aubio_hztomel(PyObject *Py_UNUSED(self), PyObject *args,
                           PyObject *kwds) {
  smpl_t v, out;
  int htk = 0;
  static char *kwlist[] = {"f", "htk", NULL};
  if (!PyArg_ParseTupleAndKeywords(args, kwds, AUBIO_NPY_SMPL_CHR "|p", kwlist,
                                   &v, &htk)) {
    return NULL;
  }
  out = htk ? aubio_hztomel_htk(v) : aubio_hztomel(v);
  // a warning turned into an exception
  if (PyErr_Occurred()) {
    return NULL;
  }
  return PyFloat_FromDouble(out);
}

PyObject *Py_aubio_meltohz(PyObject *Py_UNUSED(self), PyObject *args,
                           PyObject *kwds) {
  smpl_t v, out;
  int htk = 0;
  static char *kwlist[] = {"m", "htk", NULL};
  if (!PyArg_ParseTupleAndKeywords(args, kwds, AUBIO_NPY_SMPL_CHR "|p", kwlist,
                                   &v, &htk)) {
    return NULL;
  }
  out = htk ? aubio_meltohz_htk(v) : aubio_meltohz(v);
  // a warning turned into an exception
  if (PyErr_Occurred()) {
    return NULL;
  }
  return PyFloat_FromDouble(out);
}

PyObject *Py_aubio_hztomel_htk(PyObject *Py_UNUSED(self), PyObject *args) {
  smpl_t v, out;
  if (!PyArg_ParseTuple(args, AUBIO_NPY_SMPL_CHR, &v)) {
    return NULL;
  }
  out = aubio_hztomel_htk(v);
  if (PyErr_Occurred()) {
    return NULL;
  }
  return PyFloat_FromDouble(out);
}

PyObject *Py_aubio_meltohz_htk(PyObject *Py_UNUSED(self), PyObject *args) {
  smpl_t v, out;
  if (!PyArg_ParseTuple(args, AUBIO_NPY_SMPL_CHR, &v)) {
    return NULL;
  }
  out = aubio_meltohz_htk(v);
  if (PyErr_Occurred()) {
    return NULL;
  }
  return PyFloat_FromDouble(out);
}
