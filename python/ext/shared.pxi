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


cdef list method_and_sizes(tuple args, dict kwargs, str called):
    """constructor_arguments() of the classes that take samples and a method: onset,
    tempo, pitch and notes."""
    return constructor_arguments(
        args, kwargs, called, ("method", "buf_size", "hop_size", "samplerate"),
        ("default", 1024, 512, 44100))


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
    """The argument of a call of an object."""
    if kwargs or len(args) != 1:
        wrong_call(args, kwargs, name, f"one argument, {argument}")
    return args[0]


cdef int wrong_call(tuple args, dict kwargs, str name, str takes) except -1:
    """Cython's own errors would say __call__()."""
    if kwargs:
        raise TypeError(f"calling an aubio.{name} object takes no keyword arguments,"
                        f" got '{next(iter(kwargs))}'")
    raise TypeError(f"calling an aubio.{name} object takes {takes} ({len(args)} given)")


# The setters and calls of most classes. aubio's functions each take the object of
# their own class: Cython writes each function below for every type that calls it, so
# the C compiler checks that the types fit. A class passes itself, for its lock, and
# self.o.

ctypedef fused object_t:
    aubio_chroma_t
    aubio_dct_t
    aubio_drums_t
    aubio_fft_t
    aubio_filter_t
    aubio_filterbank_t
    aubio_mfcc_t
    aubio_notefinder_t
    aubio_notes_t
    aubio_onset_t
    aubio_pcen_t
    aubio_pitch_t
    aubio_pvoc_t
    aubio_sections_t
    aubio_specdesc_t
    aubio_tempo_t
    aubio_tss_t


cdef int set_count(
        self, object_t *o, uint_t (*setter)(object_t *, uint_t) noexcept nogil,
        x, str called, str name) except -1:
    """A setter that takes a number that can't be negative."""
    cdef uint_t err
    cdef uint_t value = as_count(x, called, name)
    with cython.critical_section(self):
        begin()
        err = setter(o, value)
    return refused(err, called)


cdef int set_float(
        self, object_t *o, uint_t (*setter)(object_t *, smpl_t) noexcept nogil,
        x, str called, str name) except -1:
    """A setter that takes a real number."""
    cdef uint_t err
    cdef smpl_t value = as_float(x, called, name)
    with cython.critical_section(self):
        begin()
        err = setter(o, value)
    return refused(err, called)


cdef int set_floats(
        self, object_t *o,
        uint_t (*setter)(object_t *, smpl_t, smpl_t) noexcept nogil,
        x, y, str called, str x_name, str y_name) except -1:
    """A setter that takes two."""
    cdef uint_t err
    cdef smpl_t first = as_float(x, called, x_name)
    cdef smpl_t second = as_float(y, called, y_name)
    with cython.critical_section(self):
        begin()
        err = setter(o, first, second)
    return refused(err, called)


cdef int set_text(
        self, object_t *o,
        uint_t (*setter)(object_t *, const char *) noexcept nogil,
        x, str called, str name) except -1:
    """A setter that takes a text."""
    cdef uint_t err
    cdef bytes encoded = as_text(x, called, name)
    cdef const char *value = encoded
    with cython.critical_section(self):
        begin()
        err = setter(o, value)
    return refused(err, called)


cdef int start_again(
        self, object_t *o, void (*reset)(object_t *) noexcept nogil, cnp.ndarray out,
        uint_t length) except -1:
    """reset() of a class whose getters read out, the array that it returns: 0 there, as
    in a new object."""
    cdef fvec_t results
    with cython.critical_section(self):
        output_vector(out, length, &results)
        reset(o)
        fvec_zeros(&results)
    return 0


cdef cnp.ndarray from_samples(
        self, object_t *o,
        void (*compute)(object_t *, const fvec_t *, fvec_t *) noexcept nogil,
        x, str what, uint_t length, cnp.ndarray out, uint_t out_length):
    """A call that takes an array of this length, and gives out, the one that self keeps
    for its results."""
    cdef fvec_t samples, results
    with cython.critical_section(self):
        # keeps the samples alive: they can be a copy
        array = input_vector(x, what, length, &samples)
        output_vector(out, out_length, &results)
        begin()
        compute(o, &samples, &results)
    done(RuntimeError)
    return out


cdef cnp.ndarray from_spectrum(
        self, object_t *o,
        void (*compute)(object_t *, const cvec_t *, fvec_t *) noexcept nogil,
        x, str what, uint_t win_s, cnp.ndarray out, uint_t out_length):
    """The same for a call that takes the cvec of a window of win_s samples."""
    cdef cvec_t bins
    cdef fvec_t results
    with cython.critical_section(self):
        arrays = input_cvec(x, what, win_s // 2 + 1, &bins)
        output_vector(out, out_length, &results)
        begin()
        compute(o, &bins, &results)
    done(RuntimeError)
    return out


cdef cnp.ndarray from_spectrum_and_values(
        self, object_t *o,
        void (*compute)(object_t *, const cvec_t *, const fvec_t *, fvec_t *)
            noexcept nogil,
        x, str what, uint_t win_s, values, str values_what, uint_t length,
        cnp.ndarray out, uint_t out_length):
    """The same for a method that takes an array of this length too."""
    cdef cvec_t bins
    cdef fvec_t others, results
    with cython.critical_section(self):
        # its arrays last: a copy of the values lets others in, who can resize them
        spectrum = a_cvec(x, what, win_s // 2 + 1)
        array = input_vector(values, values_what, length, &others)
        arrays = cvec_arrays(spectrum, what, False, &bins)
        output_vector(out, out_length, &results)
        begin()
        compute(o, &bins, &others, &results)
    done(RuntimeError)
    return out


cdef cnp.ndarray filled_by(
        self, object_t *o,
        void (*getter)(const object_t *, fvec_t *) noexcept nogil, uint_t length):
    """A getter that gives a new array."""
    cdef fvec_t values
    cdef cnp.ndarray array = new_vector(length)
    point_at(array, &values)
    with cython.critical_section(self):
        getter(o, &values)
    return array
