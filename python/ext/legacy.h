/* What the C code that isn't written in Cython yet gives to _aubio.pyx. It goes
 * when the last of that code does. */
#ifndef PYAUBIO_LEGACY_H
#define PYAUBIO_LEGACY_H

#include <Python.h>

/* adds the classes and functions still in C. -1 with an exception set. */
int PyAubio_AddLegacy(PyObject *module);

/* what aubio logs during a call from that code */
void PyAubio_LegacyLog(int level, const char *message, void *data);

#endif /* PYAUBIO_LEGACY_H */
