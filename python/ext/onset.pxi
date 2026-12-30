# The pattern for the other classes. CONTRIBUTING.md, "Writing the Python module",
# has the rules.
#
# Converting an argument can run Python code (__index__, __float__), and so can
# copying an array. That code can call __init__, which frees the aubio object, and
# on free-threaded Python other threads get into the critical section meanwhile. So
# self.o is read after that, and nothing from there on runs Python code until aubio
# is done.

@cython.final
@cython.no_gc
cdef class onset:
    """onset(method='default', buf_size=1024, hop_size=512, samplerate=44100)\n--\n
    Onset detection object. `method` is one of the onset novelty functions
    of :class:`specdesc`, or `default`, which is `hfc`.

    A call takes the next `hop_size` samples and returns an array of one value:
    0 if there is no onset in them, which :meth:`is_onset` tells too, or a value
    above 0. The next call writes into the same array. :meth:`get_last` gives the
    time of the onset.

    `set_low_latency(1)` makes the peak picker report each onset on the
    hop of its peak instead of two hops later, after librosa's peak_pick
    with no frame after the current one. It also sets the threshold and
    the delay to the method's defaults for that mode and window, so call
    it before `set_threshold`. It is on by default for every method but
    `energy`; `set_low_latency(0)` goes back to the default picker.
    """
    __module__ = "aubio"
    cdef aubio_onset_t *o  # NULL until __init__
    cdef cnp.ndarray out
    cdef bytes _method
    cdef uint_t _buf_size, _hop_size, _samplerate

    def __cinit__(self, method="default", buf_size=1024, hop_size=512,
                  samplerate=44100):
        self._method = as_text(method)
        cdef int buf_s = as_int(buf_size)
        cdef int hop_s = as_int(hop_size)
        cdef int rate = as_int(samplerate)
        self._buf_size = or_default(
            buf_s, 1024, "can not use negative value for buf_size")
        self._hop_size = or_default(
            hop_s, 512, "can not use negative value for hop_size")
        self._samplerate = or_default(
            rate, 44100, "can not use negative value for samplerate")

    def __init__(self, *args, **kwargs):
        # __cinit__ has read the arguments. This can be called again, also while
        # another thread uses the object: that keeps what it has until the new
        # one is complete.
        cdef const char *method = self._method
        cdef aubio_onset_t *o
        begin()
        o = new_aubio_onset(method, self._buf_size, self._hop_size, self._samplerate)
        try:
            done(RuntimeError)
            if o is NULL:
                raise RuntimeError("failed creating onset")
            out = new_vector(1)
        except:
            if o is not NULL:
                del_aubio_onset(o)
            raise
        with cython.critical_section(self):
            o, self.o = self.o, o
            out, self.out = self.out, out
        if o is not NULL:
            del_aubio_onset(o)

    def __dealloc__(self):
        if self.o is not NULL:
            del_aubio_onset(self.o)

    @property
    def method(self):
        """str: The onset novelty function, as given."""
        return self._method.decode()

    @property
    def buf_size(self):
        """int: Length of the analysis window, in samples."""
        return self._buf_size

    @property
    def hop_size(self):
        """int: Number of samples that each call takes."""
        return self._hop_size

    @property
    def samplerate(self):
        """int: Sampling rate of the signal, in Hz."""
        return self._samplerate

    def __call__(self, input, /):
        cdef aubio_onset_t *o
        cdef fvec_t samples, value
        with cython.critical_section(self):
            array = input_vector(input, &samples)
            o = onset_ptr(self)
            if samples.length != self._hop_size:
                raise ValueError(f"input size of onset should be {self._hop_size},"
                                 f" not {samples.length}")
            out = self.out
            output_vector(out, 1, &value)
            begin()
            aubio_onset_do(o, &samples, &value)
        done(RuntimeError)
        return out

    def is_onset(self):
        """Whether the last call found an onset in its hop: its output[0] is not
        0. get_last() gives the onset's time."""
        with cython.critical_section(self):
            onset_ptr(self)
            return output_value(self.out, 0) != 0

    def get_last(self):
        """Time of the last onset, in samples since the first call. Before the
        first onset this is a large number of no use.

        It starts from 0 again after 2^32 samples (27 hours at 44100 Hz);
        get_last_s() and get_last_ms() don't."""
        with cython.critical_section(self):
            return aubio_onset_get_last(onset_ptr(self))

    def get_last_s(self):
        """Time of the last onset, in seconds. Before the first onset this is a
        large number of no use."""
        with cython.critical_section(self):
            return aubio_onset_get_last_s(onset_ptr(self))

    def get_last_ms(self):
        """Time of the last onset, in milliseconds. Before the first onset this is a
        large number of no use."""
        with cython.critical_section(self):
            return aubio_onset_get_last_ms(onset_ptr(self))

    def set_awhitening(self, enable, /):
        """Switch adaptive whitening of the spectrum on (1) or off (0)."""
        cdef uint_t err
        cdef uint_t value = not_negative(
            as_int(enable),
            "onset.set_awhitening: can not use negative value for enable")
        with cython.critical_section(self):
            o = onset_ptr(self)
            begin()
            err = aubio_onset_set_awhitening(o, value)
        refused(err, "error running aubio_onset_set_awhitening")

    def get_awhitening(self):
        """1 if adaptive whitening is on, 0 if not."""
        with cython.critical_section(self):
            return aubio_onset_get_awhitening(onset_ptr(self))

    def set_compression(self, smpl_t lambda_, /):
        """Compress the spectrum by this logarithmic factor, 0 for not at all.
        Factors above 2^64 count as 2^64. Raises ValueError if it is negative or
        not finite."""
        cdef uint_t err
        with cython.critical_section(self):
            o = onset_ptr(self)
            begin()
            err = aubio_onset_set_compression(o, lambda_)
        refused(err, "error running aubio_onset_set_compression")

    def get_compression(self):
        """The logarithmic compression factor, 0 if there is no compression."""
        with cython.critical_section(self):
            return aubio_onset_get_compression(onset_ptr(self))

    def set_silence(self, smpl_t silence, /):
        """Report no onsets while the sound stays below this level, in dB. Raises
        ValueError if it is not finite."""
        cdef uint_t err
        with cython.critical_section(self):
            o = onset_ptr(self)
            begin()
            err = aubio_onset_set_silence(o, silence)
        refused(err, "error running aubio_onset_set_silence")

    def get_silence(self):
        """The silence threshold, in dB."""
        with cython.critical_section(self):
            return aubio_onset_get_silence(onset_ptr(self))

    def get_descriptor(self):
        """Value of the onset novelty function for the last call."""
        with cython.critical_section(self):
            return aubio_onset_get_descriptor(onset_ptr(self))

    def get_thresholded_descriptor(self):
        """Value of the onset novelty function after the peak picker's threshold."""
        with cython.critical_section(self):
            return aubio_onset_get_thresholded_descriptor(onset_ptr(self))

    def set_threshold(self, smpl_t threshold, /):
        """Set the peak picker's threshold: a higher one gives fewer onsets.
        Raises ValueError if it is not finite."""
        cdef uint_t err
        with cython.critical_section(self):
            o = onset_ptr(self)
            begin()
            err = aubio_onset_set_threshold(o, threshold)
        refused(err, "error running aubio_onset_set_threshold")

    def get_threshold(self):
        """The peak picker's threshold."""
        with cython.critical_section(self):
            return aubio_onset_get_threshold(onset_ptr(self))

    def set_minioi(self, minioi, /):
        """Set the minimum time between two onsets, in samples."""
        cdef uint_t err
        cdef uint_t value = not_negative(
            as_int(minioi),
            "onset.set_minioi: can not use negative value for minioi")
        with cython.critical_section(self):
            o = onset_ptr(self)
            begin()
            err = aubio_onset_set_minioi(o, value)
        refused(err, "error running aubio_onset_set_minioi")

    def set_minioi_s(self, smpl_t minioi, /):
        """Set the minimum time between two onsets, in seconds. Raises ValueError if it is
        negative, not finite or, in samples, over 32 bits."""
        cdef uint_t err
        with cython.critical_section(self):
            o = onset_ptr(self)
            begin()
            err = aubio_onset_set_minioi_s(o, minioi)
        refused(err, "error running aubio_onset_set_minioi_s")

    def set_minioi_ms(self, smpl_t minioi, /):
        """Set the minimum time between two onsets, in milliseconds. Raises
        ValueError if it is negative, not finite or, in samples, over 32 bits."""
        cdef uint_t err
        with cython.critical_section(self):
            o = onset_ptr(self)
            begin()
            err = aubio_onset_set_minioi_ms(o, minioi)
        refused(err, "error running aubio_onset_set_minioi_ms")

    def get_minioi(self):
        """The minimum time between two onsets, in samples."""
        with cython.critical_section(self):
            return aubio_onset_get_minioi(onset_ptr(self))

    def get_minioi_s(self):
        """The minimum time between two onsets, in seconds."""
        with cython.critical_section(self):
            return aubio_onset_get_minioi_s(onset_ptr(self))

    def get_minioi_ms(self):
        """The minimum time between two onsets, in milliseconds."""
        with cython.critical_section(self):
            return aubio_onset_get_minioi_ms(onset_ptr(self))

    def set_delay(self, delay, /):
        """Set how much is taken off the time of each onset, in samples, for the
        time that it takes to find one."""
        cdef uint_t err
        cdef uint_t value = not_negative(
            as_int(delay),
            "onset.set_delay: can not use negative value for delay")
        with cython.critical_section(self):
            o = onset_ptr(self)
            begin()
            err = aubio_onset_set_delay(o, value)
        refused(err, "error running aubio_onset_set_delay")

    def set_delay_s(self, smpl_t delay, /):
        """Set how much is taken off the time of each onset, in seconds. Raises
        ValueError if it is negative, not finite or, in samples, over 32 bits."""
        cdef uint_t err
        with cython.critical_section(self):
            o = onset_ptr(self)
            begin()
            err = aubio_onset_set_delay_s(o, delay)
        refused(err, "error running aubio_onset_set_delay_s")

    def set_delay_ms(self, smpl_t delay, /):
        """Set how much is taken off the time of each onset, in milliseconds. Raises
        ValueError if it is negative, not finite or, in samples, over 32 bits."""
        cdef uint_t err
        with cython.critical_section(self):
            o = onset_ptr(self)
            begin()
            err = aubio_onset_set_delay_ms(o, delay)
        refused(err, "error running aubio_onset_set_delay_ms")

    def get_delay(self):
        """What is taken off the time of each onset, in samples."""
        with cython.critical_section(self):
            return aubio_onset_get_delay(onset_ptr(self))

    def get_delay_s(self):
        """What is taken off the time of each onset, in seconds."""
        with cython.critical_section(self):
            return aubio_onset_get_delay_s(onset_ptr(self))

    def get_delay_ms(self):
        """What is taken off the time of each onset, in milliseconds."""
        with cython.critical_section(self):
            return aubio_onset_get_delay_ms(onset_ptr(self))

    def set_low_latency(self, enable, /):
        """Report each onset on the hop of its peak (1), or two hops later (0).

        A change also sets the threshold and the delay to the defaults of the
        method, so call this before set_threshold() and set_delay()."""
        cdef uint_t err
        cdef uint_t value = not_negative(
            as_int(enable),
            "onset.set_low_latency: can not use negative value for enable")
        with cython.critical_section(self):
            o = onset_ptr(self)
            begin()
            err = aubio_onset_set_low_latency(o, value)
        refused(err, "error running aubio_onset_set_low_latency")

    def get_low_latency(self):
        """1 if the low-latency peak picker is on, 0 if not."""
        with cython.critical_section(self):
            return aubio_onset_get_low_latency(onset_ptr(self))

    def set_default_parameters(self, onset_mode, /):
        """Set all settings to the defaults of this onset novelty function. The one
        that the object computes stays the same. For an unknown name, general
        defaults are set, and ValueError is raised."""
        cdef uint_t err
        cdef bytes mode = as_text(onset_mode)
        cdef const char *text = mode
        with cython.critical_section(self):
            o = onset_ptr(self)
            begin()
            err = aubio_onset_set_default_parameters(o, text)
        refused(err, "error running aubio_onset_set_default_parameters")


cdef inline aubio_onset_t *onset_ptr(onset self) except NULL:
    """The aubio object, in a critical section on self."""
    if self.o is NULL:
        raise RuntimeError("aubio.onset object is not initialised")
    return self.o
