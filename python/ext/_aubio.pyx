# cython: language_level=3, freethreading_compatible=True, auto_pickle=False, binding=False, embedsignature=True, embedsignature.format=clinic, autotestdict=False
"""Python module for the aubio library"""

import sys

cimport cython

# GCC before version 10 refuses &(*(PyTypeObject *)p), as numpy's headers write
# their types, while Python's stable ABI leaves that struct incomplete. This has
# to come before those headers. Nothing uses what is in the struct.
cdef extern from *:
    """
    #if defined(Py_LIMITED_API) && defined(__GNUC__) && !defined(__clang__) &&     \
        __GNUC__ < 10
    struct _typeobject {
      char not_known;
    };
    #endif
    """

cimport numpy as cnp
from libc.stdlib cimport free, malloc
from libc.string cimport memcpy, strcspn, strlen


def _load_numpy():
    try:
        cnp._import_array()
    except Exception as e:
        raise ImportError(f"numpy's C API didn't load: {e}") from None


_load_numpy()
del _load_numpy

include "libaubio.pxi"
include "messages.pxi"
include "convert.pxi"
include "onset.pxi"

PyAubio_AddLegacy(sys.modules[__name__])
del sys
