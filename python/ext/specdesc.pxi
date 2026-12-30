@cython.final
@cython.no_gc
cdef class specdesc:
    """specdesc(method='default', buf_size=1024)\n--\n
    Spectral description functions.

    A call takes a :class:`cvec` of `buf_size // 2 + 1` bins, typically from
    :class:`pvoc` for overlap and windowing, and returns an array of one value, which
    :meth:`get_descriptor` reads too. The next call writes into the same array.

    `method` can be any of the values listed below. If `default` is used
    the `hfc` function will be selected.

    Onset novelty functions:

    - `energy`: local energy,
    - `hfc`: high frequency content,
    - `complex`: complex domain,
    - `phase`: phase-based method,
    - `wphase`: weighted phase deviation,
    - `specdiff`: spectral difference,
    - `kl`: Kullback-Leibler,
    - `mkl`: modified Kullback-Leibler,
    - `specflux`: spectral flux,
    - `superflux`: log-mel flux with a maximum filter (SuperFlux); its
      mel bands need the sampling rate, set with :meth:`set_samplerate`
      (44100 by default).

    `phase`, `wphase` and `specdiff` leave out the bins under a thousandth of the
    recent peak, which falls by half in about 700 frames: after a much louder sound a
    quiet one gives less, or 0, until then.

    Spectral shape functions:

    - `centroid`: spectral centroid (barycenter of the norm vector), as a number of
      bins,
    - `spread`: variance around the centroid, in bins squared,
    - `skewness`: third order moment,
    - `kurtosis`: a measure of the flatness of the spectrum,
    - `slope`: decreasing rate of the amplitude,
    - `decrease`: perceptual based measurement of the decreasing rate,
    - `rolloff`: the bin at which 95% of the energy is reached,
    - `flatness`: geometric over arithmetic mean of the power spectrum,
      0 for a single tone, 1 for a flat spectrum (about 0.56 for one frame
      of white noise).

    `aubio.bintofreq(value, samplerate, buf_size)` turns a number of bins into Hz.

    Parameters
    ----------
    method : str
        Onset novelty or spectral shape function.
    buf_size : int
        Size of the window that the spectrum is of, in samples.

    Example
    -------
    >>> win_s = 1024; hop_s = win_s // 2
    >>> pv = aubio.pvoc(win_s, hop_s)
    >>> sd = aubio.specdesc("mkl", win_s)
    >>> sd(pv(aubio.fvec(hop_s))).shape
    (1,)

    References
    ----------
    `Detailed description <https://ledfx.github.io/aubio-ledfx/api/specdesc_8h.html#details>`_ in
    `aubio API documentation <https://ledfx.github.io/aubio-ledfx/api/>`_.
    """
    cdef aubio_specdesc_t *o  # the same from __cinit__ to __dealloc__
    cdef bint _init_ran
    cdef cnp.ndarray out
    cdef bytes _method
    cdef uint_t _buf_size

    def __cinit__(self, *args, **kwargs):
        self._method, self._buf_size = constructor_arguments(
            args, kwargs, "specdesc()", ("method", "buf_size"), ("default", 1024))
        cdef const char *method = self._method
        begin()
        self.o = new_aubio_specdesc(method, self._buf_size)
        made(self.o is not NULL, "specdesc")
        self.out = new_vector(1)

    def __init__(self, *args, **kwargs):
        only_init(&self._init_ran, "specdesc")

    def __dealloc__(self):
        del_aubio_specdesc(self.o)

    @property
    def method(self):
        """str: The spectral description function, as given."""
        return self._method.decode()

    @property
    def buf_size(self):
        """int: Size of the window that the spectrum is of, in samples."""
        return self._buf_size

    def __call__(self, *args, **kwargs):
        return from_spectrum(
            self, self.o, aubio_specdesc_do,
            only_argument(args, kwargs, "specdesc", "spectrum"), "input of specdesc",
            self._buf_size, self.out, 1)

    def get_descriptor(self):
        """The spectral descriptor of the last call: its output[0]."""
        with cython.critical_section(self):
            return output_value(self.out, 0)

    def set_samplerate(self, samplerate, /):
        """Set the sampling rate of the signal, in Hz. Only `superflux` uses it, to
        place its mel bands, and needs more than 60. Raises ValueError if it is refused,
        and keeps the old one."""
        set_count(
            self, self.o, aubio_specdesc_set_samplerate, samplerate,
            "specdesc.set_samplerate()", "samplerate")

    def get_samplerate(self):
        """The sampling rate of the signal, in Hz: 44100 until it is set."""
        with cython.critical_section(self):
            return aubio_specdesc_get_samplerate(self.o)
