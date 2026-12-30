#define PY_AUBIO_MODULE_MAIN
#include "aubio-types.h"
#include "legacy.h"
#include "py-musicutils.h"

// this dummy macro is used to convince windows that a string passed as -D flag
// is just that, a string, and not a double.
#define REDEFINESTRING(x) #x
#define DEFINEDSTRING(x) REDEFINESTRING(x)

static char Py_alpha_norm_doc[] =
    ""
    "alpha_norm(vec, alpha)\n"
    "\n"
    "Compute `alpha` normalization factor of vector `vec`.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "vec : fvec\n"
    "   input vector\n"
    "alpha : float\n"
    "   norm factor\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "   p-norm of the input vector, where `p=alpha`\n"
    "\n"
    "Example\n"
    "-------\n"
    "\n"
    ">>> a = aubio.fvec(np.arange(10)); alpha = 2\n"
    ">>> round(aubio.alpha_norm(a, alpha), 4)\n"
    "5.3385\n"
    ">>> round(float((sum(a**alpha) / len(a))**(1. / alpha)), 4)\n"
    "5.3385\n"
    "\n"
    "Note\n"
    "----\n"
    "Computed as:\n"
    "\n"
    ".. math::\n"
    "  l_{\\alpha} = \n"
    "       \\|\\frac{\\sum_{n=0}^{N-1}{{x_n}^{\\alpha}}}{N}\\|^{1/\\alpha}\n"
    "";

static char Py_bintomidi_doc[] =
    ""
    "bintomidi(fftbin, samplerate, fftsize)\n"
    "\n"
    "Convert FFT bin to frequency in midi note, given the sampling rate\n"
    "and the size of the FFT.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "fftbin : float\n"
    "   input frequency bin\n"
    "samplerate : float\n"
    "   sampling rate of the signal\n"
    "fftsize : float\n"
    "   size of the FFT\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "   Frequency converted to midi note.\n"
    "\n"
    "Example\n"
    "-------\n"
    "\n"
    ">>> aubio.bintomidi(10, 44100, 1024)\n"
    "68.62871551513672\n"
    "";

static char Py_miditobin_doc[] =
    ""
    "miditobin(midi, samplerate, fftsize)\n"
    "\n"
    "Convert frequency in midi note to FFT bin, given the sampling rate\n"
    "and the size of the FFT.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "midi : float\n"
    "   input frequency, in midi note\n"
    "samplerate : float\n"
    "   sampling rate of the signal\n"
    "fftsize : float\n"
    "   size of the FFT\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "   Frequency converted to FFT bin.\n"
    "\n"
    "Examples\n"
    "--------\n"
    "\n"
    ">>> aubio.miditobin(69, 44100, 1024)\n"
    "10.216779708862305\n"
    ">>> aubio.miditobin(75.08, 32000, 512)\n"
    "10.002175331115723\n"
    "";

static char Py_bintofreq_doc[] =
    ""
    "bintofreq(fftbin, samplerate, fftsize)\n"
    "\n"
    "Convert FFT bin to frequency in Hz, given the sampling rate\n"
    "and the size of the FFT.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "fftbin : float\n"
    "   input frequency bin\n"
    "samplerate : float\n"
    "   sampling rate of the signal\n"
    "fftsize : float\n"
    "   size of the FFT\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "   Frequency converted to Hz.\n"
    "\n"
    "Example\n"
    "-------\n"
    "\n"
    ">>> aubio.bintofreq(10, 44100, 1024)\n"
    "430.6640625\n"
    "";

static char Py_freqtobin_doc[] =
    ""
    "freqtobin(freq, samplerate, fftsize)\n"
    "\n"
    "Convert frequency in Hz to FFT bin, given the sampling rate\n"
    "and the size of the FFT.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "freq : float\n"
    "   input frequency, in Hz\n"
    "samplerate : float\n"
    "   sampling rate of the signal\n"
    "fftsize : float\n"
    "   size of the FFT\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "   Frequency converted to FFT bin.\n"
    "\n"
    "Examples\n"
    "--------\n"
    "\n"
    ">>> aubio.freqtobin(440, 44100, 1024)\n"
    "10.216779708862305\n"
    "";

static char Py_zero_crossing_rate_doc[] =
    ""
    "zero_crossing_rate(vec)\n"
    "\n"
    "Compute zero-crossing rate of `vec`.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "vec : fvec\n"
    "   input vector\n"
    "\n"
    "Returns\n"
    "-------\n"
    "float\n"
    "   Zero-crossing rate.\n"
    "\n"
    "Example\n"
    "-------\n"
    "\n"
    ">>> a = np.linspace(-1., 1., 1000, dtype=aubio.float_type)\n"
    ">>> aubio.zero_crossing_rate(a), 1/1000\n"
    "(0.0010000000474974513, 0.001)\n"
    "";

static char Py_min_removal_doc[] =
    ""
    "min_removal(vec)\n"
    "\n"
    "Remove the minimum value of a vector to each of its element.\n"
    "\n"
    "Modifies the input vector in-place and returns a view of it.\n"
    "\n"
    "Parameters\n"
    "----------\n"
    "vec : fvec\n"
    "   input vector\n"
    "\n"
    "Returns\n"
    "-------\n"
    "fvec\n"
    "   modified input vector\n"
    "\n"
    "Example\n"
    "-------\n"
    "\n"
    ">>> aubio.min_removal(aubio.fvec(np.arange(1,4)))\n"
    "array([0., 1., 2.], dtype=" AUBIO_NPY_SMPL_STR ")\n"
    "";

void PyAubio_RaiseNumpyImportError(void) {
  PyObject *reason;
#if PY_VERSION_HEX >= 0x030C0000
  reason = PyErr_GetRaisedException();
#else
  PyObject *type, *traceback;
  PyErr_Fetch(&type, &reason, &traceback);
  Py_XDECREF(type);
  Py_XDECREF(traceback);
#endif
  if (reason == NULL) {
    PyErr_SetString(PyExc_ImportError, "numpy's C API didn't load");
    return;
  }
  PyErr_Format(PyExc_ImportError, "numpy's C API didn't load: %S", reason);
  Py_DECREF(reason);
}

static PyObject *Py_alpha_norm(PyObject *Py_UNUSED(self), PyObject *args) {
  PyObject *input;
  fvec_t vec;
  PyObject *owner;
  smpl_t alpha;
  PyObject *result;

  if (!PyArg_ParseTuple(args, "O" AUBIO_NPY_SMPL_CHR ":alpha_norm", &input,
                        &alpha)) {
    return NULL;
  }

  if (input == NULL) {
    return NULL;
  }

  if (!PyAubio_ArrayToCFvecIn(input, &vec, &owner)) {
    return NULL;
  }

  // compute the function
  result = PyFloat_FromDouble(fvec_alpha_norm(&vec, alpha));
  Py_DECREF(owner);
  if (result == NULL) {
    return NULL;
  }

  return result;
}

static PyObject *Py_bintomidi(PyObject *Py_UNUSED(self), PyObject *args) {
  smpl_t input, samplerate, fftsize;
  smpl_t output;

  if (!PyArg_ParseTuple(
          args, "" AUBIO_NPY_SMPL_CHR AUBIO_NPY_SMPL_CHR AUBIO_NPY_SMPL_CHR,
          &input, &samplerate, &fftsize)) {
    return NULL;
  }

  output = aubio_bintomidi(input, samplerate, fftsize);

  return (PyObject *)PyFloat_FromDouble(output);
}

static PyObject *Py_miditobin(PyObject *Py_UNUSED(self), PyObject *args) {
  smpl_t input, samplerate, fftsize;
  smpl_t output;

  if (!PyArg_ParseTuple(
          args, "" AUBIO_NPY_SMPL_CHR AUBIO_NPY_SMPL_CHR AUBIO_NPY_SMPL_CHR,
          &input, &samplerate, &fftsize)) {
    return NULL;
  }

  output = aubio_miditobin(input, samplerate, fftsize);

  return (PyObject *)PyFloat_FromDouble(output);
}

static PyObject *Py_bintofreq(PyObject *Py_UNUSED(self), PyObject *args) {
  smpl_t input, samplerate, fftsize;
  smpl_t output;

  if (!PyArg_ParseTuple(
          args, "" AUBIO_NPY_SMPL_CHR AUBIO_NPY_SMPL_CHR AUBIO_NPY_SMPL_CHR,
          &input, &samplerate, &fftsize)) {
    return NULL;
  }

  output = aubio_bintofreq(input, samplerate, fftsize);

  return (PyObject *)PyFloat_FromDouble(output);
}

static PyObject *Py_freqtobin(PyObject *Py_UNUSED(self), PyObject *args) {
  smpl_t input, samplerate, fftsize;
  smpl_t output;

  if (!PyArg_ParseTuple(
          args, "" AUBIO_NPY_SMPL_CHR AUBIO_NPY_SMPL_CHR AUBIO_NPY_SMPL_CHR,
          &input, &samplerate, &fftsize)) {
    return NULL;
  }

  output = aubio_freqtobin(input, samplerate, fftsize);

  return (PyObject *)PyFloat_FromDouble(output);
}

static PyObject *Py_zero_crossing_rate(PyObject *Py_UNUSED(self),
                                       PyObject *args) {
  PyObject *input;
  fvec_t vec;
  PyObject *owner;
  PyObject *result;

  if (!PyArg_ParseTuple(args, "O:zero_crossing_rate", &input)) {
    return NULL;
  }

  if (input == NULL) {
    return NULL;
  }

  if (!PyAubio_ArrayToCFvecIn(input, &vec, &owner)) {
    return NULL;
  }

  // compute the function
  result = PyFloat_FromDouble(aubio_zero_crossing_rate(&vec));
  Py_DECREF(owner);
  if (result == NULL) {
    return NULL;
  }

  return result;
}

static PyObject *Py_min_removal(PyObject *Py_UNUSED(self), PyObject *args) {
  PyObject *input;
  fvec_t vec;

  if (!PyArg_ParseTuple(args, "O:min_removal", &input)) {
    return NULL;
  }

  if (input == NULL) {
    return NULL;
  }

  if (!PyAubio_ArrayToCFvec(input, &vec)) {
    return NULL;
  }

  // compute the function
  fvec_min_removal(&vec);

  // since this function does not return, we could return None
  // Py_RETURN_NONE;
  // however it is convenient to return the modified vector
  // a view of the array, not of vec's data alone: it keeps the array alive
  return PyArray_View((PyArrayObject *)input, NULL, &PyArray_Type);
}

static PyMethodDef aubio_methods[] = {
    {"bintomidi", Py_bintomidi, METH_VARARGS, Py_bintomidi_doc},
    {"miditobin", Py_miditobin, METH_VARARGS, Py_miditobin_doc},
    {"bintofreq", Py_bintofreq, METH_VARARGS, Py_bintofreq_doc},
    {"freqtobin", Py_freqtobin, METH_VARARGS, Py_freqtobin_doc},
    {"alpha_norm", Py_alpha_norm, METH_VARARGS, Py_alpha_norm_doc},
    {"zero_crossing_rate", Py_zero_crossing_rate, METH_VARARGS,
     Py_zero_crossing_rate_doc},
    {"min_removal", Py_min_removal, METH_VARARGS, Py_min_removal_doc},
    {"level_lin", Py_aubio_level_lin, METH_VARARGS, Py_aubio_level_lin_doc},
    {"db_spl", Py_aubio_db_spl, METH_VARARGS, Py_aubio_db_spl_doc},
    {"silence_detection", Py_aubio_silence_detection, METH_VARARGS,
     Py_aubio_silence_detection_doc},
    {"level_detection", Py_aubio_level_detection, METH_VARARGS,
     Py_aubio_level_detection_doc},
    {"window", Py_aubio_window, METH_VARARGS, Py_aubio_window_doc},
    {"shift", Py_aubio_shift, METH_VARARGS, Py_aubio_shift_doc},
    {"ishift", Py_aubio_ishift, METH_VARARGS, Py_aubio_ishift_doc},
    {"hztomel", (PyCFunction)(void (*)(void))Py_aubio_hztomel,
     METH_VARARGS | METH_KEYWORDS, Py_aubio_hztomel_doc},
    {"meltohz", (PyCFunction)(void (*)(void))Py_aubio_meltohz,
     METH_VARARGS | METH_KEYWORDS, Py_aubio_meltohz_doc},
    {"hztomel_htk", Py_aubio_hztomel_htk, METH_VARARGS,
     Py_aubio_hztomel_htk_doc},
    {"meltohz_htk", Py_aubio_meltohz_htk, METH_VARARGS,
     Py_aubio_meltohz_htk_doc},
    {NULL, NULL, 0, NULL} /* Sentinel */
};

void PyAubio_LegacyLog(int level, const char *message, void *Py_UNUSED(data)) {
  // drop the trailing \n; message is const, so trim a copy of it
  // (512: the size of aubio_log's own buffer, so nothing is lost)
  char text[512];
  size_t len = strcspn(message, "\n");
  if (len >= sizeof(text)) {
    len = sizeof(text) - 1;
  }
  memcpy(text, message, len);
  text[len] = '\0';
  // warning or error
  if (level == AUBIO_LOG_ERR) {
    PyErr_Format(PyExc_RuntimeError, "%s", text);
  } else {
    // an earlier warning can be an exception by now: PyErr_WarnEx must not
    // run while one is pending, so the later warnings are dropped
    if (PyErr_Occurred() == NULL) {
      PyErr_WarnEx(PyExc_UserWarning, text, 1);
    }
  }
}

int PyAubio_AddLegacy(PyObject *module) {
  // for the C files, which don't share the table that Cython's code imports
  if (_import_array() < 0) {
    PyAubio_RaiseNumpyImportError();
    return -1;
  }

  if (PyModule_AddFunctions(module, aubio_methods) < 0 ||
      PyModule_AddStringConstant(module, "float_type", AUBIO_NPY_SMPL_STR) <
          0 ||
      PyModule_AddStringConstant(module, "__version__",
                                 DEFINEDSTRING(AUBIO_VERSION)) < 0) {
    return -1;
  }
  return add_ufuncs(module);
}
