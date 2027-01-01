# cython: language_level=3, freethreading_compatible=True, auto_pickle=False, binding=False, always_allow_keywords=False, embedsignature=True, embedsignature.format=clinic, autotestdict=False
"""Python module for the aubio library"""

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
from libc.math cimport isfinite
from libc.stdlib cimport calloc, free, malloc
from libc.string cimport memcmp, memcpy, strcspn, strlen

cdef extern from *:
    """
    /* meson.build tells Cython that this module is "aubio": so its classes are
     * aubio.onset and so on in every error, as people know them. Python looks for
     * the function of _aubio. Import it as aubio._aubio only: without the package,
     * Cython would put this module in its place in sys.modules. */
    PyMODINIT_FUNC PyInit_aubio(void);
    PyMODINIT_FUNC PyInit__aubio(void);
    PyMODINIT_FUNC PyInit__aubio(void) { return PyInit_aubio(); }
    """


cdef extern from *:
    """
    /* meson.build gives AUBIO_VERSION without quotes: Windows would lose them */
    #define QUOTED(x) #x
    #define QUOTED_VALUE(x) QUOTED(x)
    """
    const char *VERSION "QUOTED_VALUE(AUBIO_VERSION)"


def _load_numpy():
    try:
        cnp._import_array()
        cnp._import_umath()
    except Exception as e:
        raise ImportError(f"numpy's C API didn't load: {e}") from None


_load_numpy()
del _load_numpy

include "libaubio.pxi"
include "messages.pxi"
include "convert.pxi"
include "shared.pxi"
include "cvec.pxi"
include "fft.pxi"
include "pvoc.pxi"
include "dct.pxi"
include "mfcc.pxi"
include "specdesc.pxi"
include "pcen.pxi"
include "chroma.pxi"
include "tss.pxi"
include "onset.pxi"
include "pitch.pxi"
include "notes.pxi"
include "tempo.pxi"
include "sections.pxi"
include "livebeat.pxi"
include "filterbank.pxi"
include "digital_filter.pxi"
include "drums.pxi"
include "notefinder.pxi"
include "functions.pxi"

float_type = SMPL_NAME.decode()
__version__ = VERSION.decode()
