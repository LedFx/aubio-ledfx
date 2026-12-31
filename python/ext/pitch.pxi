@cython.final
@cython.no_gc
cdef class pitch:
    """pitch(method='default', buf_size=1024, hop_size=512, samplerate=44100)\n--\n
    Pitch detection.

    Supported methods: `yinfft`, `yin`, `yinfast`, `fcomb`, `mcomb`,
    `schmitt`, `specacf`, `pyinfft`, `default` (`yinfft`).

    A call takes the next `hop_size` samples and returns an array of one value, which
    :meth:`get_pitch` reads too: the pitch in the unit of :meth:`set_unit`, in Hz if
    none was set, or 0 for no pitch. The next call writes into the same array.

    A hop with NaN, infinity or a value beyond 1e10 in it is read as silence, as in
    :class:`pvoc`: it has no pitch, and counts as zeros in the window of the next.

    :meth:`set_tolerance` does nothing with `mcomb` and `pyinfft`.
    `mcomb` finds pitches from 1.5 * `samplerate` / `buf_size` Hz.

    `pyinfft` runs probabilistic YIN (pYIN) on the yin function of
    `yinfft`, and smooths the track with a hidden Markov model. It returns
    the pitch of the most likely state, rounded to a tenth of a semitone
    between C1 and C8, or 0 when that state is unvoiced, and
    :meth:`get_confidence` returns the probability that it is voiced.
    """
    cdef aubio_pitch_t *o  # the same from __cinit__ to __dealloc__
    cdef bint _init_ran
    cdef cnp.ndarray out
    cdef bytes _method
    cdef uint_t _buf_size, _hop_size, _samplerate

    def __cinit__(self, *args, **kwargs):
        self._method, self._buf_size, self._hop_size, self._samplerate = (
            method_and_sizes(args, kwargs, "pitch()"))
        cdef const char *method = self._method
        begin()
        self.o = new_aubio_pitch(
            method, self._buf_size, self._hop_size, self._samplerate)
        made(self.o is not NULL, "pitch")
        self.out = new_vector(1)

    def __init__(self, *args, **kwargs):
        only_init(&self._init_ran, "pitch")

    def __dealloc__(self):
        del_aubio_pitch(self.o)

    @property
    def method(self):
        """str: The pitch detection method, as given."""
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
            self, self.o, aubio_pitch_do, only_argument(args, kwargs, "pitch", "input"),
            "input of pitch", self._hop_size, self.out, 1)

    def get_pitch(self):
        """The pitch that the last call found, in the unit of set_unit(), or 0 for
        none: its output[0]."""
        with cython.critical_section(self):
            return output_value(self.out, 0)

    def get_confidence(self):
        """How sure the pitch of the last call is, about 0 to 1.

        With `yin`, `yinfast` and `yinfft` it is 1 minus the difference function at the
        period, with `pyinfft` the probability that there is a pitch, with `specacf`
        the height of the peak of the autocorrelation, with `fcomb` how well the peaks
        of the spectrum fit its harmonics, with `schmitt` how well the sound repeats
        after one period, and with `mcomb` how well the peaks of the spectrum fit the
        pitch. set_silence() doesn't change it: it can be high while the pitch is 0."""
        with cython.critical_section(self):
            return aubio_pitch_get_confidence(self.o)

    def reset(self):
        """Forget the sound so far, to start on another song without making a new object:
        this one then gives what a new one with the same settings gives. All settings
        stay, and nothing is allocated.

        The array that the last call returned is set to 0, so get_pitch() gives 0.
        Raises ValueError if that array was resized or made read-only: then nothing is
        reset."""
        start_again(self, self.o, aubio_pitch_reset, self.out, 1)

    def set_tolerance(self, tol, /):
        """Set how far a sound may be from a clear note. A lower tolerance gives fewer
        pitches in noise and between notes, and fewer in unclear notes. With `mcomb` and
        `pyinfft` this does nothing.

        For `yin`, `yinfast` (0.15 by default) and `yinfft` (0.85) it is the threshold
        of the difference function.

        `yin` and `yinfast` take the first dip below it, or else the lowest one, so they
        give noise a pitch too. `yinfft` finds no pitch unless the lowest dip is below
        it.

        `specacf`, `fcomb` and `schmitt` (0.5 each) find no pitch unless
        get_confidence() is above 0.6 * (1 - tol), or 0.8 * (1 - tol) with `schmitt`. So
        1 lets every pitch pass. Raises ValueError if it is not finite."""
        set_float(
            self, self.o, aubio_pitch_set_tolerance, tol, "pitch.set_tolerance()", "tol")

    def get_tolerance(self):
        """The tolerance, see set_tolerance(): 1 with the methods that have none."""
        with cython.critical_section(self):
            return aubio_pitch_get_tolerance(self.o)

    def set_unit(self, mode, /):
        """Set the unit of the pitch: `Hz` (the default, also `default`, `freq`,
        `hertz`, `Hertz` and `f0`), `midi` for a MIDI note number with a fraction,
        `cent` for 100 times that, or `bin` for the place in an FFT of `buf_size`. No
        pitch is 0 in each. For an unknown name, ValueError is raised, and the unit
        stays."""
        set_text(self, self.o, aubio_pitch_set_unit, mode, "pitch.set_unit()", "mode")

    def get_unit(self):
        """The unit of the pitch: `Hz`, `midi`, `cent` or `bin`. It is `Hz` too when
        set_unit() was given one of its other names."""
        with cython.critical_section(self):
            return aubio_pitch_get_unit(self.o).decode()

    def set_silence(self, silence, /):
        """Give no pitch for a hop below this level, in dB, from -200 to 0: -50 by
        default. Raises ValueError if it is out of this range."""
        set_float(
            self, self.o, aubio_pitch_set_silence, silence, "pitch.set_silence()",
            "silence")

    def get_silence(self):
        """The silence threshold, in dB."""
        with cython.critical_section(self):
            return aubio_pitch_get_silence(self.o)
