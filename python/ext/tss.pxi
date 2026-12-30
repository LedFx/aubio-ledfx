@cython.final
@cython.no_gc
cdef class tss:
    """tss(buf_size=1024, hop_size=512)\n--\n
    Transient/Steady-state separation.

    A call takes a :class:`cvec` of `buf_size // 2 + 1` bins and returns a tuple of two
    cvecs of the same length: the transient part and the steady-state part, in that
    order. Where a bin goes depends on how far its phase strays from an even advance,
    and on where the bin went on the frame before. It can be copied into both parts or
    into neither (then it is 0), so the two don't add up to the input. Each call returns
    the same two cvecs, overwritten by the next: copy their `norm` and `phas` to keep
    them.

    Examples
    --------
    >>> pv = aubio.pvoc(1024, 512)
    >>> t = aubio.tss(1024, 512)
    >>> transient, steady = t(pv(aubio.fvec(512)))
    >>> transient.length, steady.length
    (513, 513)
    """
    cdef aubio_tss_t *o  # the same from __cinit__ to __dealloc__
    cdef bint _init_ran
    cdef cvec transient, steady
    cdef uint_t _buf_size, _hop_size

    def __cinit__(self, *args, **kwargs):
        self._buf_size, self._hop_size = constructor_arguments(
            args, kwargs, "tss()", ("buf_size", "hop_size"), (1024, 512))
        begin()
        self.o = new_aubio_tss(self._buf_size, self._hop_size)
        made(self.o is not NULL, "tss")
        self.transient = cvec.__new__(cvec, self._buf_size)
        self.steady = cvec.__new__(cvec, self._buf_size)

    def __init__(self, *args, **kwargs):
        only_init(&self._init_ran, "tss")

    def __dealloc__(self):
        del_aubio_tss(self.o)

    @property
    def buf_size(self):
        """int: Size of the window that the spectrum is of, in samples."""
        return self._buf_size

    @property
    def hop_size(self):
        """int: Samples between two frames."""
        return self._hop_size

    def __call__(self, *args, **kwargs):
        cdef cvec_t bins, transient, steady
        x = only_argument(args, kwargs, "tss", "spectrum")
        with cython.critical_section(self):
            arrays = input_cvec(x, "input of tss", self._buf_size // 2 + 1, &bins)
            transient_arrays = output_cvec(self.transient, &transient)
            steady_arrays = output_cvec(self.steady, &steady)
            begin()
            aubio_tss_do(self.o, &bins, &transient, &steady)
        done(RuntimeError)
        return self.transient, self.steady

    def set_threshold(self, thrs, /):
        """Set how far the phase of a bin may stray from an even advance: 0.25 by
        default. From the second frame on, a bin is transient if it strays by more than
        `thrs * 2 * pi * hop_size / (buf_size // 2 + 1)` radians, and steady if by
        less. Raises ValueError if it is not finite."""
        set_float(
            self, self.o, aubio_tss_set_threshold, thrs, "tss.set_threshold()", "thrs")

    def get_threshold(self):
        """How far the phase of a bin may stray, see :meth:`set_threshold`."""
        with cython.critical_section(self):
            return aubio_tss_get_threshold(self.o)

    def set_alpha(self, alpha, /):
        """Set `alpha`: 3 by default. For a bin that was transient on the frame before,
        the limit above which it is transient is multiplied by `alpha + beta`, or by
        `alpha` if that is 1 or less. The same goes for one that was steady and the
        limit below which it is steady. Raises ValueError if it is not finite."""
        set_float(self, self.o, aubio_tss_set_alpha, alpha, "tss.set_alpha()", "alpha")

    def get_alpha(self):
        """`alpha`, see :meth:`set_alpha`."""
        with cython.critical_section(self):
            return aubio_tss_get_alpha(self.o)

    def set_beta(self, beta, /):
        """Set `beta`, which goes with `alpha` (see :meth:`set_alpha`): 4 by default.
        Raises ValueError if it is not finite."""
        set_float(self, self.o, aubio_tss_set_beta, beta, "tss.set_beta()", "beta")

    def get_beta(self):
        """`beta`, see :meth:`set_alpha`."""
        with cython.critical_section(self):
            return aubio_tss_get_beta(self.o)
