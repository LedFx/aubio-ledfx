@cython.final
@cython.no_gc
cdef class fft:
    """fft(win_s=1024)\n--\n
    Compute Fast Fourier Transforms.

    A call takes `win_s` samples and returns their spectrum, a :class:`cvec` of
    length `win_s // 2 + 1`. The next call writes into the same one.

    Parameters
    ----------
    win_s : int
        size of the FFT to compute

    Example
    -------
    >>> x = aubio.fvec(512)
    >>> f = aubio.fft(512)
    >>> c = f(x); c
    aubio cvec of 257 elements
    >>> x2 = f.rdo(c); x2.shape
    (512,)
    """
    cdef aubio_fft_t *o  # the same from __cinit__ to __dealloc__
    cdef bint _init_ran
    cdef cvec spectrum
    cdef cnp.ndarray signal
    cdef uint_t _win_s

    def __cinit__(self, *args, **kwargs):
        self._win_s = only_size(args, kwargs, "fft()", "win_s", 1024)
        begin()
        self.o = new_aubio_fft(self._win_s)
        made(self.o is not NULL, "fft")
        self.spectrum = cvec.__new__(cvec, self._win_s)
        self.signal = new_vector(self._win_s)

    def __init__(self, *args, **kwargs):
        only_init(&self._init_ran, "fft")

    def __dealloc__(self):
        del_aubio_fft(self.o)

    @property
    def win_s(self):
        """int: Size of the FFT, in samples."""
        return self._win_s

    def __call__(self, *args, **kwargs):
        cdef fvec_t samples
        cdef cvec_t bins
        with cython.critical_section(self):
            array = input_samples(args, kwargs, "fft", self._win_s, &samples)
            arrays = output_cvec(self.spectrum, &bins)
            begin()
            aubio_fft_do(self.o, &samples, &bins)
        done(RuntimeError)
        return self.spectrum

    def rdo(self, fftgrain, /):
        """Compute the inverse FFT.

        Parameters
        ----------
        fftgrain : cvec
            spectrum of length `win_s // 2 + 1`

        Returns
        -------
        fvec
            its signal, of shape `(win_s,)`. The next call of `rdo` writes into the
            same array.
        """
        cdef cvec_t bins
        cdef fvec_t samples
        with cython.critical_section(self):
            arrays = input_cvec(
                fftgrain, "fft.rdo() argument 'fftgrain'", self._win_s // 2 + 1, &bins)
            output_vector(self.signal, self._win_s, &samples)
            begin()
            aubio_fft_rdo(self.o, &bins, &samples)
        done(RuntimeError)
        return self.signal
