cdef enum:
    PITCH_CLASSES = 12


@cython.final
@cython.no_gc
cdef class notefinder:
    """notefinder(buf_size=1024, samplerate=44100)\n--\n
    Find the pitch classes being played, as up to 12 notes held from hop
    to hop (after ColorChord's note finder).

    A call takes a :class:`cvec` of `buf_size // 2 + 1` bins and returns 12
    values, C first: the strength (0 to 1) of the strongest note in each
    pitch class, 0 for none. The next call writes into the same array.
    :meth:`get_positions`, :meth:`get_amplitudes`,
    :meth:`get_slow_amplitudes` and :meth:`get_ids` give the notes
    themselves, in new arrays. Use a window of 4096 or more.

    The default front end, "nn", is a small causal network (two GRU
    layers) that gives the 12 strengths from the spectrum up to
    4.2 kHz and its level; "dsp" folds the bands
    between :meth:`get_fmin` and :meth:`get_fmax` onto one octave and
    picks its peaks. :meth:`set_frontend` also sets that front end's
    threshold, attack, release, jump and silence: set those after it.
    Nothing looks ahead.

    Parameters
    ----------
    buf_size : int
        size of the window that the spectra are of, in samples
    samplerate : int
        sampling rate of the signal, in Hz

    Examples
    --------
    >>> n = aubio.notefinder(4096, 30000)
    >>> n(aubio.cvec(4096)).shape
    (12,)
    """
    MAXNOTES = AUBIO_NOTEFINDER_MAXNOTES
    NBANDS = AUBIO_NOTEFINDER_NBANDS
    BPO = AUBIO_NOTEFINDER_BPO

    cdef aubio_notefinder_t *o  # the same from __cinit__ to __dealloc__
    cdef bint _init_ran
    cdef cnp.ndarray out
    cdef uint_t _buf_size, _samplerate

    def __cinit__(self, *args, **kwargs):
        self._buf_size, self._samplerate = constructor_arguments(
            args, kwargs, "notefinder()", ("buf_size", "samplerate"), (1024, 44100))
        begin()
        self.o = new_aubio_notefinder(self._buf_size, self._samplerate)
        made(self.o is not NULL, "notefinder")
        self.out = new_vector(PITCH_CLASSES)

    def __init__(self, *args, **kwargs):
        only_init(&self._init_ran, "notefinder")

    def __dealloc__(self):
        del_aubio_notefinder(self.o)

    @property
    def buf_size(self):
        """int: Size of the window that the spectra are of, in samples."""
        return self._buf_size

    @property
    def samplerate(self):
        """int: Sampling rate of the signal, in Hz."""
        return self._samplerate

    def __call__(self, *args, **kwargs):
        return from_spectrum(
            self, self.o, aubio_notefinder_do,
            only_argument(args, kwargs, "notefinder", "spectrum"),
            "input of notefinder", self._buf_size, self.out, PITCH_CLASSES)

    def do_activations(self, spectrum, activations, /):
        """Like a call, and into the same array, with the 12 pitch class strengths (0 to
        1, C first) given instead of found by the front end."""
        return from_spectrum_and_values(
            self, self.o, aubio_notefinder_do_activations, spectrum,
            "notefinder.do_activations() argument 'spectrum'", self._buf_size,
            activations, "notefinder.do_activations() argument 'activations'",
            PITCH_CLASSES, self.out, PITCH_CLASSES)

    def get_count(self):
        """The number of notes found at the last call."""
        with cython.critical_section(self):
            return aubio_notefinder_get_count(self.o)

    def get_positions(self):
        """Each slot's note position, from 0 (C) to 12, or -1 for an unused slot: MAXNOTES
        values. A note keeps its slot while it lasts."""
        return filled_by(
            self, self.o, aubio_notefinder_get_positions, AUBIO_NOTEFINDER_MAXNOTES)

    def get_amplitudes(self):
        """Each slot's note strength, from 0 to 1, and 0 for an unused slot."""
        return filled_by(
            self, self.o, aubio_notefinder_get_amplitudes, AUBIO_NOTEFINDER_MAXNOTES)

    def get_slow_amplitudes(self):
        """Each slot's slower strength, from 0 to 1, for sizes rather than flashes."""
        return filled_by(
            self, self.o, aubio_notefinder_get_slow_amplitudes, AUBIO_NOTEFINDER_MAXNOTES)

    def get_ids(self):
        """Each slot's note number: the same while the note lasts, 0 for an unused slot."""
        return filled_by(
            self, self.o, aubio_notefinder_get_ids, AUBIO_NOTEFINDER_MAXNOTES)

    def get_activations(self):
        """The 12 pitch class strengths that the front end gave at the last call."""
        return filled_by(
            self, self.o, aubio_notefinder_get_activations, PITCH_CLASSES)

    def get_spectrum(self):
        """The NBANDS bands of the last call, C1 first, 24 an octave: 1 for the loudest, 0
        for 80 dB below it or less. The loudest band of a faint noise reads 1 too:
        get_level() tells silence."""
        return filled_by(
            self, self.o, aubio_notefinder_get_spectrum, AUBIO_NOTEFINDER_NBANDS)

    def get_folded(self):
        """The folded octave of the last call, BPO values from C, divided by the largest.
        All 0 when the level is under get_silence(). With a strong smoothing (0.9 and
        more) the sound before a pause still weighs when sound returns: reset() ends
        that."""
        return filled_by(
            self, self.o, aubio_notefinder_get_folded, AUBIO_NOTEFINDER_BPO)

    def get_level(self):
        """The last call's loudest band, in dB: about 0 or less for a full scale sine,
        with a window of 23 ms or longer. High tones read lower: about -8 dB at 3520 Hz,
        with a window of 4096 at 44100 Hz. So does a note with overtones, as its power is
        spread over several bands. -200 for silence, and before the first call."""
        with cython.critical_section(self):
            return aubio_notefinder_get_level(self.o)

    def set_frontend(self, frontend, /):
        """Set the front end: "nn", the default, or "dsp". This also sets the threshold,
        attack, release, jump and silence that go with it: for "nn" 0.1, 0.3, 0.6, 0.75
        and -90 dB, for "dsp" 0.05, 0.7, 0.4, 1 and -80 dB."""
        set_text(
            self, self.o, aubio_notefinder_set_frontend, frontend,
            "notefinder.set_frontend()", "frontend")

    def get_frontend(self):
        """The front end, "nn" or "dsp"."""
        with cython.critical_section(self):
            return aubio_notefinder_get_frontend(self.o).decode()

    def set_range(self, fmin, fmax, /):
        """Set the range that the "dsp" front end folds, in Hz: 100 to 1500 by default.
        `fmin` is at least 30, and `fmax` above it, up to 4200 and half the sampling
        rate."""
        set_floats(
            self, self.o, aubio_notefinder_set_range, fmin, fmax,
            "notefinder.set_range()", "fmin", "fmax")

    def get_fmin(self):
        """The lowest frequency that the "dsp" front end folds, in Hz."""
        with cython.critical_section(self):
            return aubio_notefinder_get_fmin(self.o)

    def get_fmax(self):
        """The highest frequency that the "dsp" front end folds, in Hz."""
        with cython.critical_section(self):
            return aubio_notefinder_get_fmax(self.o)

    def set_tuning(self, a4, /):
        """Set the frequency of A4, from 400 to 480 Hz: 440 by default. Both front ends
        follow it."""
        set_float(
            self, self.o, aubio_notefinder_set_tuning, a4,
            "notefinder.set_tuning()", "a4")

    def get_tuning(self):
        """The frequency of A4, in Hz."""
        with cython.critical_section(self):
            return aubio_notefinder_get_tuning(self.o)

    def set_threshold(self, threshold, /):
        """Set the strength that a pitch class needs to start or hold a note, from 0 to 1.
        The default is that of the front end, see :meth:`set_frontend`."""
        set_float(
            self, self.o, aubio_notefinder_set_threshold, threshold,
            "notefinder.set_threshold()", "threshold")

    def get_threshold(self):
        """The strength that a pitch class needs to start or hold a note."""
        with cython.critical_section(self):
            return aubio_notefinder_get_threshold(self.o)

    def set_release(self, release, /):
        """Set the part of a note's strength that is lost on each hop where it finds nothing,
        from 0 to 1. The default is that of the front end, see :meth:`set_frontend`."""
        set_float(
            self, self.o, aubio_notefinder_set_release, release,
            "notefinder.set_release()", "release")

    def get_release(self):
        """The part of a note's strength that is lost on each hop where it finds nothing."""
        with cython.critical_section(self):
            return aubio_notefinder_get_release(self.o)

    def set_attack(self, attack, /):
        """Set how far a note moves towards what it finds on each hop, above 0 and up to 1.
        The default is that of the front end, see :meth:`set_frontend`."""
        set_float(
            self, self.o, aubio_notefinder_set_attack, attack,
            "notefinder.set_attack()", "attack")

    def get_attack(self):
        """How far a note moves towards what it finds on each hop."""
        with cython.critical_section(self):
            return aubio_notefinder_get_attack(self.o)

    def set_smoothing(self, smoothing, /):
        """Set the part of the last hop's folded octave that the "dsp" front end keeps, from
        0 to 0.99: 0.5 by default."""
        set_float(
            self, self.o, aubio_notefinder_set_smoothing, smoothing,
            "notefinder.set_smoothing()", "smoothing")

    def get_smoothing(self):
        """The part of the last hop's folded octave that the "dsp" front end keeps."""
        with cython.critical_section(self):
            return aubio_notefinder_get_smoothing(self.o)

    def set_blur(self, blur, /):
        """Set the part of each folded band that the "dsp" front end takes from its two
        neighbors, from 0 to 1: 0.3 by default."""
        set_float(
            self, self.o, aubio_notefinder_set_blur, blur,
            "notefinder.set_blur()", "blur")

    def get_blur(self):
        """The part of each folded band that the "dsp" front end takes from its two
        neighbors."""
        with cython.critical_section(self):
            return aubio_notefinder_get_blur(self.o)

    def set_contrast(self, contrast, /):
        """Set how many times the folded octave's mean a peak of the "dsp" front end needs to
        read 1, above 1 and up to 100: 2 by default."""
        set_float(
            self, self.o, aubio_notefinder_set_contrast, contrast,
            "notefinder.set_contrast()", "contrast")

    def get_contrast(self):
        """How many times the folded octave's mean a peak needs to read 1."""
        with cython.critical_section(self):
            return aubio_notefinder_get_contrast(self.o)

    def set_exponent(self, exponent, /):
        """Set the exponent of the band magnitudes that the "dsp" front end folds, from 0.25
        to 2: 0.5 by default. 1 folds the magnitude, 2 the power."""
        set_float(
            self, self.o, aubio_notefinder_set_exponent, exponent,
            "notefinder.set_exponent()", "exponent")

    def get_exponent(self):
        """The exponent of the band magnitudes that the "dsp" front end folds."""
        with cython.critical_section(self):
            return aubio_notefinder_get_exponent(self.o)

    def set_jump(self, jump, /):
        """Set how far a note can jump on each hop, from 0.1 to 3 semitones. The default is
        that of the front end, see :meth:`set_frontend`."""
        set_float(
            self, self.o, aubio_notefinder_set_jump, jump,
            "notefinder.set_jump()", "jump")

    def get_jump(self):
        """How far a note can jump on each hop, in semitones."""
        with cython.critical_section(self):
            return aubio_notefinder_get_jump(self.o)

    def set_silence(self, silence, /):
        """Set the level, as get_level() gives it, under which a spectrum finds nothing: from
        -150 to 0 dB. The folded octave is 0 then. The default is that of the front end,
        see :meth:`set_frontend`.

        High tones, and notes with strong overtones, read lower than others as loud, so
        they fall silent first when music gets quiet. A lower setting finds more quiet
        notes, but also more in hum and hiss."""
        set_float(
            self, self.o, aubio_notefinder_set_silence, silence,
            "notefinder.set_silence()", "silence")

    def get_silence(self):
        """The level under which a spectrum finds nothing, in dB."""
        with cython.critical_section(self):
            return aubio_notefinder_get_silence(self.o)

    def reset(self):
        """Forget all notes and what the front end remembers, to start on a new song. The
        settings stay."""
        with cython.critical_section(self):
            aubio_notefinder_reset(self.o)
