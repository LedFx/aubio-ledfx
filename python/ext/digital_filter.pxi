@cython.final
@cython.no_gc
cdef class digital_filter:
    """digital_filter(order=7)\n--\n
    A digital filter, with feedback (IIR).

    A call takes an array of samples, of any length, and returns as many filtered ones.
    The next call writes into the same array if it has the same length, and makes a new
    one if not. The filter remembers what it needs of the samples before, so a signal can
    come in parts.

    Each output is made from the last `order` inputs, and the `order - 1` outputs before
    it::

        y[n] = b[0] * x[n] + b[1] * x[n - 1] + b[2] * x[n - 2] + ...
                           - a[1] * y[n - 1] - a[2] * y[n - 2] - ...

    So `a` has the signs that `scipy.signal` gives it, where `a[0]` is 1. A new filter
    has `b[0] = 1` and no others: it gives back what it gets. Set the coefficients with
    :meth:`set_a_weighting`, :meth:`set_c_weighting` or :meth:`set_biquad`, and read them
    with :meth:`get_feedforward` (`b`) and :meth:`get_feedback` (`a`).

    Parameters
    ----------
    order : int
        number of coefficients in `b` and in `a`, from 1 to 512: 7 for
        :meth:`set_a_weighting`, 5 for :meth:`set_c_weighting` and 3 for :meth:`set_biquad`

    Example
    -------
    >>> f = aubio.digital_filter(3)
    >>> f.set_biquad(0.5, 0.25, 0, -0.5, 0)
    >>> impulse = aubio.fvec(4)
    >>> impulse[0] = 1
    >>> f(impulse).tolist()
    [0.5, 0.5, 0.25, 0.125]
    """
    cdef aubio_filter_t *o  # the same from __cinit__ to __dealloc__
    cdef bint _init_ran
    cdef cnp.ndarray out  # None before the first call
    cdef uint_t _order

    def __cinit__(self, *args, **kwargs):
        self._order = only_size(args, kwargs, "digital_filter()", "order", 7)
        begin()
        self.o = new_aubio_filter(self._order)
        made(self.o is not NULL, "digital_filter")

    def __init__(self, *args, **kwargs):
        only_init(&self._init_ran, "digital_filter")

    def __dealloc__(self):
        del_aubio_filter(self.o)

    @property
    def order(self):
        """int: Number of coefficients in `b` and in `a`."""
        return self._order

    def __call__(self, *args, **kwargs):
        cdef fvec_t samples, results
        cdef cnp.ndarray array, out, old = None
        x = only_argument(args, kwargs, "digital_filter", "input")
        with cython.critical_section(self):
            array = input_of_any_length(x, "input of digital_filter")
            out = self.out
            if out is None or cnp.PyArray_SIZE(out) != cnp.PyArray_SIZE(array):
                out = new_vector(cnp.PyArray_SIZE(array))
                old = self.out  # released after the section, as that can run Python code
                self.out = out
            # the pointers last: nothing is made from here on
            point_at(array, &samples)
            output_vector(out, samples.length, &results)
            begin()
            aubio_filter_do_outplace(self.o, &samples, &results)
        done(RuntimeError)
        return out

    def set_a_weighting(self, samplerate, /):
        """Set the coefficients to A-weighting, which turns low and high frequencies down
        as our ears do at low levels. The `order` has to be 7.

        It follows the curve of IEC 61672 within 0.1 dB up to 3 kHz, from 16000 Hz on. It
        falls below it near half the sampling rate: at 44100 Hz by 0.3 dB at 6.3 kHz and
        1.5 dB at 10 kHz.

        Raises ValueError for another `order`, or a `samplerate` of 0 or less.

        Parameters
        ----------
        samplerate : int
            sampling rate of the signal, in Hz. Any but 8000, 11025, 16000, 22050, 24000,
            32000, 44100, 48000, 88200, 96000 and 192000 works too, with a warning.
        """
        set_count(
            self, self.o, aubio_filter_set_a_weighting, samplerate,
            "digital_filter.set_a_weighting()", "samplerate")

    def set_c_weighting(self, samplerate, /):
        """Set the coefficients to C-weighting, which turns only the lowest and highest
        frequencies down, as our ears do at high levels. The `order` has to be 5.

        Near half the sampling rate it falls below the curve of IEC 61672, about as
        :meth:`set_a_weighting` does.

        Raises ValueError for another `order`, or a `samplerate` of 0 or less.

        Parameters
        ----------
        samplerate : int
            sampling rate of the signal, in Hz
        """
        set_count(
            self, self.o, aubio_filter_set_c_weighting, samplerate,
            "digital_filter.set_c_weighting()", "samplerate")

    def set_biquad(self, b0, b1, b2, a1, a2, /):
        """Set the coefficients of a second order filter: `a0` is 1, and the `order` has to
        be 3. The class has the equation, and so the signs of `a1` and `a2`.

        Raises ValueError for another `order`, or if one of them is not finite: then the
        filter stays as it was."""
        cdef uint_t err
        cdef str called = "digital_filter.set_biquad()"
        cdef lsmp_t c0 = as_double(b0, called, "b0")
        cdef lsmp_t c1 = as_double(b1, called, "b1")
        cdef lsmp_t c2 = as_double(b2, called, "b2")
        cdef lsmp_t d1 = as_double(a1, called, "a1")
        cdef lsmp_t d2 = as_double(a2, called, "a2")
        with cython.critical_section(self):
            begin()
            err = aubio_filter_set_biquad(self.o, c0, c1, c2, d1, d2)
        refused(err, called)

    def get_samplerate(self):
        """The sampling rate that :meth:`set_a_weighting` or :meth:`set_c_weighting` made
        the coefficients for, in Hz. 0 if none did."""
        with cython.critical_section(self):
            return aubio_filter_get_samplerate(self.o)

    def get_feedforward(self):
        """The `order` coefficients `b`, as float64 in a new array. With them and those of
        :meth:`get_feedback`, `scipy.signal.freqz(b, a)` gives the frequency response."""
        return coefficients(self, aubio_filter_get_feedforward)

    def get_feedback(self):
        """The `order` coefficients `a`, as float64 in a new array. The first is 1."""
        return coefficients(self, aubio_filter_get_feedback)

    def reset(self):
        """Forget the samples so far, as if there had only been silence. The coefficients
        stay.

        A call after which NaN or infinity would stay in the filter does this too, so
        that the next one starts clean."""
        with cython.critical_section(self):
            aubio_filter_do_reset(self.o)


cdef cnp.ndarray coefficients(
        digital_filter self,
        lvec_t *(*getter)(const aubio_filter_t *) noexcept nogil):
    cdef cnp.npy_intp i, order = self._order
    cdef cnp.ndarray array = cnp.PyArray_ZEROS(1, &order, cnp.NPY_DOUBLE, 0)
    cdef double *values = <double *>cnp.PyArray_DATA(array)
    cdef const lvec_t *kept
    with cython.critical_section(self):
        kept = getter(self.o)
        for i in range(order):
            values[i] = kept.data[i]
    return array
