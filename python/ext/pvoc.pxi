@cython.final
@cython.no_gc
cdef class pvoc:
    """pvoc(win_s=1024, hop_s=512)\n--\n
    Phase vocoder.

    `pvoc` creates a callable object that implements a phase vocoder [1]_,
    using the tricks detailed in [2]_.

    A call takes the next `hop_s` samples and returns the spectrum of the last
    `win_s`, a :class:`cvec` of length `win_s // 2 + 1`. The next call writes into
    the same one. If a sample is NaN, infinite or beyond 1e10, all `hop_s` of them
    are read as silence.

    Parameters
    ----------
    win_s : int
      number of channels in the phase-vocoder.
    hop_s : int
      number of samples expected between each call

    Examples
    --------
    >>> x = aubio.fvec(256)
    >>> pv = aubio.pvoc(512, 256)
    >>> pv(x)
    aubio cvec of 257 elements

    Default values for hop_s and win_s are provided:

    >>> pv = aubio.pvoc()
    >>> pv.win_s, pv.hop_s
    (1024, 512)

    A `cvec` can be resynthesized using `rdo()`:

    >>> pv = aubio.pvoc(512, 256)
    >>> y = aubio.cvec(512)
    >>> x_reconstructed = pv.rdo(y)
    >>> x_reconstructed.shape
    (256,)

    References
    ----------
    .. [1] James A. Moorer. The use of the phase vocoder in computer music
       applications. `Journal of the Audio Engineering Society`,
       26(1/2):42–45, 1978.
    .. [2] Amalia de Götzen, Nicolas Bernardini, and Daniel Arfib. Traditional
       (?) implementations of a phase vocoder: the tricks of the trade.
       In `Proceedings of the International Conference on Digital Audio
       Effects` (DAFx-00), pages 37–44, University of Verona, Italy, 2000.
       (`online version <https://www.cs.princeton.edu/courses/archive/spr09/cos325/Bernardini.pdf>`_).
    """
    cdef aubio_pvoc_t *o  # the same from __cinit__ to __dealloc__
    cdef bint _init_ran
    cdef cvec spectrum
    cdef cnp.ndarray signal
    cdef uint_t _win_s, _hop_s

    def __cinit__(self, *args, **kwargs):
        self._win_s, self._hop_s = constructor_arguments(
            args, kwargs, "pvoc()", ("win_s", "hop_s"), (1024, 512))
        begin()
        self.o = new_aubio_pvoc(self._win_s, self._hop_s)
        made(self.o is not NULL, "pvoc")
        self.spectrum = cvec.__new__(cvec, self._win_s)
        self.signal = new_vector(self._hop_s)

    def __init__(self, *args, **kwargs):
        only_init(&self._init_ran, "pvoc")

    def __dealloc__(self):
        del_aubio_pvoc(self.o)

    @property
    def win_s(self):
        """int: Size of phase vocoder analysis windows, in samples."""
        return self._win_s

    @property
    def hop_s(self):
        """int: Interval between two analysis, in samples."""
        return self._hop_s

    def __call__(self, *args, **kwargs):
        cdef fvec_t samples
        cdef cvec_t bins
        x = only_argument(args, kwargs, "pvoc", "input")
        with cython.critical_section(self):
            array = input_vector(x, "input of pvoc", self._hop_s, &samples)
            arrays = output_cvec(self.spectrum, &bins)
            begin()
            aubio_pvoc_do(self.o, &samples, &bins)
        done(RuntimeError)
        return self.spectrum

    def rdo(self, fftgrain, /):
        """Read a new spectral grain and resynthesize the next `hop_s`
        output samples.

        The spectra that calls of the same object gave become their input again,
        `win_s - hop_s` samples later. If `win_s` is 2 or more whole times `hop_s` and
        the window is the default one, it is unchanged but for rounding. At other
        ratios the level goes up and down within each hop, by 1 % from 3 times up,
        and by up to 34 % at 1.5 to 2.5 times.

        Parameters
        ----------
        fftgrain : cvec
            new input `cvec` to synthesize from, should be of size `win_s/2+1`

        Returns
        -------
        fvec
            resynthesized output of shape `(hop_s,)`. The next call of `rdo`
            writes into the same array.

        Example
        -------
        >>> pv = aubio.pvoc(2048, 512)
        >>> out = pv.rdo(aubio.cvec(2048))
        >>> out.shape
        (512,)
        """
        cdef cvec_t bins
        cdef fvec_t samples
        with cython.critical_section(self):
            arrays = input_cvec(
                fftgrain, "pvoc.rdo() argument 'fftgrain'", self._win_s // 2 + 1, &bins)
            output_vector(self.signal, self._hop_s, &samples)
            begin()
            aubio_pvoc_rdo(self.o, &bins, &samples)
        done(RuntimeError)
        return self.signal

    def reset(self):
        """Forget the sound so far, of calls and of rdo(), to start on another song
        without making a new object: this one then gives what a new one with the same
        window gives. The window stays, and nothing is allocated. The arrays that earlier
        calls returned stay as they are."""
        with cython.critical_section(self):
            aubio_pvoc_reset(self.o)

    def set_window(self, window_type, /):
        """Set window function. The gain of `rdo` adapts to it.

        Parameters
        ----------
        window_type : str
            the window type to use for this phase vocoder

        Raises
        ------
        ValueError
            If an unknown window type was given.

        See Also
        --------
        window : create a window.
        """
        set_text(
            self, self.o, aubio_pvoc_set_window, window_type, "pvoc.set_window()",
            "window_type")
