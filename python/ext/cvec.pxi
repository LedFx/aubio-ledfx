@cython.final
@cython.no_gc
cdef class cvec:
    """cvec(length=1024)\n--\n
    A container holding spectral data.

    Create one `cvec` to store the spectral information of a window
    of `length` points. The data will be stored in two vectors,
    :attr:`phas` and :attr:`norm`, each of shape (:attr:`length`,),
    where the attribute `length` is half the window's, plus one.

    Parameters
    ----------
    length : int
       Size of the window, in samples.

    Examples
    --------
    >>> c = aubio.cvec(1024)
    >>> c
    aubio cvec of 513 elements
    >>> c.length
    513
    >>> c.norm.dtype, c.phas.dtype
    (dtype('float32'), dtype('float32'))
    >>> c.norm.shape, c.phas.shape
    ((513,), (513,))

    See Also
    --------
    fvec, fft, pvoc
    """
    # norm and phas. Callers can resize or retype them in place, or put others in their
    # place: get them with input_cvec() or output_cvec(). Together, so that a call takes
    # both without allocating anything.
    cdef tuple _parts
    cdef uint_t _length
    cdef bint _init_ran

    def __cinit__(self, *args, **kwargs):
        self._length = only_size(args, kwargs, "cvec()", "length", 1024) // 2 + 1
        self._parts = (new_vector(self._length), new_vector(self._length))

    def __init__(self, *args, **kwargs):
        only_init(&self._init_ran, "cvec")

    def __repr__(self):
        return f"aubio cvec of {self._length} elements"

    @property
    def length(self):
        """int: Length of `norm` and `phas` vectors."""
        return self._length

    @property
    def norm(self):
        """numpy.ndarray: Vector of shape `(length,)` containing the magnitude."""
        with cython.critical_section(self):
            return self._parts[0]

    @norm.setter
    def norm(self, value):
        set_part(self, 0, new_part(self, value, "cvec.norm"))

    @norm.deleter
    def norm(self):
        raise ValueError("cvec.norm can't be deleted")

    @property
    def phas(self):
        """numpy.ndarray: Vector of shape `(length,)` containing the phase."""
        with cython.critical_section(self):
            return self._parts[1]

    @phas.setter
    def phas(self, value):
        set_part(self, 1, new_part(self, value, "cvec.phas"))

    @phas.deleter
    def phas(self):
        raise ValueError("cvec.phas can't be deleted")


cdef cnp.ndarray new_part(cvec self, x, str what):
    """x, for a cvec to keep: aubio reads and writes it for as long as it does. A copy
    if aubio couldn't: strided, unaligned, with swapped bytes or read-only."""
    cdef cnp.ndarray a = a_vector(x, what)
    if cnp.PyArray_SIZE(a) != <cnp.npy_intp>self._length:
        raise ValueError(f"{what} must have length {self._length},"
                         f" not {cnp.PyArray_SIZE(a)}")
    return cnp.PyArray_FROMANY(
        a, SMPL_TYPE, 1, 1, cnp.NPY_ARRAY_CARRAY | cnp.NPY_ARRAY_NOTSWAPPED)


cdef int set_part(cvec self, Py_ssize_t which, cnp.ndarray array) except -1:
    """Replace norm (0) or phas (1). The old array is released after the critical
    section, as that can run Python code."""
    cdef tuple old = None, new
    with cython.critical_section(self):
        # making a tuple can run Python code too, which can replace the other one
        while old is not self._parts:
            old = self._parts
            new = (old[0], array) if which else (array, old[1])
        self._parts = new
    return 0


cdef int check_part(
        cnp.ndarray a, str name, uint_t length, str what, bint to_write) except -1:
    """Whether aubio can read or write `length` values in the norm or phas of a cvec."""
    cdef cnp.npy_intp size = cnp.PyArray_SIZE(a)
    if cnp.PyArray_TYPE(a) != SMPL_TYPE:
        raise ValueError(f"{what} was changed: its {name} is of {a.dtype},"
                         f" but should be of {SMPL_NAME.decode()}")
    if size < <cnp.npy_intp>length or to_write and size != <cnp.npy_intp>length:
        raise ValueError(f"{what} was resized: its {name} has length {size},"
                         f" but should have length {length}")
    if to_write and not is_writable(a):
        not_writable(a, f"{name} of {what}")
    return 0


cdef tuple cvec_arrays(cvec c, str what, bint to_write, cvec_t *out):
    """The norm and phas of c, which out points into. Another thread can replace them
    at any time: keep what this returns until aubio is done.

    This takes the lock of c, and waiting for it lets other threads into the critical
    section that the caller is in. It allocates nothing: on Python 3.11 that can run
    Python code, which could resize an array that the caller has a pointer into."""
    cdef tuple arrays
    with cython.critical_section(c):
        arrays = c._parts
    cdef cnp.ndarray norm = <cnp.ndarray>arrays[0], phas = <cnp.ndarray>arrays[1]
    check_part(norm, "norm", c._length, what, to_write)
    check_part(phas, "phas", c._length, what, to_write)
    out.length = c._length
    out.norm = <smpl_t *>cnp.PyArray_DATA(norm)
    out.phas = <smpl_t *>cnp.PyArray_DATA(phas)
    return arrays


cdef tuple input_cvec(x, str what, uint_t length, cvec_t *out):
    """cvec_arrays() of an argument, which `what` names."""
    if not isinstance(x, cvec):
        raise ValueError(f"{what} must be an aubio.cvec, not {type_name(x)}")
    if (<cvec>x)._length != length:
        raise ValueError(f"{what} must have length {length}, not {(<cvec>x)._length}")
    return cvec_arrays(<cvec>x, what, False, out)


cdef tuple output_cvec(cvec c, cvec_t *out):
    """cvec_arrays() of a cvec that an object keeps for its results, for aubio to write
    into. Callers have it too, and can have changed its arrays."""
    return cvec_arrays(c, "output cvec", True, out)


# For the classes that are still in C (aubio-types.h). These two go with the last of
# them.

cdef public object new_py_cvec(uint_t length):
    return cvec.__new__(cvec, length)


cdef public int PyAubio_PyCvecToCCvec(
        object x, cvec_t *out, PyAubio_CvecArrays *arrays) except 0:
    arrays.norm = NULL
    arrays.phas = NULL
    if not isinstance(x, cvec):
        raise ValueError("input array should be aubio.cvec")
    norm, phas = cvec_arrays(<cvec>x, "cvec", False, out)
    Py_INCREF(norm)
    Py_INCREF(phas)
    arrays.norm = <PyObject *>norm
    arrays.phas = <PyObject *>phas
    return 1
