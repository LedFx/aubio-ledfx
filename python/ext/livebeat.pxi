# Unlike the other classes, this one lets go of the GIL while it computes: its
# network takes far longer than anything else here.

@cython.final
@cython.no_gc
cdef class livebeat:
    """livebeat(model, hop_size=512, samplerate=44100)\n--\n
    Live beat tracking with the network of Beat This! Live, whose weights aren't in
    aubio: `model` is the content of the model's file, as bytes.

    A call takes the next `hop_size` samples and returns whether it found a beat. Most
    beats are found some milliseconds before they are due: :meth:`get_last` gives the
    beat's own time. If a sample is NaN, infinite or beyond 1e10, the whole hop is read
    as silence.

    Other threads run Python code meanwhile. While one thread calls an object, another
    one that uses it gets a RuntimeError.
    """
    cdef aubio_livebeat_t *o  # the same from __cinit__ to __dealloc__
    cdef bint _init_ran, _busy
    cdef cnp.ndarray _samples
    cdef uint_t _hop_size, _samplerate

    def __cinit__(self, *args, **kwargs):
        cdef bytes model
        cdef const char *start
        cdef list sizes
        if not args and "model" in kwargs:
            args = (kwargs.pop("model"),)
        check_names(args, kwargs, "livebeat()", ("model", "hop_size", "samplerate"))
        if not args:
            raise TypeError("livebeat() missing argument 'model'")
        if type(args[0]) is not bytes:
            raise TypeError(f"livebeat() argument 'model' must be bytes,"
                            f" not {type_name(args[0])}")
        model = args[0]
        sizes = constructor_arguments(
            args[1:], kwargs, "livebeat()", ("hop_size", "samplerate"), (512, 44100))
        self._hop_size, self._samplerate = sizes
        if len(model) > INT_MAX:
            raise ValueError("livebeat() argument 'model' is too long")
        start = model
        begin()
        self.o = new_aubio_livebeat(
            start, <uint_t>len(model), self._hop_size, self._samplerate)
        made(self.o is not NULL, "livebeat")
        self._samples = new_vector(self._hop_size)

    def __init__(self, *args, **kwargs):
        only_init(&self._init_ran, "livebeat")

    def __dealloc__(self):
        del_aubio_livebeat(self.o)

    cdef int _free(self) except -1:
        if self._busy:
            raise RuntimeError("another thread is calling this aubio.livebeat")
        return 0

    @property
    def hop_size(self):
        """int: Number of samples that each call takes."""
        return self._hop_size

    @property
    def samplerate(self):
        """int: Sampling rate of the signal, in Hz."""
        return self._samplerate

    def __call__(self, *args, **kwargs):
        cdef fvec_t given, samples
        cdef uint_t before
        x = only_argument(args, kwargs, "livebeat", "input")
        with cython.critical_section(self):
            array = input_vector(x, "input of livebeat", self._hop_size, &given)
            self._free()
            point_at(self._samples, &samples)
            memcpy(samples.data, given.data, given.length * sizeof(smpl_t))
            self._busy = True
        # _busy keeps the others out from here on: a critical section would let them in
        # where the GIL is let go
        with nogil:
            before = aubio_livebeat_get_count(self.o)
            aubio_livebeat_do(self.o, &samples)
            before = aubio_livebeat_get_count(self.o) - before
        with cython.critical_section(self):
            self._busy = False
        return before != 0

    def set_hold_s(self, seconds, /):
        """Set for how long the beat goes on through silence (below -90 dB), in seconds:
        from 0 to 10, else a ValueError is raised.

        A short stop in a song is a part of its beat, and after a long one the music is
        over. So for this time the beats go on at the last tempo, and :meth:`is_holding`
        tells them from those that were heard. Then there are no more, and
        :meth:`get_position` stays on the last one until the next beat is heard.

        Each hop that is louder starts the time again, so sparse noise, as a crackle,
        keeps the beat going.

        The default is 2. If a beat is longer than that, it goes on for one beat, up to
        3 s. With 0 no beat is assumed, and the position rests after one beat's time."""
        cdef uint_t err
        cdef smpl_t value = as_float(seconds, "livebeat.set_hold_s()", "seconds")
        with cython.critical_section(self):
            self._free()
            begin()
            err = aubio_livebeat_set_hold_s(self.o, value)
        refused(err, "livebeat.set_hold_s()")

    def get_hold_s(self):
        """For how long the beat goes on through silence, in seconds."""
        with cython.critical_section(self):
            self._free()
            return aubio_livebeat_get_hold_s(self.o)

    def is_holding(self):
        """Whether the beat goes on through silence, so that its beats are only assumed:
        from the first of them on, or after a beat of silence, until there is sound again
        or the time of :meth:`set_hold_s` is over."""
        with cython.critical_section(self):
            self._free()
            return aubio_livebeat_is_holding(self.o) != 0

    def get_count(self):
        """How many beats there were since the start."""
        with cython.critical_section(self):
            self._free()
            return aubio_livebeat_get_count(self.o)

    def get_last(self):
        """Time of the last beat, in samples since the first call. It can be some
        milliseconds ahead. Before the first beat this is 0.

        It wraps to 0 after 2**32 samples (about 27 hours at 44100 Hz):
        :meth:`get_last_s` and :meth:`get_last_ms` don't."""
        with cython.critical_section(self):
            self._free()
            return aubio_livebeat_get_last(self.o)

    def get_last_s(self):
        """Time of the last beat, in seconds since the first call."""
        with cython.critical_section(self):
            self._free()
            return aubio_livebeat_get_last_s(self.o)

    def get_last_ms(self):
        """Time of the last beat, in milliseconds since the first call."""
        with cython.critical_section(self):
            self._free()
            return aubio_livebeat_get_last_ms(self.o)

    def get_position(self):
        """How many beats the music is past the first one, with the part of a beat. It
        runs on evenly when a beat is missed, or found where none is. In
        silence it stays on the last beat, see :meth:`set_hold_s`."""
        with cython.critical_section(self):
            self._free()
            return aubio_livebeat_get_position(self.o)

    def get_period_s(self):
        """Seconds between two beats, from the last ones. 0 if not known. A pause of more
        than 3 s isn't the time between two beats."""
        with cython.critical_section(self):
            self._free()
            return aubio_livebeat_get_period_s(self.o)

    def get_bpm(self):
        """The tempo in beats per minute. 0 if not known."""
        with cython.critical_section(self):
            self._free()
            return aubio_livebeat_get_bpm(self.o)

    def get_confidence(self):
        """How even the last beats were, from 0 to 1. 0 once the beat is gone."""
        with cython.critical_section(self):
            self._free()
            return aubio_livebeat_get_confidence(self.o)

    def get_activation(self):
        """The network's last output for a beat, from 0 to 1. A peak of 0.73 or more is a
        beat."""
        with cython.critical_section(self):
            self._free()
            return aubio_livebeat_get_activation(self.o)

    def reset(self):
        """Forget the sound so far, to start on another song without making a new
        object."""
        with cython.critical_section(self):
            self._free()
            aubio_livebeat_reset(self.o)
