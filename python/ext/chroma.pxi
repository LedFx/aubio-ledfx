@cython.final
@cython.no_gc
cdef class chroma:
    """chroma(buf_size=1024, samplerate=44100)\n--\n
    Fold a magnitude spectrum onto the 12 pitch classes.

    A call takes a :class:`cvec` of `buf_size // 2 + 1` bins and returns 12 values, C
    first, divided by the largest so the strongest pitch class reads 1 (0 in silence).
    The next call writes into the same array.

    Each bin between `fmin` and `fmax` (80 Hz to 1 kHz by default, see
    :meth:`set_range`) adds its power to its two nearest pitch classes,
    with A4 at 440 Hz (:meth:`set_tuning`). Use a window of 4096 or more.

    Examples
    --------
    >>> c = aubio.chroma(4096, 30000)
    >>> c(aubio.cvec(4096)).shape
    (12,)
    """
    cdef aubio_chroma_t *o  # the same from __cinit__ to __dealloc__
    cdef bint _init_ran
    cdef cnp.ndarray out
    cdef uint_t _buf_size, _samplerate

    def __cinit__(self, *args, **kwargs):
        self._buf_size, self._samplerate = constructor_arguments(
            args, kwargs, "chroma()", ("buf_size", "samplerate"), (1024, 44100))
        begin()
        self.o = new_aubio_chroma(self._buf_size, self._samplerate)
        made(self.o is not NULL, "chroma")
        self.out = new_vector(12)

    def __init__(self, *args, **kwargs):
        only_init(&self._init_ran, "chroma")

    def __dealloc__(self):
        del_aubio_chroma(self.o)

    @property
    def buf_size(self):
        """int: Size of the window that the spectrum is of, in samples."""
        return self._buf_size

    @property
    def samplerate(self):
        """int: Sampling rate of the signal, in Hz."""
        return self._samplerate

    def __call__(self, *args, **kwargs):
        return from_spectrum(
            self, self.o, aubio_chroma_do,
            only_argument(args, kwargs, "chroma", "spectrum"), "input of chroma",
            self._buf_size, self.out, 12)

    def set_range(self, fmin, fmax, /):
        """Set the lowest and highest frequency that count, in Hz. Raises ValueError,
        and keeps the old ones, unless `0 < fmin < fmax <= samplerate / 2`."""
        set_floats(
            self, self.o, aubio_chroma_set_range, fmin, fmax, "chroma.set_range()",
            "fmin", "fmax")

    def get_fmin(self):
        """The lowest frequency that counts, in Hz."""
        with cython.critical_section(self):
            return aubio_chroma_get_fmin(self.o)

    def get_fmax(self):
        """The highest frequency that counts, in Hz."""
        with cython.critical_section(self):
            return aubio_chroma_get_fmax(self.o)

    def set_tuning(self, a4, /):
        """Set the frequency of A4, in Hz, from 400 to 480: 440 by default."""
        set_float(
            self, self.o, aubio_chroma_set_tuning, a4, "chroma.set_tuning()", "a4")

    def get_tuning(self):
        """The frequency of A4, in Hz."""
        with cython.critical_section(self):
            return aubio_chroma_get_tuning(self.o)
