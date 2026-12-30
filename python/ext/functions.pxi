# The functions of the module, and its ufuncs. shared.pxi, convert.pxi and messages.pxi
# have what they use.

cdef extern from "numpy/arrayobject.h":
    object PyArray_View(cnp.ndarray, void *dtype, void *type)

# Functions of the C library with the same type: the C compiler can't tell when one is in
# the place of another. test_functions.py does.
ctypedef smpl_t (*level_t)(const fvec_t *) noexcept nogil
ctypedef smpl_t (*conversion_t)(smpl_t) noexcept nogil
ctypedef smpl_t (*bin_conversion_t)(
    smpl_t x, smpl_t samplerate, smpl_t fftsize) noexcept nogil


# ------------------------------------------------------------------- windows


def window(window_type, size, /):
    """Create a window of length `size`. `window_type` should be one
    of the following:

    - `default` (same as `hanningz`).
    - `ones`
    - `rectangle`
    - `hamming`
    - `hanning`
    - `hanningz` [1]_
    - `blackman`
    - `blackman_harris`
    - `gaussian`
    - `welch`
    - `parzen`

    Raises ValueError for another `window_type`, or a `size` of 0 or less.

    Parameters
    ----------
    window_type : str
        Type of window.
    size : int
        Length of window.

    Returns
    -------
    fvec
        Array of shape `(size,)` containing the new window.

    See Also
    --------
    pvoc, fft

    Examples
    --------

    Compute a zero-phase Hann window on `1024` points:

    >>> w = aubio.window('hanningz', 1024)
    >>> w.shape, w.dtype
    ((1024,), dtype('float32'))
    >>> float(w[0]), float(w[512])
    (0.0, 1.0)

    Plot different window types with `matplotlib <https://matplotlib.org/>`_:

    >>> import matplotlib.pyplot as plt
    >>> modes = ['default', 'ones', 'rectangle', 'hamming', 'hanning',
    ...          'hanningz', 'blackman', 'blackman_harris', 'gaussian',
    ...          'welch', 'parzen']; n = 2048
    >>> for m in modes: _ = plt.plot(aubio.window(m, n), label=m)
    ...
    >>> _ = plt.legend()
    >>> plt.show()

    Note
    ----
    The following examples contain the equivalent source code to compute
    each type of window with `NumPy <https://numpy.org>`_:

    >>> n = 1024; x = np.arange(n, dtype=aubio.float_type)
    >>> ones = np.ones(n).astype(aubio.float_type)
    >>> rectangle = 0.5 * ones
    >>> hanning = 0.5 - 0.5 * np.cos(2 * np.pi * x / n)
    >>> hanningz = 0.5 * (1 - np.cos(2 * np.pi * x / n))
    >>> hamming = 0.54 - 0.46 * np.cos(2 * np.pi * x / n)
    >>> blackman = 0.42 \\
    ...          - 0.50 * np.cos(2 * np.pi * x / (n - 1)) \\
    ...          + 0.08 * np.cos(4 * np.pi * x / (n - 1))
    >>> blackman_harris = 0.35875 \\
    ...       - 0.48829 * np.cos(2 * np.pi * x / (n - 1)) \\
    ...       + 0.14128 * np.cos(4 * np.pi * x / (n - 1)) \\
    ...       - 0.01168 * np.cos(6 * np.pi * x / (n - 1))
    >>> gaussian = np.exp( - 0.5 * ((x - 0.5 * (n - 1)) \\
    ...                            / (0.25 * (n - 1)) )**2 )
    >>> welch = 1 - ((2 * x - n) / (n + 1))**2
    >>> parzen = 1 - np.abs((2 * x - n) / (n + 1))
    >>> default = hanningz

    References
    ----------
    .. [1] Amalia de Götzen, Nicolas Bernardini, and Daniel Arfib. Traditional
       (?) implementations of a phase vocoder: the tricks of the trade.
       In *Proceedings of the International Conference on Digital Audio
       Effects* (DAFx-00), pages 37–44, University of Verona, Italy, 2000.
       (`online version <https://www.cs.princeton.edu/courses/archive/spr09/cos325/Bernardini.pdf>`_).
    """
    cdef uint_t err
    cdef fvec_t values
    cdef bytes encoded = as_text(window_type, "window()", "window_type")
    cdef const char *kind = encoded
    cdef uint_t length = as_length(size, "window()", "size")
    cdef cnp.ndarray array = new_vector(length)
    point_at(array, &values)
    begin()
    err = fvec_set_window(&values, kind)
    refused(err, "window()")
    return array


# ------------------------------------------- from an array to a number, or in place


cdef cnp.ndarray an_input(x, str what, fvec_t *vec):
    """input_vector() for one of any length: keep what this returns until aubio is
    done."""
    cdef cnp.ndarray a = input_of_any_length(x, what)
    point_at(a, vec)
    return a


cdef double level_of(x, str what, level_t measure) except? -1:
    cdef fvec_t samples
    array = an_input(x, what, &samples)
    return measure(&samples)


def level_lin(x, /):
    """Compute sound pressure level of `x`, on a linear scale.

    Parameters
    ----------
    x : fvec
        input vector

    Returns
    -------
    float
        Linear level of `x`.

    Example
    -------

    >>> aubio.level_lin(aubio.fvec(np.ones(1024)))
    1.0

    Note
    ----
    Computed as the average of the squared amplitudes:

    .. math:: L = \\frac {\\sum_{n=0}^{N-1} {x_n}^2} {N}

    See Also
    --------
    db_spl, silence_detection, level_detection
    """
    return level_of(x, "level_lin() argument 'x'", aubio_level_lin)


def db_spl(x, /):
    """Compute Sound Pressure Level (SPL) of `x`, in dB.

    Parameters
    ----------
    x : fvec
        input vector

    Returns
    -------
    float
        Level of `x`, in dB SPL: minus infinity if all of it is 0.

    Example
    -------

    >>> aubio.db_spl(aubio.fvec(np.ones(1024)))
    0.0
    >>> round(aubio.db_spl(0.7*aubio.fvec(np.ones(32))), 4)
    -3.098

    Note
    ----
    Computed as ten times the `log10` of :py:func:`level_lin`:

    .. math::

       {SPL}_{dB} = 10 \\log_{10}{\\frac {\\sum_{n=0}^{N-1}{x_n}^2} {N}}

    This quantity is often incorrectly called 'loudness'.

    See Also
    --------
    level_lin, silence_detection, level_detection
    """
    return level_of(x, "db_spl() argument 'x'", aubio_db_spl)


def silence_detection(vec, level, /):
    """Check if level of `vec`, in dB SPL, is under a given threshold.

    Parameters
    ----------
    vec : fvec
        input vector
    level : float
        level threshold, in dB SPL

    Returns
    -------
    int
        `1` if level of `vec`, in dB SPL, is under `level`,
        `0` otherwise.

    Examples
    --------

    >>> aubio.silence_detection(aubio.fvec(32), -100.)
    1
    >>> aubio.silence_detection(aubio.fvec(np.ones(32)), 0.)
    0

    See Also
    --------
    level_detection, db_spl, level_lin
    """
    cdef fvec_t samples
    cdef smpl_t threshold = as_double(level, "silence_detection()", "level")
    array = an_input(vec, "silence_detection() argument 'vec'", &samples)
    return aubio_silence_detection(&samples, threshold)


def level_detection(vec, level, /):
    """Compute the level of `vec`, in dB SPL, if it is not under a given threshold.

    Parameters
    ----------
    vec : fvec
        input vector
    level : float
        level threshold, in dB SPL

    Returns
    -------
    float
        `1.0` if level of `vec` in dB SPL is under `level`,
        `db_spl(vec)` otherwise.

    Example
    -------

    >>> aubio.level_detection(0.7*aubio.fvec(np.ones(1024)), -3.)
    1.0
    >>> round(aubio.level_detection(0.7*aubio.fvec(np.ones(1024)), -4.), 3)
    -3.098

    See Also
    --------
    silence_detection, db_spl, level_lin
    """
    cdef fvec_t samples
    cdef smpl_t threshold = as_double(level, "level_detection()", "level")
    array = an_input(vec, "level_detection() argument 'vec'", &samples)
    return aubio_level_detection(&samples, threshold)


def alpha_norm(vec, alpha, /):
    """Compute `alpha` normalization factor of vector `vec`.

    Parameters
    ----------
    vec : fvec
        input vector
    alpha : float
        norm factor

    Returns
    -------
    float
        p-norm of the input vector, where `p=alpha`

    Example
    -------

    >>> a = aubio.fvec(np.arange(10)); alpha = 2
    >>> round(aubio.alpha_norm(a, alpha), 4)
    5.3385
    >>> round(float((sum(a**alpha) / len(a))**(1. / alpha)), 4)
    5.3385

    Note
    ----
    Computed as:

    .. math::
      l_{\\alpha} =
           \\left(\\frac{\\sum_{n=0}^{N-1}{|x_n|^{\\alpha}}}{N}\\right)^{1/\\alpha}
    """
    cdef fvec_t samples
    cdef smpl_t p = as_double(alpha, "alpha_norm()", "alpha")
    array = an_input(vec, "alpha_norm() argument 'vec'", &samples)
    return fvec_alpha_norm(&samples, p)


def zero_crossing_rate(vec, /):
    """Compute zero-crossing rate of `vec`.

    Parameters
    ----------
    vec : fvec
        input vector

    Returns
    -------
    float
        Zero-crossing rate.

    Example
    -------

    >>> a = np.linspace(-1., 1., 1000, dtype=aubio.float_type)
    >>> round(aubio.zero_crossing_rate(a), 6), 1/1000
    (0.001, 0.001)
    """
    cdef fvec_t samples
    array = an_input(vec, "zero_crossing_rate() argument 'vec'", &samples)
    return aubio_zero_crossing_rate(&samples)


cdef object changed(x, str what, void (*change)(fvec_t *) noexcept nogil):
    """x, with new values. What this returns is a view of it: a plain array of its own,
    which keeps x alive."""
    cdef fvec_t values
    cdef cnp.ndarray a = writable_vector(x, what, &values)
    check_any_length(a, what)
    change(&values)
    return PyArray_View(a, NULL, <void *>cnp.ndarray)


def min_removal(vec, /):
    """Remove the minimum value of a vector to each of its element.

    Modifies the input vector in-place and returns a view of it.

    Parameters
    ----------
    vec : fvec
        input vector

    Returns
    -------
    fvec
        modified input vector

    Example
    -------

    >>> aubio.min_removal(aubio.fvec(np.arange(1,4)))
    array([0., 1., 2.], dtype=float32)
    """
    return changed(vec, "min_removal() argument 'vec'", fvec_min_removal)


def shift(vec, /):
    """Swap left and right partitions of a vector, in-place.

    Parameters
    ----------
    vec : fvec
        input vector to shift

    Returns
    -------
    fvec
        The swapped vector, a view of the input.

    Notes
    -----
    The input vector is also modified.

    For a vector of length N, the partition is split at index N - N//2.

    Example
    -------

    >>> aubio.shift(aubio.fvec(np.arange(3)))
    array([2., 0., 1.], dtype=float32)

    See Also
    --------
    ishift
    """
    return changed(vec, "shift() argument 'vec'", fvec_shift)


def ishift(vec, /):
    """Swap right and left partitions of a vector, in-place.

    Parameters
    ----------
    vec : fvec
        input vector to shift

    Returns
    -------
    fvec
        The swapped vector, a view of the input.

    Notes
    -----
    The input vector is also modified.

    Unlike with :py:func:`shift`, the partition is split at index N//2.

    Example
    -------

    >>> aubio.ishift(aubio.fvec(np.arange(3)))
    array([1., 2., 0.], dtype=float32)

    See Also
    --------
    shift
    """
    return changed(vec, "ishift() argument 'vec'", fvec_ishift)


# ------------------------------------------- frequencies, notes, mels and bins


# A number gives a float. A numpy array gives a new array of float_type with the same
# shape, whose values are those that each number would give. These are no ufuncs, which
# would give numpy.float64 for a number and an array of float64 for one of float64, and
# would tell aubio's warnings in the middle of the work.

cdef struct conversion_of_bins:
    bin_conversion_t convert
    smpl_t samplerate
    smpl_t fftsize


cdef inline smpl_t convert_one(
        double x, conversion_t convert, const conversion_of_bins *bins) noexcept nogil:
    """with one of the two, the other is NULL"""
    if bins is not NULL:
        return bins.convert(<smpl_t>x, bins.samplerate, bins.fftsize)
    return convert(<smpl_t>x)


cdef object converted(x, conversion_t convert, const conversion_of_bins *bins=NULL):
    """x is what as_numbers() gave."""
    cdef double value
    cdef cnp.npy_intp i
    cdef cnp.ndarray numbers, results
    cdef const double *given
    cdef smpl_t *result
    if isinstance(x, float):
        value = x
        begin()
        value = convert_one(value, convert, bins)
        done(RuntimeError)
        return value
    numbers = x
    results = cnp.PyArray_EMPTY(
        cnp.PyArray_NDIM(numbers), cnp.PyArray_DIMS(numbers), SMPL_TYPE, 0)
    given = <const double *>cnp.PyArray_DATA(numbers)
    result = <smpl_t *>cnp.PyArray_DATA(results)
    begin()
    for i in range(cnp.PyArray_SIZE(numbers)):
        result[i] = convert_one(given[i], convert, bins)
    done(RuntimeError)
    return results


def hztomel(f, htk=False):
    """Convert from frequency to mel scale.

    A frequency below 0 gives 0, with a warning.

    Parameters
    ----------
    f : float or numpy.ndarray
        input frequency, in Hz, or an array of them
    htk : bool
        if `True`, use Htk mel scale instead of Slaney.

    Returns
    -------
    float or numpy.ndarray
        output mel: for an array, a new one of :data:`float_type` with the same shape

    Example
    -------

    >>> aubio.hztomel(1000), round(aubio.hztomel(2000, htk=True), 1)
    (15.0, 1521.4)
    >>> aubio.hztomel(np.array([[0, 200], [400, 1000]]))
    array([[ 0.,  3.],
           [ 6., 15.]], dtype=float32)

    See Also
    --------
    meltohz, mel_frequencies
    """
    f = as_numbers(f, "hztomel()", "f")
    return converted(f, aubio_hztomel_htk if htk else aubio_hztomel)


def meltohz(m, htk=False):
    """Convert from mel scale to frequency.

    A mel below 0 gives 0, with a warning.

    Parameters
    ----------
    m : float or numpy.ndarray
        input mel, or an array of them
    htk : bool
        if `True`, use Htk mel scale instead of Slaney.

    Returns
    -------
    float or numpy.ndarray
        output frequency, in Hz: for an array, a new one of :data:`float_type` with the
        same shape

    Example
    -------

    >>> aubio.meltohz(3), round(aubio.meltohz(1500, htk=True), 1)
    (200.0, 1949.3)

    See Also
    --------
    hztomel, mel_frequencies
    """
    m = as_numbers(m, "meltohz()", "m")
    return converted(m, aubio_meltohz_htk if htk else aubio_meltohz)


def hztomel_htk(f, /):
    """Same as `hztomel(f, htk=True)`

    See Also
    --------
    hztomel
    """
    return converted(as_numbers(f, "hztomel_htk()", "f"), aubio_hztomel_htk)


def meltohz_htk(m, /):
    """Same as `meltohz(m, htk=True)`

    See Also
    --------
    meltohz
    """
    return converted(as_numbers(m, "meltohz_htk()", "m"), aubio_meltohz_htk)


def mel_frequencies(n, fmin, fmax, htk=False):
    """Frequencies evenly spaced on the mel scale, as `librosa.mel_frequencies` gives
    them.

    With `n_filters + 2` of them, these are the edges and centres of the bands that
    :meth:`filterbank.set_mel_coeffs` makes from the same `fmin` and `fmax`, and with
    `htk` those of :meth:`filterbank.set_mel_coeffs_htk`: filter `i` begins at
    `freqs[i]`, has its peak at `freqs[i + 1]` and ends at `freqs[i + 2]`. That holds
    for frequencies up to half the sampling rate: those methods cut what is above it.

    Raises ValueError if `n` is 0 or less, if `fmin` or `fmax` is below 0 or not finite,
    or if `fmin` isn't below `fmax`. An `fmax` of 0 has no meaning of its own here.

    Parameters
    ----------
    n : int
        how many. With one, it is `fmin`
    fmin : float
        the first frequency, in Hz
    fmax : float
        the last frequency, in Hz
    htk : bool
        if `True`, use Htk mel scale instead of Slaney.

    Returns
    -------
    fvec
        the frequencies, in Hz. The first and the last one can differ from `fmin` and
        `fmax` by rounding, so the last one can be a little above `fmax`.

    Example
    -------

    The centres of 4 mel bands:

    >>> aubio.mel_frequencies(4 + 2, 0, 1000)[1:-1].round(1)
    array([200., 400., 600., 800.], dtype=float32)

    See Also
    --------
    hztomel, meltohz
    """
    cdef uint_t err
    cdef fvec_t freqs
    cdef str called = "mel_frequencies()"
    cdef uint_t count = as_length(n, called, "n")
    cdef smpl_t first = as_float(fmin, called, "fmin")
    cdef smpl_t last = as_float(fmax, called, "fmax")
    cdef bint use_htk = htk
    cdef cnp.ndarray array = new_vector(count)
    point_at(array, &freqs)
    begin()
    err = aubio_mel_frequencies(&freqs, first, last, use_htk)
    refused(err, called)
    return array


cdef object with_bins(
        x, samplerate, fftsize, str called, str name, bin_conversion_t convert):
    cdef conversion_of_bins bins
    x = as_numbers(x, called, name)
    bins.convert = convert
    bins.samplerate = as_double(samplerate, called, "samplerate")
    bins.fftsize = as_double(fftsize, called, "fftsize")
    return converted(x, NULL, &bins)


def bintomidi(fftbin, samplerate, fftsize, /):
    """Convert FFT bin to frequency in midi note, given the sampling rate
    and the size of the FFT.

    Parameters
    ----------
    fftbin : float or numpy.ndarray
        input frequency bin, or an array of them
    samplerate : float
        sampling rate of the signal
    fftsize : float
        size of the FFT

    Returns
    -------
    float or numpy.ndarray
        Frequency converted to midi note, as by :py:func:`freqtomidi`.
        For an array, a new one of :data:`float_type` with the same shape.

    Example
    -------

    >>> round(aubio.bintomidi(10, 44100, 1024), 4)
    68.6287
    """
    return with_bins(
        fftbin, samplerate, fftsize, "bintomidi()", "fftbin", aubio_bintomidi)


def miditobin(midi, samplerate, fftsize, /):
    """Convert frequency in midi note to FFT bin, given the sampling rate
    and the size of the FFT.

    Parameters
    ----------
    midi : float or numpy.ndarray
        input frequency, in midi note, or an array of them
    samplerate : float
        sampling rate of the signal
    fftsize : float
        size of the FFT

    Returns
    -------
    float or numpy.ndarray
        Frequency converted to FFT bin: 0 for a note above 140.
        For an array, a new one of :data:`float_type` with the same shape.

    Examples
    --------

    >>> round(aubio.miditobin(69, 44100, 1024), 4)
    10.2168
    >>> round(aubio.miditobin(75.08, 32000, 512), 4)
    10.0022
    """
    return with_bins(
        midi, samplerate, fftsize, "miditobin()", "midi", aubio_miditobin)


def bintofreq(fftbin, samplerate, fftsize, /):
    """Convert FFT bin to frequency in Hz, given the sampling rate
    and the size of the FFT.

    Parameters
    ----------
    fftbin : float or numpy.ndarray
        input frequency bin, or an array of them
    samplerate : float
        sampling rate of the signal
    fftsize : float
        size of the FFT

    Returns
    -------
    float or numpy.ndarray
        Frequency converted to Hz: 0 for a bin below 0.
        For an array, a new one of :data:`float_type` with the same shape.

    Example
    -------

    >>> aubio.bintofreq(10, 44100, 1024)
    430.6640625
    """
    return with_bins(
        fftbin, samplerate, fftsize, "bintofreq()", "fftbin", aubio_bintofreq)


def freqtobin(freq, samplerate, fftsize, /):
    """Convert frequency in Hz to FFT bin, given the sampling rate
    and the size of the FFT.

    Parameters
    ----------
    freq : float or numpy.ndarray
        input frequency, in Hz, or an array of them
    samplerate : float
        sampling rate of the signal
    fftsize : float
        size of the FFT

    Returns
    -------
    float or numpy.ndarray
        Frequency converted to FFT bin: 0 for a frequency below 0.
        For an array, a new one of :data:`float_type` with the same shape.

    Examples
    --------

    >>> round(aubio.freqtobin(440, 44100, 1024), 4)
    10.2168
    """
    return with_bins(
        freq, samplerate, fftsize, "freqtobin()", "freq", aubio_freqtobin)


# -------------------------------------------------------------------- ufuncs

cdef extern from "numpy/ufuncobject.h":
    # numpy's own declarations for Cython leave the consts out
    ctypedef void (*loop_t "PyUFuncGenericFunction")(
        char **args, const cnp.npy_intp *dimensions, const cnp.npy_intp *steps,
        void *data) noexcept nogil
    object PyUFunc_FromFuncAndData(
        loop_t *loops, void **data, const char *types, int ntypes, int nin, int nout,
        int identity, const char *name, const char *doc, int unused)


# numpy gives these aligned values in native byte order, wherever they came from. The
# steps between them can be anything, also 0 or below.

cdef void over_floats(
        char **args, const cnp.npy_intp *dimensions, const cnp.npy_intp *steps,
        void *data) noexcept nogil:
    cdef conversion_t convert = (<conversion_t *>data)[0]
    cdef char *x = args[0]
    cdef char *y = args[1]
    cdef cnp.npy_intp i
    for i in range(dimensions[0]):
        (<float *>y)[0] = <float>convert((<float *>x)[0])
        x += steps[0]
        y += steps[1]


cdef void over_doubles(
        char **args, const cnp.npy_intp *dimensions, const cnp.npy_intp *steps,
        void *data) noexcept nogil:
    cdef conversion_t convert = (<conversion_t *>data)[0]
    cdef char *x = args[0]
    cdef char *y = args[1]
    cdef cnp.npy_intp i
    for i in range(dimensions[0]):
        (<double *>y)[0] = convert(<smpl_t>(<double *>x)[0])
        x += steps[0]
        y += steps[1]


# A ufunc keeps pointers to all of these, to its name and to its docstring.
cdef loop_t[2] ufunc_loops = [over_floats, over_doubles]
cdef char[4] ufunc_types = [
    cnp.NPY_FLOAT, cnp.NPY_FLOAT, cnp.NPY_DOUBLE, cnp.NPY_DOUBLE]
cdef conversion_t[3] ufunc_conversions
cdef void *ufunc_data[3][2]


cdef object new_ufunc(
        int which, conversion_t convert, const char *name, const char *doc):
    """numpy writes the signature before the docstring."""
    ufunc_conversions[which] = convert
    ufunc_data[which][0] = ufunc_data[which][1] = &ufunc_conversions[which]
    return PyUFunc_FromFuncAndData(
        ufunc_loops, ufunc_data[which], ufunc_types, 2, 1, 1, cnp.PyUFunc_None, name,
        doc, 0)


unwrap2pi = new_ufunc(0, aubio_unwrap2pi, b"unwrap2pi", b"""
Wrap angles to the range :math:`]-\\pi, \\pi]`.

Parameters
----------
x : numpy.ndarray
   input array

Returns
-------
numpy.ndarray
   the same angles, wrapped to :math:`]-\\pi, \\pi]`
""")

freqtomidi = new_ufunc(1, aubio_freqtomidi, b"freqtomidi", b"""
Convert frequencies in Hz to midi notes.

Parameters
----------
x : numpy.ndarray
    Array of frequencies, in Hz.

Returns
-------
numpy.ndarray
    Converted frequencies, in midi note: 0 for those below 2 Hz or above
    100000 Hz.
""")

miditofreq = new_ufunc(2, aubio_miditofreq, b"miditofreq", b"""
Convert midi notes to frequencies in Hz.

Parameters
----------
x : numpy.ndarray
    Array of frequencies, in midi note.

Returns
-------
numpy.ndarray
    Converted frequencies, in Hz: 0 for notes above 140.
""")
