@cython.final
@cython.no_gc
cdef class filterbank:
    """filterbank(n_filters=40, win_s=1024)\n--\n
    A bank of spectral filters: a matrix with a row of coefficients for each filter, and
    a column for each bin of the spectrum.

    A call takes a :class:`cvec` of `win_s // 2 + 1` bins and returns `n_filters` values:
    for each filter, the sum of the magnitudes times its coefficients. The next call
    writes into the same array.

    All coefficients are 0 until one of these sets them: :meth:`set_mel_coeffs`,
    :meth:`set_mel_coeffs_htk`, :meth:`set_mel_coeffs_slaney`,
    :meth:`set_triangle_bands` or :meth:`set_coeffs`.

    Parameters
    ----------
    n_filters : int
        number of filters
    win_s : int
        size of the window that the spectrum is of, in samples

    Examples
    --------
    >>> f = aubio.filterbank(128, 1024)
    >>> f.set_mel_coeffs(44100, 0, 10000)
    >>> c = aubio.cvec(1024)
    >>> f(c).shape
    (128,)
    """
    cdef aubio_filterbank_t *o  # the same from __cinit__ to __dealloc__
    cdef bint _init_ran
    cdef cnp.ndarray out
    # what set_coeffs() takes: its shape, and room for the pointers to its rows
    cdef fmat_t coeffs
    cdef uint_t _n_filters, _win_s

    def __cinit__(self, *args, **kwargs):
        self._n_filters, self._win_s = constructor_arguments(
            args, kwargs, "filterbank()", ("n_filters", "win_s"), (40, 1024))
        self.coeffs.height = self._n_filters
        self.coeffs.length = self._win_s // 2 + 1
        self.coeffs.data = <smpl_t **>calloc(self._n_filters, sizeof(smpl_t *))
        begin()
        self.o = new_aubio_filterbank(self._n_filters, self._win_s)
        made(self.o is not NULL and self.coeffs.data is not NULL, "filterbank")
        self.out = new_vector(self._n_filters)

    def __init__(self, *args, **kwargs):
        only_init(&self._init_ran, "filterbank")

    def __dealloc__(self):
        del_aubio_filterbank(self.o)
        free(self.coeffs.data)

    @property
    def n_filters(self):
        """int: Number of filters."""
        return self._n_filters

    @property
    def win_s(self):
        """int: Size of the window that the spectrum is of, in samples."""
        return self._win_s

    def __call__(self, *args, **kwargs):
        return from_spectrum(
            self, self.o, aubio_filterbank_do,
            only_argument(args, kwargs, "filterbank", "spectrum"),
            "input of filterbank", self._win_s, self.out, self._n_filters)

    def set_triangle_bands(self, freqs, samplerate, /):
        """Make the filters triangles that overlap: filter `i` rises from 0 at `freqs[i]`
        to its peak at `freqs[i + 1]`, and falls back to 0 at `freqs[i + 2]`. The peak is
        `2 / (freqs[i + 2] - freqs[i])`, or 1 after `set_norm(0)`. A filter so narrow that
        no bin lies in it stays 0.

        For what it doesn't take, ValueError is raised, and the filters stay as they were.

        Parameters
        ----------
        freqs : fvec
            `n_filters + 2` frequencies in Hz, 0 or more, sorted from low to high. With
            fewer, the last filters are 0, with more, the last frequencies aren't used:
            both give a warning. So do frequencies that come twice, and those above
            `samplerate / 2`, where the spectrum has no bins.
        samplerate : float
            sampling rate of the signal, in Hz, above 0

        Example
        -------
        >>> fb = aubio.filterbank(n_filters=100, win_s=2048)
        >>> samplerate = 44100; freqs = np.linspace(0, 20200, 102)
        >>> fb.set_triangle_bands(aubio.fvec(freqs), samplerate)
        """
        cdef fvec_t edges
        cdef uint_t err
        cdef smpl_t rate = as_float(
            samplerate, "filterbank.set_triangle_bands()", "samplerate")
        with cython.critical_section(self):
            array = input_of_any_length(
                freqs, "filterbank.set_triangle_bands() argument 'freqs'")
            point_at(array, &edges)
            begin()
            err = aubio_filterbank_set_triangle_bands(self.o, &edges, rate)
        refused(err, "filterbank.set_triangle_bands()")

    def set_mel_coeffs(self, samplerate, fmin, fmax, /):
        """Make the filters triangles, as :meth:`set_triangle_bands` does, that are spaced
        evenly on Slaney's mel scale, which :func:`hztomel` converts to.

        For what it doesn't take, ValueError is raised, and the filters stay as they were.

        Parameters
        ----------
        samplerate : float
            sampling rate of the signal, in Hz, above 0
        fmin : float
            where the first filter begins, in Hz, 0 or more
        fmax : float
            where the last filter ends, in Hz, above `fmin`. 0 stands for
            `samplerate / 2`. With a higher one, the filters are spaced up to it, and
            their edges above `samplerate / 2` are moved down to that, with a warning if
            these are several.
        """
        set_mel(
            self, aubio_filterbank_set_mel_coeffs, samplerate, fmin, fmax,
            "filterbank.set_mel_coeffs()")

    def set_mel_coeffs_htk(self, samplerate, fmin, fmax, /):
        """Make filters that are spaced evenly on the mel scale of HTK, which
        :func:`hztomel` converts to with `htk=True`. The arguments are those of
        :meth:`set_mel_coeffs`."""
        set_mel(
            self, aubio_filterbank_set_mel_coeffs_htk, samplerate, fmin, fmax,
            "filterbank.set_mel_coeffs_htk()")

    def set_mel_coeffs_slaney(self, samplerate, /):
        """Make the 40 filters of Malcolm Slaney's Auditory Toolbox, from 133 to 6854 Hz:
        `n_filters` should be 40.

        `set_mel_coeffs(samplerate, 400 / 3, 6853.84)` gives about the same.

        Parameters
        ----------
        samplerate : float
            sampling rate of the signal, in Hz, above 0

        References
        ----------
        Malcolm Slaney, `Auditory Toolbox Version 2, Technical Report #1998-010
        <https://engineering.purdue.edu/~malcolm/interval/1998-010/>`_
        """
        set_float(
            self, self.o, aubio_filterbank_set_mel_coeffs_slaney, samplerate,
            "filterbank.set_mel_coeffs_slaney()", "samplerate")

    def get_coeffs(self):
        """A copy of the coefficients: a new array of shape
        `(n_filters, win_s // 2 + 1)`."""
        cdef const fmat_t *coeffs
        cdef uint_t i
        # before the section, as making it can let other threads in
        cdef cnp.ndarray array = new_matrix(self.coeffs.height, self.coeffs.length)
        with cython.critical_section(self):
            coeffs = aubio_filterbank_peek_coeffs(self.o)
            for i in range(coeffs.height):
                memcpy(cnp.PyArray_GETPTR1(array, i), coeffs.data[i],
                       coeffs.length * sizeof(smpl_t))
        return array

    def set_coeffs(self, coeffs, /):
        """Copy the coefficients from an array of shape `(n_filters, win_s // 2 + 1)`."""
        cdef uint_t err
        with cython.critical_section(self):
            array = input_matrix(
                coeffs, "filterbank.set_coeffs() argument 'coeffs'", &self.coeffs)
            begin()
            err = aubio_filterbank_set_coeffs(self.o, &self.coeffs)
        refused(err, "filterbank.set_coeffs()")

    def set_power(self, power, /):
        """Raise the magnitudes of the spectrum to this power before they are multiplied
        by the coefficients: 1 by default. Raises ValueError if it is not finite."""
        set_float(
            self, self.o, aubio_filterbank_set_power, power, "filterbank.set_power()",
            "power")

    def get_power(self):
        """The power that the magnitudes are raised to."""
        with cython.critical_section(self):
            return aubio_filterbank_get_power(self.o)

    def set_norm(self, norm, /):
        """Set whether filters are made with an area of 1 over the frequency in Hz (1, the
        default) or with a peak of 1 (0). Raises ValueError for any other number.

        Call this before the methods that make filters: those that are made stay as they
        are. :meth:`set_coeffs` takes no notice of it."""
        set_float(
            self, self.o, aubio_filterbank_set_norm, norm, "filterbank.set_norm()",
            "norm")

    def get_norm(self):
        """1 if filters are made with an area of 1, 0 if with a peak of 1: see
        :meth:`set_norm`."""
        with cython.critical_section(self):
            return aubio_filterbank_get_norm(self.o)


cdef int set_mel(
        filterbank self,
        uint_t (*setter)(aubio_filterbank_t *, smpl_t, smpl_t, smpl_t) noexcept nogil,
        samplerate, fmin, fmax, str called) except -1:
    cdef uint_t err
    cdef smpl_t rate = as_float(samplerate, called, "samplerate")
    cdef smpl_t lowest = as_float(fmin, called, "fmin")
    cdef smpl_t highest = as_float(fmax, called, "fmax")
    with cython.critical_section(self):
        begin()
        err = setter(self.o, rate, lowest, highest)
    return refused(err, called)
