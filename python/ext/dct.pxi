@cython.final
@cython.no_gc
cdef class dct:
    """dct(size=1024)\n--\n
    Compute Discrete Cosine Transforms of type II.

    A call takes `size` samples and returns as many coefficients, with orthonormal
    scaling. The next call writes into the same array.

    Parameters
    ----------
    size : int
        size of the DCT to compute

    Example
    -------
    >>> d = aubio.dct(16)
    >>> d.size
    16
    >>> x = aubio.fvec(np.ones(d.size))
    >>> d(x)
    array([4., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0.],
          dtype=float32)
    >>> d.rdo(d(x))
    array([1., 1., 1., 1., 1., 1., 1., 1., 1., 1., 1., 1., 1., 1., 1., 1.],
          dtype=float32)

    References
    ----------
    `DCT-II in Discrete Cosine Transform
    <https://en.wikipedia.org/wiki/Discrete_cosine_transform#DCT-II>`_
    on Wikipedia.
    """
    cdef aubio_dct_t *o  # the same from __cinit__ to __dealloc__
    cdef bint _init_ran
    cdef cnp.ndarray coefficients, signal
    cdef uint_t _size

    def __cinit__(self, *args, **kwargs):
        self._size = only_size(args, kwargs, "dct()", "size", 1024)
        begin()
        self.o = new_aubio_dct(self._size)
        made(self.o is not NULL, "dct")
        self.coefficients = new_vector(self._size)
        self.signal = new_vector(self._size)

    def __init__(self, *args, **kwargs):
        only_init(&self._init_ran, "dct")

    def __dealloc__(self):
        del_aubio_dct(self.o)

    @property
    def size(self):
        """int: Size of the DCT, in samples."""
        return self._size

    def __call__(self, *args, **kwargs):
        return from_samples(
            self, self.o, aubio_dct_do, only_argument(args, kwargs, "dct", "input"),
            "input of dct", self._size, self.coefficients, self._size)

    def rdo(self, input, /):
        """Compute the inverse DCT, of type III.

        Parameters
        ----------
        input : fvec
            `size` coefficients

        Returns
        -------
        fvec
            their signal, of shape `(size,)`. The next call of `rdo` writes into the
            same array.
        """
        return from_samples(
            self, self.o, aubio_dct_rdo, input, "dct.rdo() argument 'input'",
            self._size, self.signal, self._size)
