@cython.final
@cython.no_gc
cdef class mfcc:
    """mfcc(buf_size=1024, n_filters=40, n_coeffs=13, samplerate=44100)\n--\n
    Compute Mel Frequency Cepstrum Coefficients (MFCC).

    A call takes a :class:`cvec` of `buf_size // 2 + 1` bins and returns `n_coeffs`
    values: the DCT of the logarithm of `n_filters` mel bands. The next call writes
    into the same array.

    If `n_filters = 40`, the bands are those of :meth:`set_mel_coeffs_slaney`. With any
    other number they are those of :meth:`set_mel_coeffs`, from 0 to `samplerate / 2`.

    Parameters
    ----------
    buf_size : int
        size of the window that the spectrum is of, in samples
    n_filters : int
        number of mel bands
    n_coeffs : int
        number of coefficients, at most `n_filters`
    samplerate : int
        sampling rate of the signal, in Hz

    Example
    -------
    >>> buf_size = 2048; n_filters = 128; n_coeffs = 13; samplerate = 44100
    >>> mf = aubio.mfcc(buf_size, n_filters, n_coeffs, samplerate)
    >>> fftgrain = aubio.cvec(buf_size)
    >>> mf(fftgrain).shape
    (13,)
    """
    cdef aubio_mfcc_t *o  # the same from __cinit__ to __dealloc__
    cdef bint _init_ran
    cdef cnp.ndarray out
    cdef uint_t _buf_size, _n_filters, _n_coeffs, _samplerate

    def __cinit__(self, *args, **kwargs):
        self._buf_size, self._n_filters, self._n_coeffs, self._samplerate = (
            constructor_arguments(
                args, kwargs, "mfcc()",
                ("buf_size", "n_filters", "n_coeffs", "samplerate"),
                (1024, 40, 13, 44100)))
        begin()
        self.o = new_aubio_mfcc(
            self._buf_size, self._n_filters, self._n_coeffs, self._samplerate)
        made(self.o is not NULL, "mfcc")
        self.out = new_vector(self._n_coeffs)

    def __init__(self, *args, **kwargs):
        only_init(&self._init_ran, "mfcc")

    def __dealloc__(self):
        del_aubio_mfcc(self.o)

    @property
    def buf_size(self):
        """int: Size of the window that the spectrum is of, in samples."""
        return self._buf_size

    @property
    def n_filters(self):
        """int: Number of mel bands."""
        return self._n_filters

    @property
    def n_coeffs(self):
        """int: Number of coefficients that each call returns."""
        return self._n_coeffs

    @property
    def samplerate(self):
        """int: Sampling rate of the signal, in Hz."""
        return self._samplerate

    def __call__(self, *args, **kwargs):
        return from_spectrum(
            self, self.o, aubio_mfcc_do,
            only_argument(args, kwargs, "mfcc", "spectrum"), "input of mfcc",
            self._buf_size, self.out, self._n_coeffs)

    def set_power(self, power, /):
        """Raise the magnitudes of the spectrum to this power before the mel bands are
        computed: 1 by default. Raises ValueError if it is not finite."""
        set_float(
            self, self.o, aubio_mfcc_set_power, power, "mfcc.set_power()", "power")

    def get_power(self):
        """The power that the magnitudes are raised to."""
        with cython.critical_section(self):
            return aubio_mfcc_get_power(self.o)

    def set_scale(self, scale, /):
        """Multiply the logarithm of the bands by this before the DCT: 1 by default.
        Raises ValueError if it is not finite."""
        set_float(
            self, self.o, aubio_mfcc_set_scale, scale, "mfcc.set_scale()", "scale")

    def get_scale(self):
        """The factor that the logarithm of the bands is multiplied by."""
        with cython.critical_section(self):
            return aubio_mfcc_get_scale(self.o)

    def set_mel_coeffs(self, fmin, fmax, /):
        """Space the bands evenly on Slaney's mel scale.

        Parameters
        ----------
        fmin : float
            lowest frequency, in Hz, 0 or more
        fmax : float
            highest frequency, in Hz, above `fmin`. 0 stands for `samplerate / 2`. With
            a higher one, the bands are spaced up to it, and their edges above
            `samplerate / 2` are moved down to that.
        """
        set_floats(
            self, self.o, aubio_mfcc_set_mel_coeffs, fmin, fmax,
            "mfcc.set_mel_coeffs()", "fmin", "fmax")

    def set_mel_coeffs_htk(self, fmin, fmax, /):
        """Space the bands evenly on the mel scale of HTK. The arguments are those of
        :meth:`set_mel_coeffs`."""
        set_floats(
            self, self.o, aubio_mfcc_set_mel_coeffs_htk, fmin, fmax,
            "mfcc.set_mel_coeffs_htk()", "fmin", "fmax")

    def set_mel_coeffs_slaney(self):
        """Use the 40 bands of Malcolm Slaney's Auditory Toolbox, from 133 to 6856 Hz:
        `n_filters` should be 40."""
        cdef uint_t err
        with cython.critical_section(self):
            begin()
            err = aubio_mfcc_set_mel_coeffs_slaney(self.o)
        refused(err, "mfcc.set_mel_coeffs_slaney()")
