# Arguments and arrays. `what` names the argument as the caller knows it, to begin the
# text of an error: "onset() argument 'buf_size'" or "input of onset".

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
    int PyArg_ParseTupleAndKeywords(
        object args, object kwargs, const char *form, char **names, ...) except 0
    double PyFloat_AsDouble(object) except? -1
    long long PyLong_AsLongLongAndOverflow(object, int *overflow) except? -1
    const char *PyUnicode_AsUTF8AndSize(object, Py_ssize_t *) except NULL


cdef list arguments(tuple args, dict kwargs, const char *form, const char **names,
                    tuple defaults):
    """The arguments of a constructor. Cython's own errors would say __cinit__().
    form has an O for each name, then ":" and the class."""
    cdef PyObject *given[4]
    cdef Py_ssize_t i
    assert len(defaults) <= 4
    for i in range(4):
        given[i] = NULL
    PyArg_ParseTupleAndKeywords(
        args, kwargs, form, <char **>names, &given[0], &given[1], &given[2], &given[3])
    return [
        default if given[i] is NULL else <object>given[i]
        for i, default in enumerate(defaults)]


cdef str type_name(x):
    """as in "not float", "not numpy.float32" or "not None\""""
    if x is None:
        return "None"
    module = getattr(type(x), "__module__", None)
    if not isinstance(module, str) or module == "builtins":
        return type(x).__name__
    return f"{module}.{type(x).__name__}"


cdef int wrong_type(error, x, str what, str wanted, tuple methods) except -1:
    """Say which argument is wrong. If x has one of the methods, that raised the error:
    it stays as the cause."""
    if type(error) is not TypeError:
        raise error
    if not any([hasattr(type(x), method) for method in methods]):
        error = None
    raise TypeError(f"{what} must be {wanted}, not {type_name(x)}") from error


cdef inline int as_int(x, str what) except? -1:
    """x as PyArg_Parse's "i" takes it. Cython's own conversion to int would cut a
    float."""
    cdef int overflow = 0
    cdef long long value = 0
    try:
        value = PyLong_AsLongLongAndOverflow(x, &overflow)
    except TypeError as error:
        wrong_type(error, x, what, "an integer", ("__index__",))
    if overflow or not INT_MIN <= value <= INT_MAX:
        out_of_range(value, overflow, what)
    return <int>value


cdef int out_of_range(long long value, int overflow, str what) except -1:
    if overflow > 0 or value > INT_MAX:
        given = "a much larger number" if overflow else value
        raise OverflowError(f"{what} must be at most {INT_MAX}, got {given}")
    given = "a much smaller number" if overflow else value
    raise OverflowError(f"{what} must be at least {INT_MIN}, got {given}")


cdef inline double as_float(x, str what) except? -1:
    cdef double value = 0
    try:
        value = PyFloat_AsDouble(x)
    except TypeError as error:
        wrong_type(error, x, what, "a real number", ("__float__", "__index__"))
    except OverflowError:
        if type(x) is not int:
            raise  # that of its own __float__
        raise OverflowError(f"{what} is out of the range of a float") from None
    # aubio would get infinity, and say so
    if isfinite(value) and not isfinite(<smpl_t>value):
        raise ValueError(f"{what} is out of the range of {SMPL_NAME.decode()},"
                         f" got {value}")
    return value


cdef inline uint_t or_default(int value, uint_t default, str what) except? 0:
    """A size: 0 stands for the default, and a negative one is refused."""
    return not_negative(value, what) or default


cdef inline uint_t not_negative(int value, str what) except? 0:
    if value < 0:
        raise ValueError(f"{what} must not be negative, got {value}")
    return <uint_t>value


cdef bytes as_text(x, str what):
    """x as PyArg_Parse's "s" takes it: only a str, without null characters."""
    cdef Py_ssize_t length
    cdef const char *text
    if not isinstance(x, str):
        raise TypeError(f"{what} must be a str, not {type_name(x)}")
    try:
        text = PyUnicode_AsUTF8AndSize(x, &length)
    except UnicodeEncodeError as error:
        error.reason += f" in {what}"
        raise
    if strlen(text) != <size_t>length:
        raise ValueError(f"{what} must not contain a null character")
    return text[:length]


cdef inline object only_argument(tuple args, dict kwargs, str called, str name):
    """The argument of a call of an object. Cython's own errors say __call__()."""
    if kwargs:
        raise TypeError(f"{called} takes no keyword arguments, got '{next(iter(kwargs))}'")
    if len(args) != 1:
        raise TypeError(f"{called} takes one argument, {name} ({len(args)} given)")
    return args[0]


cdef inline cnp.ndarray new_vector(cnp.npy_intp n):
    """n zeros"""
    return cnp.PyArray_ZEROS(1, &n, SMPL_TYPE, 0)


cdef cnp.ndarray a_vector(x, str what):
    """x, if it is an array of smpl_t with one dimension and some values."""
    cdef cnp.ndarray a
    if not cnp.PyArray_Check(x):
        raise ValueError(f"{what} must be a numpy array of {SMPL_NAME.decode()},"
                         f" not {type_name(x)}")
    a = <cnp.ndarray>x
    if cnp.PyArray_NDIM(a) != 1:
        raise ValueError(f"{what} must have one dimension, not {cnp.PyArray_NDIM(a)}")
    if cnp.PyArray_TYPE(a) != SMPL_TYPE:
        raise ValueError(f"{what} must be a numpy array of {SMPL_NAME.decode()},"
                         f" not of {a.dtype}")
    if cnp.PyArray_SIZE(a) <= 0:
        raise ValueError(f"{what} must not be empty")
    return a


cdef cnp.ndarray input_vector(x, str what, fvec_t *vec):
    """x, or a copy if aubio can't read it as it lies in memory: strided,
    unaligned or with swapped bytes. vec points into what this returns: keep it
    until aubio is done. A copy lets other threads in, also into a critical section:
    read self.o and the output arrays after this."""
    cdef cnp.ndarray readable
    cdef cnp.ndarray a = a_vector(x, what)
    if not (cnp.PyArray_ISCARRAY_RO(a) and cnp.PyArray_ISNOTSWAPPED(a)):
        readable = cnp.PyArray_EMPTY(1, cnp.PyArray_DIMS(a), SMPL_TYPE, 0)
        cnp.PyArray_CopyInto(readable, a)
        a = readable
    vec.length = <uint_t>cnp.PyArray_SIZE(a)
    vec.data = <smpl_t *>cnp.PyArray_DATA(a)
    return a


cdef cnp.ndarray writable_vector(x, str what, fvec_t *vec):
    """x, for aubio to write into: never a copy. Runs no Python code, unless it
    raises."""
    cdef cnp.ndarray a = a_vector(x, what)
    if not (cnp.PyArray_ISCARRAY(a) and cnp.PyArray_ISNOTSWAPPED(a)):
        if not cnp.PyArray_ISWRITEABLE(a):
            raise ValueError(f"{what} is read-only, but aubio writes its result"
                             " into it (pass a writeable copy)")
        raise ValueError(f"{what} should be C-contiguous, aligned and in native byte"
                         " order, since aubio writes its result into it (use"
                         " numpy.ascontiguousarray)")
    vec.length = <uint_t>cnp.PyArray_SIZE(a)
    vec.data = <smpl_t *>cnp.PyArray_DATA(a)
    return a


cdef int output_vector(cnp.ndarray a, uint_t length, fvec_t *vec) except -1:
    """An array that an object keeps for its results. Callers have it too, and can
    have resized it. Runs no Python code, unless it raises."""
    # not vec.length, which wraps around for a huge array
    if cnp.PyArray_SIZE(a) != <cnp.npy_intp>length:
        raise ValueError(f"output array was resized: it has length"
                         f" {cnp.PyArray_SIZE(a)}, but should have length {length}")
    writable_vector(a, "output array", vec)
    return 0


cdef double output_value(cnp.ndarray a, cnp.npy_intp k) except? -1:
    """Value k of such an array, for the getters that name its values."""
    if (cnp.PyArray_NDIM(a) != 1 or cnp.PyArray_TYPE(a) != SMPL_TYPE
            or cnp.PyArray_DIM(a, 0) <= k):
        raise ValueError(
            "the output array was resized or retyped: its values are gone")
    return (<smpl_t *>cnp.PyArray_GETPTR1(a, k))[0]
