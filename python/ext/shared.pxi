# What every class does, written once. onset.pxi shows how a class uses it.

cdef list constructor_arguments(
        tuple args, dict kwargs, str called, tuple names, tuple defaults):
    """The arguments of a constructor, each converted to the type of its default: an int,
    or a str, which gives bytes. 0 stands for the default of a number, and a negative one
    is refused."""
    cdef Py_ssize_t i, negative = -1
    cdef int number
    cdef list values = []
    if kwargs or len(args) > len(names):
        check_names(args, kwargs, called, names)
    for i, default in enumerate(defaults):
        x = default
        if i < len(args):
            x = args[i]
        elif kwargs:
            x = kwargs.get(names[i], default)
        if isinstance(default, str):
            values.append(as_text(x, called, names[i]))
            continue
        number = as_int(x, called, names[i])
        if number < 0 and negative < 0:
            negative = i
        values.append(number if number else default)
    # only now: a wrong type is told before a wrong value
    if negative >= 0:
        not_negative(values[negative], called, names[negative])
    return values


cdef uint_t only_size(
        tuple args, dict kwargs, str called, str name, uint_t default) except? 0:
    """constructor_arguments() for a class that takes one number: faster, as each fft
    and pvoc makes a cvec too."""
    if len(args) == 1 and not kwargs:
        return as_count(args[0], called, name) or default
    return constructor_arguments(args, kwargs, called, (name,), (default,))[0]


cdef int check_names(tuple args, dict kwargs, str called, tuple names) except -1:
    """Cython's own errors would say __cinit__()."""
    cdef Py_ssize_t count = len(args) + len(kwargs)
    if count > len(names):
        raise TypeError(f"{called} takes at most {len(names)}"
                        f" argument{'s' if len(names) > 1 else ''} ({count} given)")
    for name in kwargs:
        if name not in names:
            raise TypeError(f"{called} got an unexpected keyword argument '{name}'")
        if name in names[:len(args)]:
            raise TypeError(f"{called} got multiple values for argument '{name}'")
    return 0


cdef inline int only_init(bint *ran, str name) except -1:
    """What __init__ does: nothing when Python calls it after __cinit__, which has made
    the object. The object stays the same from then on, so no other call can work."""
    if ran[0]:
        raise RuntimeError(f"an aubio.{name} can't be set up again: make a new one")
    ran[0] = True
    return 0


cdef inline object only_argument(tuple args, dict kwargs, str name, str argument):
    """The argument of a call of an object. Cython's own errors would say __call__()."""
    if kwargs:
        raise TypeError(f"calling an aubio.{name} object takes no keyword arguments,"
                        f" got '{next(iter(kwargs))}'")
    if len(args) != 1:
        raise TypeError(f"calling an aubio.{name} object takes one argument, {argument}"
                        f" ({len(args)} given)")
    return args[0]


cdef cnp.ndarray input_samples(
        tuple args, dict kwargs, str name, uint_t size, fvec_t *vec):
    """readable() for the argument of a call of an object that takes this many
    samples: keep what this returns until aubio is done."""
    cdef cnp.ndarray a
    x = only_argument(args, kwargs, name, "input")
    if not is_vector(x):
        wrong_vector(x, f"input of {name}")
    a = readable(<cnp.ndarray>x, vec)
    # after the copy, during which others can resize x. Not vec.length, which wraps
    # around for a huge array
    if cnp.PyArray_SIZE(a) != <cnp.npy_intp>size:
        raise ValueError(f"input size of {name} should be {size},"
                         f" not {cnp.PyArray_SIZE(a)}")
    return a
