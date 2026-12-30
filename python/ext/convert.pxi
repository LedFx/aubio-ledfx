# Arguments and arrays. An error names a number or a text by `called` and `name`, as in
# "onset() argument 'buf_size'", and an array by `what`, as in "input of onset".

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
    unsigned int UINT_MAX

cdef extern from "Python.h":
    double PyFloat_AsDouble(object) except? -1
    long long PyLong_AsLongLongAndOverflow(object, int *overflow) except? -1
    const char *PyUnicode_AsUTF8AndSize(object, Py_ssize_t *) except NULL


cdef str type_name(x):
    """as in "not float", "not numpy.float32" or "not None\""""
    if x is None:
        return "None"
    module = getattr(type(x), "__module__", None)
    if not isinstance(module, str) or module == "builtins":
        return type(x).__name__
    return f"{module}.{type(x).__name__}"


cdef str argument_of(str called, str name):
    return f"{called} argument '{name}'"


cdef int wrong_type(
        error, x, str called, str name, str wanted, tuple methods) except -1:
    """Say which argument is wrong. If x has one of the methods, that raised the error:
    it stays as the cause."""
    if type(error) is not TypeError:
        raise error
    if not any([hasattr(type(x), method) for method in methods]):
        error = None
    raise TypeError(f"{argument_of(called, name)} must be {wanted},"
                    f" not {type_name(x)}") from error


cdef inline int as_int(x, str called, str name) except? -1:
    """x as PyArg_Parse's "i" takes it. Cython's own conversion to int would cut a
    float."""
    cdef int overflow = 0
    cdef long long value = 0
    try:
        value = PyLong_AsLongLongAndOverflow(x, &overflow)
    except TypeError as error:
        wrong_type(error, x, called, name, "an integer", ("__index__",))
    if overflow or not INT_MIN <= value <= INT_MAX:
        out_of_range(value, overflow, argument_of(called, name))
    return <int>value


cdef int out_of_range(long long value, int overflow, str what) except -1:
    if overflow > 0 or value > INT_MAX:
        given = "a much larger number" if overflow else value
        raise OverflowError(f"{what} must be at most {INT_MAX}, got {given}")
    given = "a much smaller number" if overflow else value
    raise OverflowError(f"{what} must be at least {INT_MIN}, got {given}")


cdef inline double as_double(x, str called, str name) except? -1:
    cdef double value = 0
    try:
        value = PyFloat_AsDouble(x)
    except TypeError as error:
        wrong_type(
            error, x, called, name, "a real number", ("__float__", "__index__"))
    except OverflowError:
        if type(x) is not int:
            raise  # that of its own __float__
        raise OverflowError(f"{argument_of(called, name)} is out of the range of a float"
                            ) from None
    return value


cdef inline double as_float(x, str called, str name) except? -1:
    """as_double() for what aubio takes as a smpl_t."""
    cdef double value = as_double(x, called, name)
    # aubio would get infinity, and say so
    if isfinite(value) and not isfinite(<smpl_t>value):
        raise ValueError(f"{argument_of(called, name)} is out of the range of"
                         f" {SMPL_NAME.decode()}, got {value}")
    return value


cdef inline uint_t as_count(x, str called, str name) except? 0:
    """A number that can't be negative: of samples, or 0 and 1 for off and on."""
    return not_negative(as_int(x, called, name), called, name)


cdef inline uint_t not_negative(int value, str called, str name) except? 0:
    if value < 0:
        raise ValueError(f"{argument_of(called, name)} must not be negative, got {value}")
    return <uint_t>value


cdef uint_t as_length(x, str called, str name) except 0:
    """as_count() for how many values to give"""
    cdef uint_t length = as_count(x, called, name)
    if length == 0:
        raise ValueError(f"{argument_of(called, name)} must be at least 1, got 0")
    return length


cdef bytes as_text(x, str called, str name):
    """x as PyArg_Parse's "s" takes it: only a str, without null characters."""
    cdef Py_ssize_t length
    cdef const char *text
    if not isinstance(x, str):
        raise TypeError(f"{argument_of(called, name)} must be a str,"
                        f" not {type_name(x)}")
    try:
        text = PyUnicode_AsUTF8AndSize(x, &length)
    except UnicodeEncodeError as error:
        error.reason += f" in {argument_of(called, name)}"
        raise
    if strlen(text) != <size_t>length:
        raise ValueError(f"{argument_of(called, name)} must not contain a null"
                         " character")
    return text[:length]


cdef inline cnp.ndarray new_vector(cnp.npy_intp n):
    """n zeros"""
    return cnp.PyArray_ZEROS(1, &n, SMPL_TYPE, 0)


cdef inline cnp.ndarray new_matrix(cnp.npy_intp height, cnp.npy_intp length):
    """height rows of length zeros"""
    cdef cnp.npy_intp shape[2]
    shape[0], shape[1] = height, length
    return cnp.PyArray_ZEROS(2, shape, SMPL_TYPE, 0)


cdef inline bint is_array(x, int dimensions) noexcept:
    """Whether x is an array of smpl_t with so many dimensions, and some values."""
    if not cnp.PyArray_Check(x):
        return False
    a = <cnp.ndarray>x
    return (cnp.PyArray_NDIM(a) == dimensions and cnp.PyArray_TYPE(a) == SMPL_TYPE
            and cnp.PyArray_SIZE(a) > 0)


cdef int wrong_array(x, str what, int dimensions) except -1:
    """Say why x is none."""
    if not cnp.PyArray_Check(x):
        raise ValueError(f"{what} must be a numpy array of {SMPL_NAME.decode()},"
                         f" not {type_name(x)}")
    a = <cnp.ndarray>x
    if cnp.PyArray_NDIM(a) != dimensions:
        wanted = "one dimension" if dimensions == 1 else "two dimensions"
        raise ValueError(f"{what} must have {wanted}, not {cnp.PyArray_NDIM(a)}")
    if cnp.PyArray_TYPE(a) != SMPL_TYPE:
        raise ValueError(f"{what} must be a numpy array of {SMPL_NAME.decode()},"
                         f" not of {a.dtype}")
    raise ValueError(f"{what} must not be empty")


cdef inline cnp.ndarray an_array(x, str what, int dimensions):
    if not is_array(x, dimensions):
        wrong_array(x, what, dimensions)
    return <cnp.ndarray>x


cdef inline int check_length(cnp.ndarray a, str what, uint_t length) except -1:
    # not vec.length, which wraps around for a huge array
    cdef cnp.npy_intp size = cnp.PyArray_SIZE(a)
    if size != <cnp.npy_intp>length:
        raise ValueError(f"{what} must have length {length}, not {size}")
    return 0


cdef cnp.ndarray readable(cnp.ndarray a):
    """a, which an_array() has checked, or a copy if aubio can't read it as it lies in
    memory: strided, unaligned or with swapped bytes. Take the pointers from what this
    returns, and keep it until aubio is done. A copy lets other threads in, also into a
    critical section."""
    if not (cnp.PyArray_ISCARRAY_RO(a) and cnp.PyArray_ISNOTSWAPPED(a)):
        a = copy_as(SMPL_TYPE, a)
    return a


cdef cnp.ndarray copy_as(int type, cnp.ndarray a):
    """A copy with values of this type, one after the other."""
    cdef cnp.ndarray copy = cnp.PyArray_EMPTY(
        cnp.PyArray_NDIM(a), cnp.PyArray_DIMS(a), type, 0)
    cnp.PyArray_CopyInto(copy, a)
    return copy


cdef inline void point_at(cnp.ndarray a, fvec_t *vec) noexcept:
    vec.length = <uint_t>cnp.PyArray_SIZE(a)
    vec.data = <smpl_t *>cnp.PyArray_DATA(a)


cdef cnp.ndarray input_vector(x, str what, uint_t length, fvec_t *vec):
    """readable() for an argument of this length: keep what this returns until aubio is
    done."""
    cdef cnp.ndarray a = readable(an_array(x, what, 1))
    # after the copy, during which others can resize x
    check_length(a, what, length)
    point_at(a, vec)
    return a


cdef inline int check_any_length(cnp.ndarray a, str what) except -1:
    """aubio counts in 32 bits."""
    if <unsigned long long>cnp.PyArray_SIZE(a) > UINT_MAX:
        raise ValueError(f"{what} must have length {UINT_MAX} or less,"
                         f" not {cnp.PyArray_SIZE(a)}")
    return 0


cdef cnp.ndarray input_of_any_length(x, str what):
    """readable() for an argument whose length is up to the caller. Then point_at() what
    this returns."""
    cdef cnp.ndarray a = readable(an_array(x, what, 1))
    check_any_length(a, what)
    return a


cdef cnp.ndarray input_matrix(x, str what, fmat_t *mat):
    """input_vector() for a matrix. The caller owns mat: its height and length are those
    that x has to have, and its data has room for the pointers to so many rows. They are
    filled in here, after the copy, during which another thread can use mat too."""
    cdef uint_t i
    cdef cnp.ndarray a = readable(an_array(x, what, 2))
    cdef cnp.npy_intp height = cnp.PyArray_DIM(a, 0), length = cnp.PyArray_DIM(a, 1)
    if height != <cnp.npy_intp>mat.height or length != <cnp.npy_intp>mat.length:
        raise ValueError(f"{what} must have shape ({mat.height}, {mat.length}),"
                         f" not ({height}, {length})")
    for i in range(mat.height):
        mat.data[i] = <smpl_t *>cnp.PyArray_GETPTR1(a, i)
    return a


cdef object as_numbers(x, str called, str name):
    """as_double() that takes an array of any shape too, and gives a copy of it as doubles.
    An array with 0 dimensions is a number."""
    cdef cnp.ndarray a
    if not cnp.PyArray_Check(x) or cnp.PyArray_NDIM(<cnp.ndarray>x) == 0:
        return as_double(x, called, name)
    a = x
    if not (cnp.PyArray_ISFLOAT(a) or cnp.PyArray_ISINTEGER(a) or cnp.PyArray_ISBOOL(a)):
        raise TypeError(f"{argument_of(called, name)} must be a real number or an array"
                        f" of them, not of {a.dtype}")
    return copy_as(cnp.NPY_DOUBLE, a)


cdef inline bint is_writable(cnp.ndarray a) noexcept:
    """Whether aubio can write into a as it lies in memory."""
    return cnp.PyArray_ISCARRAY(a) and cnp.PyArray_ISNOTSWAPPED(a)


cdef int not_writable(cnp.ndarray a, str what) except -1:
    """Say why aubio can't."""
    if not cnp.PyArray_ISWRITEABLE(a):
        raise ValueError(f"{what} is read-only, but aubio writes its result into it")
    raise ValueError(f"{what} must be C-contiguous, aligned and in native byte order,"
                     " as aubio writes its result into it")


cdef cnp.ndarray writable_vector(x, str what, fvec_t *vec):
    """x, for aubio to write into: never a copy. Runs no Python code, unless it
    raises."""
    cdef cnp.ndarray a = an_array(x, what, 1)
    if not is_writable(a):
        not_writable(a, what)
    point_at(a, vec)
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
