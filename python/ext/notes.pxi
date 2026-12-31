@cython.final
@cython.no_gc
cdef class notes:
    """notes(method='default', buf_size=1024, hop_size=512, samplerate=44100)\n--\n
    Find the notes of one melody, one at a time (:class:`notefinder` is for
    chords).

    A call takes the next `hop_size` samples and returns an array of 3 values:

    - the MIDI number of the note that starts, or 0 for none,
    - its velocity, 1 to 127, or 0,
    - the MIDI number of the note that ends, or 0 for none.

    :meth:`get_note_on`, :meth:`get_velocity` and :meth:`get_note_off` read
    the values of the last call. Each call returns the same array,
    overwritten by the next: copy it to keep it. A note comes as soon as its pitch
    is steady, mostly 50 to 120 ms after its start. The same note starts again only
    if the level has risen by 5 dB. A new pitch is a new note without an onset, too,
    but a vibrato gives few notes too many. If the pitch was unclear after many of the
    last onsets, as in music with several notes at once, a less clear one is enough:
    about half of the notes are then ones that sound. Silence, a hop quieter than
    :meth:`set_silence` says or with NaN, infinity or a value beyond 1e10 in it, ends
    the note that is on, and one still to come doesn't start.

    `method` is an onset method as for :class:`onset`.

    Examples
    --------
    >>> o = aubio.notes(hop_size=512, samplerate=44100)
    >>> time = np.arange(40 * o.hop_size) / o.samplerate
    >>> sine = aubio.fvec(0.5 * np.sin(2 * np.pi * 440 * time))
    >>> for hop in sine.reshape(-1, o.hop_size):
    ...     note_on, velocity, note_off = o(hop)
    ...     if note_on:
    ...         print(float(note_on))
    69.0
    """
    cdef aubio_notes_t *o  # the same from __cinit__ to __dealloc__
    cdef bint _init_ran
    cdef cnp.ndarray out
    cdef bytes _method
    cdef uint_t _buf_size, _hop_size, _samplerate

    def __cinit__(self, *args, **kwargs):
        self._method, self._buf_size, self._hop_size, self._samplerate = (
            method_and_sizes(args, kwargs, "notes()"))
        cdef const char *method = self._method
        begin()
        self.o = new_aubio_notes(
            method, self._buf_size, self._hop_size, self._samplerate)
        made(self.o is not NULL, "notes")
        self.out = new_vector(3)

    def __init__(self, *args, **kwargs):
        only_init(&self._init_ran, "notes")

    def __dealloc__(self):
        del_aubio_notes(self.o)

    @property
    def method(self):
        """str: The onset novelty function that finds the start of a note, as given."""
        return self._method.decode()

    @property
    def buf_size(self):
        """int: Length of the window that finds the start of a note, in samples. The
        pitch is found in this one or in one 2 or 4 times as long, whichever is nearest
        to 75 ms. Low notes are found in one twice as long as that."""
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
            self, self.o, aubio_notes_do, only_argument(args, kwargs, "notes", "input"),
            "input of notes", self._hop_size, self.out, 3)

    def get_note_on(self):
        """The MIDI note that the last call started, or 0 for none: its output[0]."""
        with cython.critical_section(self):
            return output_value(self.out, 0)

    def get_velocity(self):
        """The velocity of the note that the last call started, 1 to 127, or 0 for none:
        its output[1]."""
        with cython.critical_section(self):
            return output_value(self.out, 1)

    def get_note_off(self):
        """The MIDI note that the last call ended, or 0 for none: its output[2]."""
        with cython.critical_section(self):
            return output_value(self.out, 2)

    def reset(self):
        """Forget the sound so far, to start on another song without making a new object:
        this one then gives what a new one with the same settings gives. All settings
        stay, and nothing is allocated.

        A note that is on isn't ended: no call reports its end any more, so turn it off
        yourself. The array that the last call returned is set to 0, and
        get_note_on(), get_velocity() and get_note_off() give 0.
        Raises ValueError if that array was resized or made read-only: then nothing is
        reset."""
        start_again(self, self.o, aubio_notes_reset, self.out, 3)

    def set_silence(self, silence, /):
        """Read a hop below this level, in dB, as silence: no note starts in it, and the
        one that is on ends. From -200 to 0, -70 by default. Raises ValueError if it is
        out of this range."""
        set_float(
            self, self.o, aubio_notes_set_silence, silence, "notes.set_silence()",
            "silence")

    def get_silence(self):
        """The silence threshold, in dB."""
        with cython.critical_section(self):
            return aubio_notes_get_silence(self.o)

    def set_minioi_ms(self, minioi_ms, /):
        """Set the minimum time between the starts of two notes, in milliseconds: 30 by
        default. Raises ValueError if it is negative, not finite or, in samples, over 32
        bits."""
        set_float(
            self, self.o, aubio_notes_set_minioi_ms, minioi_ms, "notes.set_minioi_ms()",
            "minioi_ms")

    def get_minioi_ms(self):
        """The minimum time between the starts of two notes, in milliseconds."""
        with cython.critical_section(self):
            return aubio_notes_get_minioi_ms(self.o)

    def set_release_drop(self, release_drop, /):
        """End a note once its level has dropped by this much since it started, in dB: 10
        by default. The level is that of a hop, or of a period of the note if that is
        longer. Raises ValueError if it is not finite and above 0."""
        set_float(
            self, self.o, aubio_notes_set_release_drop, release_drop,
            "notes.set_release_drop()", "release_drop")

    def get_release_drop(self):
        """The drop of the level that ends a note, in dB."""
        with cython.critical_section(self):
            return aubio_notes_get_release_drop(self.o)
