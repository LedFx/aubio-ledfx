# Arguments and arrays. The texts of the errors are part of the API: snapshot.json
# holds them.

cdef extern from *:
    """
    #if HAVE_AUBIO_DOUBLE
    #define SMPL_TYPE NPY_DOUBLE
    #define SMPL_NAME "float64"
    #else
    #define SMPL_TYPE NPY_FLOAT
    #define SMPL_NAME "float32"
    #endif
    """
    enum:
        SMPL_TYPE
    const char *SMPL_NAME

cdef extern from "limits.h":
    enum:
        INT_MAX
        INT_MIN

cdef extern from "Python.h":
    long PyLong_AsLong(object) except? -1
    const char *PyUnicode_AsUTF8AndSize(object, Py_ssize_t *) except NULL


cdef inline int as_int(x) except? -1:
    """x as PyArg_Parse's "i" takes it. Cython's own conversion to int would cut a
    float."""
    cdef long value = PyLong_AsLong(x)
    if value > INT_MAX:
        raise OverflowError("signed integer is greater than maximum")
    if value < INT_MIN:
        raise OverflowError("signed integer is less than minimum")
    return <int>value


cdef inline uint_t or_default(int value, uint_t default, str refusal) except? 0:
    """A size: 0 stands for the default, and a negative one is refused."""
    if value < 0:
        raise ValueError(refusal)
    return <uint_t>value if value else default


cdef inline uint_t not_negative(int value, str refusal) except? 0:
    if value < 0:
        raise ValueError(refusal)
    return <uint_t>value


cdef bytes as_text(x):
    """x as PyArg_Parse's "s" takes it: only a str, without null characters."""
    cdef Py_ssize_t length
    cdef const char *text
    if not isinstance(x, str):
        given = "None" if x is None else type(x).__name__
        raise TypeError(f"argument must be str, not {given}")
    text = PyUnicode_AsUTF8AndSize(x, &length)
    if strlen(text) != <size_t>length:
        raise ValueError("embedded null character")
    return text[:length]


cdef inline cnp.ndarray new_vector(cnp.npy_intp n):
    """n zeros"""
    return cnp.PyArray_ZEROS(1, &n, SMPL_TYPE, 0)


cdef cnp.ndarray a_vector(x):
    """x, if it is an array of smpl_t with one dimension and some values."""
    cdef cnp.ndarray a
    if not cnp.PyArray_Check(x):
        if isinstance(x, list):
            raise ValueError("does not convert from list yet")
        raise ValueError("can only accept vector of float as input")
    a = <cnp.ndarray>x
    if cnp.PyArray_NDIM(a) == 0:
        raise ValueError("input array is a scalar")
    if cnp.PyArray_NDIM(a) > 1:
        raise ValueError("input array has more than one dimensions")
    if cnp.PyArray_TYPE(a) != SMPL_TYPE:
        if cnp.PyArray_ISFLOAT(a):
            raise ValueError(f"input array should be {SMPL_NAME.decode()}")
        raise ValueError("input array should be float")
    if cnp.PyArray_SIZE(a) <= 0:
        raise ValueError("input array size should be greater than 0")
    return a


cdef cnp.ndarray input_vector(x, fvec_t *vec):
    """x, or a copy if aubio can't read it as it lies in memory: strided,
    unaligned or with swapped bytes. vec points into what this returns: keep it
    until aubio is done. A copy can run Python code."""
    cdef cnp.ndarray a = a_vector(x)
    if not (cnp.PyArray_ISCARRAY_RO(a) and cnp.PyArray_ISNOTSWAPPED(a)):
        a = cnp.PyArray_FROMANY(
            a, SMPL_TYPE, 1, 1, cnp.NPY_ARRAY_IN_ARRAY | cnp.NPY_ARRAY_NOTSWAPPED)
    vec.length = <uint_t>cnp.PyArray_SIZE(a)
    vec.data = <smpl_t *>cnp.PyArray_DATA(a)
    return a


cdef cnp.ndarray writable_vector(x, fvec_t *vec):
    """x, for aubio to write into: never a copy. Runs no Python code, unless it
    raises."""
    cdef cnp.ndarray a = a_vector(x)
    if not (cnp.PyArray_ISCARRAY(a) and cnp.PyArray_ISNOTSWAPPED(a)):
        if not cnp.PyArray_ISWRITEABLE(a):
            raise ValueError("array is read-only, but aubio writes its result"
                             " into it (pass a writeable copy)")
        raise ValueError("array should be C-contiguous, aligned and in native byte"
                         " order, since aubio writes its result into it (use"
                         " numpy.ascontiguousarray)")
    vec.length = <uint_t>cnp.PyArray_SIZE(a)
    vec.data = <smpl_t *>cnp.PyArray_DATA(a)
    return a


cdef int output_vector(cnp.ndarray a, uint_t length, fvec_t *vec) except -1:
    """An array that an object keeps for its results. Callers have it too, and can
    have resized it. Runs no Python code, unless it raises."""
    writable_vector(a, vec)
    # not vec.length, which wraps around for a huge array
    if cnp.PyArray_SIZE(a) != <cnp.npy_intp>length:
        raise ValueError(f"output array was resized: it has length"
                         f" {cnp.PyArray_SIZE(a)}, but should have length {length}")
    return 0


cdef double output_value(cnp.ndarray a, cnp.npy_intp k) except? -1:
    """Value k of such an array, for the getters that name its values."""
    if (cnp.PyArray_NDIM(a) != 1 or cnp.PyArray_TYPE(a) != SMPL_TYPE
            or cnp.PyArray_DIM(a, 0) <= k):
        raise ValueError(
            "the output array was resized or retyped: its values are gone")
    return (<smpl_t *>cnp.PyArray_GETPTR1(a, k))[0]
