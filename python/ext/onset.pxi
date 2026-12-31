# The pattern for the other classes. CONTRIBUTING.md, "Writing the Python module",
# has the rules, and shared.pxi what every class does.

@cython.final
@cython.no_gc
cdef class onset:
    """onset(method='default', buf_size=1024, hop_size=512, samplerate=44100)\n--\n
    Onset detection object. `method` is one of the onset novelty functions
    of :class:`specdesc`, or `default`, which is `hfc`.

    A call takes the next `hop_size` samples and returns an array of one value:
    0 if there is no onset in them, which :meth:`is_onset` tells too, or a value
    above 0. The next call writes into the same array. If a sample is NaN, infinite or
    beyond 1e10, the whole hop is read as silence. :meth:`get_last` gives the
    time of the onset.

    Some methods measure each sound against the loudest of the last seconds or
    minutes: `specdiff`, `complex`, `mkl`, `specflux` and `phase`. For 10 s and more they
    miss onsets of a song that is 20 to 30 dB quieter than the one before, and `kl` does
    for a second or two, so call :meth:`reset` between the two.

    `set_low_latency(1)` makes the peak picker report each onset on the
    hop of its peak instead of two hops later, after librosa's peak_pick
    with no frame after the current one. It also sets the threshold and
    the delay to the method's defaults for that mode and window, so call
    it before `set_threshold`. With `hfc` and `complex`, a weaker hit within
    half a window of another can be missed: it is taken for the tail of the
    first. The mode is on by default for every method but `energy`;
    `set_low_latency(0)` goes back to the default picker.
    """
    cdef aubio_onset_t *o  # the same from __cinit__ to __dealloc__
    cdef bint _init_ran
    cdef cnp.ndarray out
    cdef bytes _method
    cdef uint_t _buf_size, _hop_size, _samplerate

    def __cinit__(self, *args, **kwargs):
        self._method, self._buf_size, self._hop_size, self._samplerate = (
            method_and_sizes(args, kwargs, "onset()"))
        cdef const char *method = self._method
        begin()
        self.o = new_aubio_onset(
            method, self._buf_size, self._hop_size, self._samplerate)
        made(self.o is not NULL, "onset")
        self.out = new_vector(1)

    def __init__(self, *args, **kwargs):
        only_init(&self._init_ran, "onset")

    def __dealloc__(self):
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

    def __call__(self, *args, **kwargs):
        return from_samples(
            self, self.o, aubio_onset_do, only_argument(args, kwargs, "onset", "input"),
            "input of onset", self._hop_size, self.out, 1)

    def is_onset(self):
        """Whether the last call found an onset in its hop: its output[0] is not
        0. get_last() gives the onset's time."""
        with cython.critical_section(self):
            return output_value(self.out, 0) != 0

    def get_last(self):
        """Time of the last onset, in samples since the first call. Before the
        first onset this is 0.

        It starts from 0 again after 2^32 samples (27 hours at 44100 Hz);
        get_last_s() and get_last_ms() don't."""
        with cython.critical_section(self):
            return aubio_onset_get_last(self.o)

    def get_last_s(self):
        """Time of the last onset, in seconds. Before the first onset this is 0."""
        with cython.critical_section(self):
            return aubio_onset_get_last_s(self.o)

    def get_last_ms(self):
        """Time of the last onset, in milliseconds. Before the first onset this is
        0."""
        with cython.critical_section(self):
            return aubio_onset_get_last_ms(self.o)

    def set_awhitening(self, enable, /):
        """Switch adaptive whitening of the spectrum off (0) or on (any other value)."""
        set_count(
            self, self.o, aubio_onset_set_awhitening, enable, "onset.set_awhitening()",
            "enable")

    def get_awhitening(self):
        """1 if adaptive whitening is on, 0 if not."""
        with cython.critical_section(self):
            return aubio_onset_get_awhitening(self.o)

    def set_compression(self, lambda_, /):
        """Compress the spectrum by this logarithmic factor, 0 for not at all.
        Factors above 2^64 count as 2^64. Raises ValueError if it is negative or
        not finite."""
        set_float(
            self, self.o, aubio_onset_set_compression, lambda_,
            "onset.set_compression()", "lambda_")

    def get_compression(self):
        """The logarithmic compression factor, 0 if there is no compression."""
        with cython.critical_section(self):
            return aubio_onset_get_compression(self.o)

    def set_silence(self, silence, /):
        """Report no onsets while the sound stays below this level, in dB. Raises
        ValueError if it is not finite."""
        set_float(
            self, self.o, aubio_onset_set_silence, silence, "onset.set_silence()",
            "silence")

    def get_silence(self):
        """The silence threshold, in dB."""
        with cython.critical_section(self):
            return aubio_onset_get_silence(self.o)

    def get_descriptor(self):
        """Value of the onset novelty function for the last call."""
        with cython.critical_section(self):
            return aubio_onset_get_descriptor(self.o)

    def get_thresholded_descriptor(self):
        """Value of the onset novelty function after the peak picker's threshold."""
        with cython.critical_section(self):
            return aubio_onset_get_thresholded_descriptor(self.o)

    def reset(self):
        """Forget the sound so far, to start on another song without making a new object:
        this one then gives what a new one with the same settings gives, and counts the
        time from 0. All settings stay, and nothing is allocated.

        Call it when a new song starts. Where adaptive whitening is on, as it is by
        default with `complex`, `mkl`, `kl` and `specflux`, a quiet song after a much
        louder one gives few onsets or none until the whitening has forgotten the loud
        one: see get_awhitening(). That can take 10 seconds and more, but only a second or
        two with `kl`.

        The array that the last call returned is set to 0, so is_onset() is False.
        Raises ValueError if that array was resized or made read-only: then nothing is
        reset."""
        start_again(self, self.o, aubio_onset_reset, self.out, 1)

    def set_threshold(self, threshold, /):
        """Set the peak picker's threshold: a higher one gives fewer onsets.
        Raises ValueError if it is not finite."""
        set_float(
            self, self.o, aubio_onset_set_threshold, threshold, "onset.set_threshold()",
            "threshold")

    def get_threshold(self):
        """The peak picker's threshold."""
        with cython.critical_section(self):
            return aubio_onset_get_threshold(self.o)

    def set_minioi(self, minioi, /):
        """Set the minimum time between two onsets, in samples."""
        set_count(
            self, self.o, aubio_onset_set_minioi, minioi, "onset.set_minioi()",
            "minioi")

    def set_minioi_s(self, minioi, /):
        """Set the minimum time between two onsets, in seconds. Raises ValueError if it is
        negative, not finite or, in samples, over 32 bits."""
        set_float(
            self, self.o, aubio_onset_set_minioi_s, minioi, "onset.set_minioi_s()",
            "minioi")

    def set_minioi_ms(self, minioi, /):
        """Set the minimum time between two onsets, in milliseconds. Raises
        ValueError if it is negative, not finite or, in samples, over 32 bits."""
        set_float(
            self, self.o, aubio_onset_set_minioi_ms, minioi, "onset.set_minioi_ms()",
            "minioi")

    def get_minioi(self):
        """The minimum time between two onsets, in samples."""
        with cython.critical_section(self):
            return aubio_onset_get_minioi(self.o)

    def get_minioi_s(self):
        """The minimum time between two onsets, in seconds."""
        with cython.critical_section(self):
            return aubio_onset_get_minioi_s(self.o)

    def get_minioi_ms(self):
        """The minimum time between two onsets, in milliseconds."""
        with cython.critical_section(self):
            return aubio_onset_get_minioi_ms(self.o)

    def set_delay(self, delay, /):
        """Set how much is taken off the time of each onset, in samples, for the
        time that it takes to find one."""
        set_count(
            self, self.o, aubio_onset_set_delay, delay, "onset.set_delay()", "delay")

    def set_delay_s(self, delay, /):
        """Set how much is taken off the time of each onset, in seconds. Raises
        ValueError if it is negative, not finite or, in samples, over 32 bits."""
        set_float(
            self, self.o, aubio_onset_set_delay_s, delay, "onset.set_delay_s()",
            "delay")

    def set_delay_ms(self, delay, /):
        """Set how much is taken off the time of each onset, in milliseconds. Raises
        ValueError if it is negative, not finite or, in samples, over 32 bits."""
        set_float(
            self, self.o, aubio_onset_set_delay_ms, delay, "onset.set_delay_ms()",
            "delay")

    def get_delay(self):
        """What is taken off the time of each onset, in samples."""
        with cython.critical_section(self):
            return aubio_onset_get_delay(self.o)

    def get_delay_s(self):
        """What is taken off the time of each onset, in seconds."""
        with cython.critical_section(self):
            return aubio_onset_get_delay_s(self.o)

    def get_delay_ms(self):
        """What is taken off the time of each onset, in milliseconds."""
        with cython.critical_section(self):
            return aubio_onset_get_delay_ms(self.o)

    def set_low_latency(self, enable, /):
        """Report each onset on the hop of its peak (1), or two hops later (0).

        A change also sets the threshold and the delay to the defaults of the
        method, so call this before set_threshold() and set_delay()."""
        set_count(
            self, self.o, aubio_onset_set_low_latency, enable,
            "onset.set_low_latency()", "enable")

    def get_low_latency(self):
        """1 if the low-latency peak picker is on, 0 if not."""
        with cython.critical_section(self):
            return aubio_onset_get_low_latency(self.o)

    def set_default_parameters(self, onset_mode, /):
        """Set all settings to the defaults of this onset novelty function. The one
        that the object computes stays the same. For an unknown name, ValueError
        is raised, and no setting changes."""
        set_text(
            self, self.o, aubio_onset_set_default_parameters, onset_mode,
            "onset.set_default_parameters()", "onset_mode")
