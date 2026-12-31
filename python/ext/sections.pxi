# where the values that the getters below read are in the output of a call
cdef enum:
    SECTIONS_BREAKDOWN = 3
    SECTIONS_DROP_START = 6


@cython.final
@cython.no_gc
cdef class sections:
    """sections(buf_size=1024, hop_size=512, samplerate=44100)\n--\n
    Song sections from aubio's live beats: other, buildup, drop or
    breakdown.

    A call takes a hop of `hop_size` samples and the :class:`tempo` that has just
    processed it. That has to be made with the same `hop_size` and `samplerate`, or
    ValueError is raised, and is only read, so its beats are the same with or without
    `sections`. A hop with a sample that is NaN, infinite or beyond 1e10 is read as
    silence.

    It returns 8 values: the probabilities of other, buildup, drop and
    breakdown (they sum to 1), the intensity (the probabilities weighted
    0.4, 0.6, 1 and 0), the breakdown flag (0 or 1), the drop start (1 on
    the hop where a drop starts) and the riser (0 to 1, see
    :meth:`get_riser`). They change on the tempo's beats and hold between
    them. The next call writes into the same array. :meth:`get_probability`,
    :meth:`get_intensity`, :meth:`get_breakdown`, :meth:`get_drop_start`
    and :meth:`get_riser` read them by name, and the constants
    `sections.OTHER` to `sections.RISER` index the array.

    Nothing looks ahead: a section change is reported a beat or more
    after it happens, a drop start a median of 1.1 s after it on
    held-out EDM. Trained on EDM at 30 kHz with a 1024-point window and
    a hop of 500; at 44.1 kHz use a hop of 512 and a window of 1024 or
    2048.

    Make the tempo with the method "specflux", also beside another one: the
    model was trained on its beats. With those of "default" or "beatnn" it
    finds fewer drop starts at the start of a track and reports more false
    ones.

    Examples
    --------
    >>> t = aubio.tempo('specflux', 4096, 500, 30000)
    >>> s = aubio.sections(1024, 500, 30000)
    >>> x = aubio.fvec(500)
    >>> beat = t(x)
    >>> s(x, t).shape
    (8,)
    """
    OTHER = 0
    BUILDUP = 1
    DROP = 2
    BREAKDOWN = SECTIONS_BREAKDOWN
    INTENSITY = 4
    BREAKDOWN_FLAG = 5
    DROP_START = SECTIONS_DROP_START
    RISER = 7
    NOUT = AUBIO_SECTIONS_NOUT
    NFEAT = AUBIO_SECTIONS_NFEAT
    PROVISIONAL_NONE = aubio_sections_provisional_none
    PROVISIONAL_STARTED = aubio_sections_provisional_started
    PROVISIONAL_CONFIRMED = aubio_sections_provisional_confirmed
    PROVISIONAL_WITHDRAWN = aubio_sections_provisional_withdrawn

    cdef aubio_sections_t *o  # the same from __cinit__ to __dealloc__
    cdef bint _init_ran
    cdef cnp.ndarray out
    cdef uint_t _buf_size, _hop_size, _samplerate

    def __cinit__(self, *args, **kwargs):
        self._buf_size, self._hop_size, self._samplerate = constructor_arguments(
            args, kwargs, "sections()", ("buf_size", "hop_size", "samplerate"),
            (1024, 512, 44100))
        begin()
        self.o = new_aubio_sections(self._buf_size, self._hop_size, self._samplerate)
        made(self.o is not NULL, "sections")
        self.out = new_vector(AUBIO_SECTIONS_NOUT)

    def __init__(self, *args, **kwargs):
        only_init(&self._init_ran, "sections")

    def __dealloc__(self):
        del_aubio_sections(self.o)

    @property
    def buf_size(self):
        """int: Size of the FFT window, in samples."""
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
        cdef fvec_t samples, results
        cdef tempo beats
        if kwargs or len(args) != 2:
            wrong_call(args, kwargs, "sections", "two arguments, input and tempo")
        x, given = args
        if not isinstance(given, tempo):
            raise TypeError(
                f"tempo of sections must be an aubio.tempo, not {type_name(given)}")
        beats = <tempo>given
        if (beats._hop_size, beats._samplerate) != (self._hop_size, self._samplerate):
            raise ValueError(
                f"tempo of sections must have hop_size {self._hop_size} and samplerate"
                f" {self._samplerate}, not {beats._hop_size} and {beats._samplerate}")
        # aubio reads the tempo, which other threads can call
        with cython.critical_section(self, beats):
            array = input_vector(x, "input of sections", self._hop_size, &samples)
            output_vector(self.out, AUBIO_SECTIONS_NOUT, &results)
            begin()
            aubio_sections_do(self.o, &samples, beats.o, &results)
        done(RuntimeError)
        return self.out

    def get_probability(self, section, /):
        """The probability of a section (sections.OTHER, BUILDUP, DROP or BREAKDOWN) from
        the last call or do_features(): its output[section]."""
        cdef int index = as_int(section, "sections.get_probability()", "section")
        if not 0 <= index <= SECTIONS_BREAKDOWN:
            raise ValueError("sections.get_probability() argument 'section' must be from"
                             f" 0 to {SECTIONS_BREAKDOWN}, got {index}")
        with cython.critical_section(self):
            return output_value(self.out, index)

    def get_section(self):
        """The section at the last beat: 0 other, 1 buildup, 2 drop, 3 breakdown. 0
        before the first beat."""
        with cython.critical_section(self):
            return aubio_sections_get_section(self.o)

    def get_intensity(self):
        """The probabilities weighted 0.4, 0.6, 1 and 0, from 0 (breakdown) to 1 (drop).
        0.4 before the first beat."""
        with cython.critical_section(self):
            return aubio_sections_get_intensity(self.o)

    def get_breakdown(self):
        """1 while in a breakdown, 0 if not."""
        with cython.critical_section(self):
            return aubio_sections_get_breakdown(self.o)

    def get_drop_start(self):
        """Whether a drop started on the last hop: its output[sections.DROP_START] is
        1."""
        with cython.critical_section(self):
            return output_value(self.out, SECTIONS_DROP_START) > 0

    def get_riser(self):
        """The tension before a drop, from 0 to 1: it passes 0.5 when a drop is likely
        within the next 32 beats (output[sections.RISER])."""
        with cython.critical_section(self):
            return aubio_sections_get_riser(self.o)

    def get_beats(self):
        """The number of beats analyzed since the object was made, or since the last
        reset()."""
        with cython.critical_section(self):
            return aubio_sections_get_beats(self.o)

    def get_features(self):
        """The 144 features of the last beat, as given to the classifier, in a new array.
        All 0 before the first beat."""
        return filled_by(
            self, self.o, aubio_sections_get_features, AUBIO_SECTIONS_NFEAT)

    def do_features(self, features, /):
        """Classify one beat from its 144 features instead of measuring them, and return
        the 8 outputs of a call, in the same array."""
        return from_samples(
            self, self.o, aubio_sections_do_features, features,
            "sections.do_features() argument 'features'", AUBIO_SECTIONS_NFEAT,
            self.out, AUBIO_SECTIONS_NOUT)

    def set_silence(self, silence, /):
        """Leave hops below this level, in dB, out of the analysis: -70 by default. Raises
        ValueError if it is above 0 or NaN."""
        set_float(
            self, self.o, aubio_sections_set_silence, silence, "sections.set_silence()",
            "silence")

    def get_silence(self):
        """The silence threshold, in dB."""
        with cython.critical_section(self):
            return aubio_sections_get_silence(self.o)

    def set_provisional(self, enable, /):
        """Listen for provisional drop starts, or don't, as by default: see
        get_provisional_drop_start(). The outputs of a call stay the same."""
        cdef uint_t err
        cdef bint on = enable
        with cython.critical_section(self):
            begin()
            err = aubio_sections_set_provisional(self.o, on)
        refused(err, "sections.set_provisional()")

    def get_provisional(self):
        """Whether it listens for provisional drop starts."""
        with cython.critical_section(self):
            return aubio_sections_get_provisional(self.o) != 0

    def get_provisional_drop_start(self):
        """An early signal, on the last hop: PROVISIONAL_STARTED when a drop may just have
        started, a second or so before get_drop_start() can say so. Then, on one later
        hop, PROVISIONAL_CONFIRMED with the drop start that confirms it, or
        PROVISIONAL_WITHDRAWN when none came. PROVISIONAL_NONE on every other hop. More
        than half of the drop starts have no provisional one."""
        with cython.critical_section(self):
            return aubio_sections_get_provisional_drop_start(self.o)

    def get_provisional_probability(self):
        """The probability behind get_provisional_drop_start() on the last hop, from 0 to
        1. 0 where no drop could follow."""
        with cython.critical_section(self):
            return aubio_sections_get_provisional_probability(self.o)

    def reset(self):
        """Forget the sound so far, to start on another song without making a new object:
        this one then gives what a new one with the same settings gives. All settings
        stay, and nothing is allocated. Reset the tempo too.

        The array that the last call returned is set to 0, so get_drop_start() is
        False.
        Raises ValueError if that array was resized or made read-only: then nothing is
        reset."""
        start_again(
            self, self.o, aubio_sections_reset, self.out, AUBIO_SECTIONS_NOUT)
