@cython.final
@cython.no_gc
cdef class pcen:
    """pcen(n_channels=40, hop_size=512, samplerate=44100)\n--\n
    Per-channel energy normalization (PCEN) of filterbank outputs.

    A call takes an `fvec` of `n_channels` values, typically the output of a
    :class:`filterbank`, and returns the normalized frame. The next call writes into
    the same array. A negative, NaN or infinite value is read as 0. Each channel is
    divided by its own smoothed level raised to `gain`, then compressed::

        M = (1 - b) * M + b * E
        P = (E / (eps + M) ** gain + bias) ** power - bias ** power

    This is ``librosa.pcen`` run one frame at a time, with no added
    latency. The smoother starts from the first frame (`M = E`), so a
    steady input gives a steady output from the start; librosa matches
    with `zi=(1 - b) * S[:, :1]`. :meth:`reset` starts again.

    The defaults (gain 0.98, bias 2, power 0.5, time constant 0.4 s,
    eps 1e-6) are librosa's, which expect raw audio values in
    [-2**31, 2**31[: scale a filterbank of samples in [-1, 1[ by 2**31.

    Parameters
    ----------
    n_channels : int
        number of values in each frame
    hop_size : int
        samples between two frames
    samplerate : int
        sampling rate of the audio

    Example
    -------
    >>> fb = aubio.filterbank(24, 2048)
    >>> fb.set_mel_coeffs(44100, 20, 16000)
    >>> p = aubio.pcen(24, 512, 44100)
    >>> p(fb(aubio.cvec(2048))).shape
    (24,)

    References
    ----------
    V. Lostanlen et al., `Per-channel energy normalization: why and how
    <https://doi.org/10.1109/LSP.2018.2878620>`_, IEEE Signal Processing
    Letters, 26(1), 2019.
    """
    cdef aubio_pcen_t *o  # the same from __cinit__ to __dealloc__
    cdef bint _init_ran
    cdef cnp.ndarray out
    cdef uint_t _n_channels, _hop_size, _samplerate

    def __cinit__(self, *args, **kwargs):
        self._n_channels, self._hop_size, self._samplerate = constructor_arguments(
            args, kwargs, "pcen()", ("n_channels", "hop_size", "samplerate"),
            (40, 512, 44100))
        begin()
        self.o = new_aubio_pcen(self._n_channels, self._hop_size, self._samplerate)
        made(self.o is not NULL, "pcen")
        self.out = new_vector(self._n_channels)

    def __init__(self, *args, **kwargs):
        only_init(&self._init_ran, "pcen")

    def __dealloc__(self):
        del_aubio_pcen(self.o)

    @property
    def n_channels(self):
        """int: Number of values in each frame."""
        return self._n_channels

    @property
    def hop_size(self):
        """int: Samples between two frames."""
        return self._hop_size

    @property
    def samplerate(self):
        """int: Sampling rate of the signal, in Hz."""
        return self._samplerate

    def __call__(self, *args, **kwargs):
        return from_samples(
            self, self.o, aubio_pcen_do,
            only_argument(args, kwargs, "pcen", "energies"), "input of pcen",
            self._n_channels, self.out, self._n_channels)

    def reset(self):
        """Forget the input so far, to start on another sound. Then the object gives what
        a new one with the same settings gives. The settings stay."""
        with cython.critical_section(self):
            aubio_pcen_reset(self.o)

    def set_time_constant(self, time_constant, /):
        """Set the time constant of the smoothed level, in seconds, above 0: 0.4 by
        default. This also sets the smoothing coefficient."""
        set_float(
            self, self.o, aubio_pcen_set_time_constant, time_constant,
            "pcen.set_time_constant()", "time_constant")

    def get_time_constant(self):
        """The time constant of the smoothed level, in seconds."""
        with cython.critical_section(self):
            return aubio_pcen_get_time_constant(self.o)

    def set_smoothing(self, b, /):
        """Set the smoothing coefficient itself, librosa's `b`: above 0 and at most 1,
        which follows the input without smoothing. This also sets the time constant."""
        set_float(
            self, self.o, aubio_pcen_set_smoothing, b, "pcen.set_smoothing()", "b")

    def get_smoothing(self):
        """The smoothing coefficient, `b` in the formula."""
        with cython.critical_section(self):
            return aubio_pcen_get_smoothing(self.o)

    def set_gain(self, gain, /):
        """Set the exponent of the smoothed level, 0 or more: 0.98 by default. 0 switches
        the normalization off."""
        set_float(self, self.o, aubio_pcen_set_gain, gain, "pcen.set_gain()", "gain")

    def get_gain(self):
        """The exponent of the smoothed level."""
        with cython.critical_section(self):
            return aubio_pcen_get_gain(self.o)

    def set_bias(self, bias, /):
        """Set the bias of the compression, 0 or more: 2 by default."""
        set_float(self, self.o, aubio_pcen_set_bias, bias, "pcen.set_bias()", "bias")

    def get_bias(self):
        """The bias of the compression."""
        with cython.critical_section(self):
            return aubio_pcen_get_bias(self.o)

    def set_power(self, power, /):
        """Set the exponent of the compression, 0 or more: 0.5 by default. With 0 it is
        the logarithm of 1 plus the normalized value."""
        set_float(
            self, self.o, aubio_pcen_set_power, power, "pcen.set_power()", "power")

    def get_power(self):
        """The exponent of the compression."""
        with cython.critical_section(self):
            return aubio_pcen_get_power(self.o)

    def set_eps(self, eps, /):
        """Set what is added to the smoothed level, above 0: 1e-6 by default."""
        set_float(self, self.o, aubio_pcen_set_eps, eps, "pcen.set_eps()", "eps")

    def get_eps(self):
        """What is added to the smoothed level."""
        with cython.critical_section(self):
            return aubio_pcen_get_eps(self.o)
