@cython.final
@cython.no_gc
cdef class tempo:
    """tempo(method='default', buf_size=1024, hop_size=512, samplerate=44100)\n--\n
    Tempo detection and beat tracking.

    `method` is how the beats are found:

    - `default` follows how much four bands of the sound rise, and how they answer
      each other from beat to beat. It was fitted on music with marked beats, and
      finds tempos from 48 to 212 bpm, as far as a beat is 2.2 hops or longer.
    - any method of :class:`specdesc` tracks the beats on that onset detection
      function. `default` was `specflux` up to version 1.1.
    - `beatnn` is a small causal network that outputs the probability of a beat at
      every hop (:meth:`get_activation`), mixed with the spectral flux. It was
      trained at 30000 Hz with a hop of 500.

    A call takes the next `hop_size` samples and returns an array of one value: 0 if
    no beat falls in them, which :meth:`is_beat` tells too, or else where the beat
    falls, from 0 for the start of the hop to 1 for its end. A beat on the first sample
    gives 1e-6. The next call writes into the same array. If a sample is NaN, infinite or
    beyond 1e10, the whole hop is read as silence.

    :meth:`get_bpm` gives the tempo, :meth:`get_phase` the place between two beats on
    every hop, and :meth:`get_bar_position` the place in the bar.
    """
    cdef aubio_tempo_t *o  # the same from __cinit__ to __dealloc__
    cdef bint _init_ran
    cdef cnp.ndarray out
    cdef bytes _method
    cdef uint_t _buf_size, _hop_size, _samplerate

    def __cinit__(self, *args, **kwargs):
        self._method, self._buf_size, self._hop_size, self._samplerate = (
            method_and_sizes(args, kwargs, "tempo()"))
        cdef const char *method = self._method
        begin()
        self.o = new_aubio_tempo(
            method, self._buf_size, self._hop_size, self._samplerate)
        made(self.o is not NULL, "tempo")
        self.out = new_vector(1)

    def __init__(self, *args, **kwargs):
        only_init(&self._init_ran, "tempo")

    def __dealloc__(self):
        del_aubio_tempo(self.o)

    @property
    def method(self):
        """str: How the beats are found, as given."""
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
            self, self.o, aubio_tempo_do, only_argument(args, kwargs, "tempo", "input"),
            "input of tempo", self._hop_size, self.out, 1)

    def is_beat(self):
        """Whether the last call found a beat in its hop: its output[0] is not 0.
        get_last() gives the beat's time."""
        with cython.critical_section(self):
            return output_value(self.out, 0) != 0

    def reset(self):
        """Forget the sound so far, to start on another song without making a new object:
        this one then gives what a new one with the same settings gives, has no tempo and
        counts the time from 0. All settings stay, and nothing is allocated.
        set_fast_response() can be called again.

        The array that the last call returned is set to 0, so is_beat() is False.
        Raises ValueError if that array was resized or made read-only: then nothing is
        reset."""
        start_again(self, self.o, aubio_tempo_reset, self.out, 1)

    def get_activation(self):
        """With the method `beatnn`, the probability from 0 to 1 that a beat fell 2 hops
        before the end of the last hop. With `default`, how much its four bands rose in
        the last hop. With any other, the value of the onset detection function for it."""
        with cython.critical_section(self):
            return aubio_tempo_get_activation(self.o)

    def get_downbeat_activation(self):
        """With the method `beatnn`, the probability from 0 to 1 that a downbeat, the
        first beat of a bar, fell 2 hops before the end of the last hop. 0 with any
        other."""
        with cython.critical_section(self):
            return aubio_tempo_get_downbeat_activation(self.o)

    def get_last(self):
        """Time of the last beat, in samples since the first call, with the delay of
        set_delay() and the phase advance of set_phase_advance_s() added. Before the
        first beat it is these two alone, and never below 0.

        It starts from 0 again after 2^32 samples (27 hours at 44100 Hz);
        get_last_s() and get_last_ms() don't."""
        with cython.critical_section(self):
            return aubio_tempo_get_last(self.o)

    def get_last_s(self):
        """Time of the last beat, in seconds, see get_last()."""
        with cython.critical_section(self):
            return aubio_tempo_get_last_s(self.o)

    def get_last_ms(self):
        """Time of the last beat, in milliseconds, see get_last()."""
        with cython.critical_section(self):
            return aubio_tempo_get_last_ms(self.o)

    def set_silence(self, silence, /):
        """Set the level below which a hop is silence, in dB: -90 by default. Raises
        ValueError if it is not finite.

        A hop with NaN, infinity or a value beyond 1e10 in it is silence, too. In silence
        the beat goes on for the time of set_hold_s(). After it, and before the first
        sound, until a hop is louder again:

        - there are no beats, and get_last() and get_last_tatum() keep the last one,
        - get_phase(), get_pulse() and get_confidence() are 0,
        - get_bpm(), get_period() and get_period_s() keep the last tempo, 0 if there was
          none,
        - get_bar_beat() and get_bar_confidence() stay, and get_bar_position() is the
          bar beat, as the phase is 0.

        With the sound, all of them come back at once and settle on the new music. The
        count of the bar goes on from the last beat, so the downbeat can be wrong until
        the music since has shown another one: set_bar_length() starts the bar again, and
        reset() all of it."""
        set_float(
            self, self.o, aubio_tempo_set_silence, silence, "tempo.set_silence()",
            "silence")

    def get_silence(self):
        """The silence threshold, in dB."""
        with cython.critical_section(self):
            return aubio_tempo_get_silence(self.o)

    def set_hold_s(self, seconds, /):
        """Set for how long the beat goes on in silence, in seconds: 2 by default. Raises
        ValueError if it isn't from 0 to 10.

        A short stop in a song is a part of its beat, and after a long one the music is
        over. For the first beat of a silence, see set_silence(), nothing changes. After
        it the beats, the tatums, the phase, the pulse and the place in the bar go on
        evenly, at the tempo and from the phase before the silence, until it has lasted
        for this time. is_holding() tells these beats, which are only assumed, from
        those that were heard, and get_confidence() is 0. Then they rest, as
        set_silence() says.

        When the sound comes back before that, the tracker takes over at once. A beat
        within half a beat of one that was assumed is the same one, and isn't given
        again. The place in the bar counts the beats that were assumed.

        Nothing is assumed when there was no tempo before the silence. With 0, or less
        than a beat, nothing is assumed either: the beats rest after a beat of silence,
        never before. A new time also counts while the beat goes on in silence, but
        doesn't start it again once it rests.

        Each hop that is louder than the silence threshold starts the time again, so
        sparse noise, as a crackle, keeps the beat going: against that, raise
        set_silence()."""
        set_float(
            self, self.o, aubio_tempo_set_hold_s, seconds, "tempo.set_hold_s()",
            "seconds")

    def get_hold_s(self):
        """For how long the beat goes on in silence, in seconds, see set_hold_s()."""
        with cython.critical_section(self):
            return aubio_tempo_get_hold_s(self.o)

    def is_holding(self):
        """Whether there has been silence for longer than a beat and the beat still goes
        on, so that it is only assumed, see set_hold_s()."""
        with cython.critical_section(self):
            return aubio_tempo_is_holding(self.o) != 0

    def set_threshold(self, threshold, /):
        """Set the peak picker's threshold: 0.3 by default. The method `default` picks no
        peaks, so there it changes nothing. Raises ValueError if it is not finite."""
        set_float(
            self, self.o, aubio_tempo_set_threshold, threshold, "tempo.set_threshold()",
            "threshold")

    def get_threshold(self):
        """The peak picker's threshold."""
        with cython.critical_section(self):
            return aubio_tempo_get_threshold(self.o)

    def get_period(self):
        """Time from one beat to the next, in samples. 0 before the first estimate. In
        silence it stays, see set_hold_s()."""
        with cython.critical_section(self):
            return aubio_tempo_get_period(self.o)

    def get_period_s(self):
        """Time from one beat to the next, in seconds, see get_period()."""
        with cython.critical_section(self):
            return aubio_tempo_get_period_s(self.o)

    def get_bpm(self):
        """The tempo, in beats per minute. 0 before the first estimate. In silence it
        stays, see set_hold_s()."""
        with cython.critical_section(self):
            return aubio_tempo_get_bpm(self.o)

    def get_confidence(self):
        """How sure the tempo is, from 0 to 1. It is 0 once a silence has lasted
        for a beat, see set_hold_s(), and until there is a tempo with the method
        `default`. With the others it stays 0 until
        the tracker has locked on a steady period, also while get_bpm() gives a tempo
        already."""
        with cython.critical_section(self):
            return aubio_tempo_get_confidence(self.o)

    def get_phase(self):
        """Where the beat is at the end of the last hop, in beats: 0 on the beat, 0.5
        half way to the next one, always below 1.

        It changes on every hop and corrects itself when the music drifts, so it can
        drive an animation. A beat is reported where it goes from 1 to 0. While there is
        no tempo it is 0, and also after some silence, see set_hold_s().
        set_phase_advance_s() moves it earlier."""
        with cython.critical_section(self):
            return aubio_tempo_get_phase(self.o)

    def get_pulse(self):
        """1 on the beat, falling to 0 a quarter of a beat before and after it:
        max(cos(2 * pi * phase), 0) of get_phase(). 0 while there is no tempo and
        after some silence, see set_hold_s()."""
        with cython.critical_section(self):
            return aubio_tempo_get_pulse(self.o)

    def set_phase_advance_s(self, advance, /):
        """Report the beats, the phase and the place in the bar earlier by this time, in
        seconds, from 0 to 0.2: 0 by default. So what is drawn or sent from them arrives
        on the beat, after an output that takes that long. Raises ValueError if it is out
        of this range.

        The time of get_last() stays that of the beat itself."""
        set_float(
            self, self.o, aubio_tempo_set_phase_advance_s, advance,
            "tempo.set_phase_advance_s()", "advance")

    def set_phase_advance_ms(self, advance, /):
        """Set the phase advance in milliseconds, from 0 to 200, see
        set_phase_advance_s()."""
        set_float(
            self, self.o, aubio_tempo_set_phase_advance_ms, advance,
            "tempo.set_phase_advance_ms()", "advance")

    def get_phase_advance_s(self):
        """The phase advance, in seconds."""
        with cython.critical_section(self):
            return aubio_tempo_get_phase_advance_s(self.o)

    def get_phase_advance_ms(self):
        """The phase advance, in milliseconds."""
        with cython.critical_section(self):
            return aubio_tempo_get_phase_advance_ms(self.o)

    def get_bar_beat(self):
        """Place in the bar of the beat that get_phase() is in, from 0 for the downbeat
        to get_bar_length() - 1. This is the last beat, or the one before it while the
        phase has stepped back over a beat that has just come.

        The downbeat is the beat on which the sound changes most, over the last minute or
        so: get_bar_confidence() tells how clear that is."""
        with cython.critical_section(self):
            return aubio_tempo_get_bar_beat(self.o)

    def get_bar_position(self):
        """Place in the bar, in beats: get_bar_beat() plus get_phase(), from 0 on a
        downbeat, always below get_bar_length(). For silence see set_hold_s()."""
        with cython.critical_section(self):
            return aubio_tempo_get_bar_position(self.o)

    def get_bar_confidence(self):
        """How sure the place of the downbeat is, from 0 (no idea) to 1."""
        with cython.critical_section(self):
            return aubio_tempo_get_bar_confidence(self.o)

    def set_bar_length(self, beats, /):
        """Set the number of beats in a bar, from 2 to 16: 4 by default. The search for
        the downbeat starts again. Raises ValueError if it is out of this range."""
        set_count(
            self, self.o, aubio_tempo_set_bar_length, beats, "tempo.set_bar_length()",
            "beats")

    def get_bar_length(self):
        """The number of beats in a bar."""
        with cython.critical_section(self):
            return aubio_tempo_get_bar_length(self.o)

    def set_prior(self, centre_bpm, width, /):
        """Prefer tempos near `centre_bpm`: near 120 by default. Music far from it is
        read at double or half its tempo some of the time, so give the middle of what you
        expect: 90 for hip-hop, 128 for house, 170 for drum and bass or Viennese waltz.

        `width` is 1 by default, less for a stronger preference and more for a weaker
        one. The prior applies from the next estimate, at most about a second later.
        Raises ValueError if one of them isn't above 0, or if the tempo is out of range:
        about 41 to 1800 bpm at 30000 Hz with a hop of 500. The method `default` finds
        48 to 212 bpm, and prefers the nearest it has to a tempo outside of them. With it,
        a `width` above 1 only makes `centre_bpm` count less: at 120 it does nothing."""
        set_floats(
            self, self.o, aubio_tempo_set_prior, centre_bpm, width, "tempo.set_prior()",
            "centre_bpm", "width")

    def get_prior(self):
        """The tempo that is preferred, in bpm, see set_prior()."""
        with cython.critical_section(self):
            return aubio_tempo_get_prior(self.o)

    def get_prior_width(self):
        """The width of the preference, see set_prior()."""
        with cython.critical_section(self):
            return aubio_tempo_get_prior_width(self.o)

    def set_fast_response(self, fast, /):
        """Follow changes of the tempo fast (1, the default) or more slowly (0).

        With the method `default`, 0 remembers twice as much of the music as 1. With the
        others, 1 estimates the tempo every second from the last 6 seconds, of which the
        newest count most, 0 every 1.5 s from all of them alike: a change is followed
        about 2 s sooner with 1, but music of 80 to 100 bpm is read at double its tempo
        more often. set_prior() helps. Once the object has been called this can't be
        changed until reset(): ValueError is raised, as it is if the tempo of set_prior()
        would then be out of range."""
        set_count(
            self, self.o, aubio_tempo_set_fast_response, fast,
            "tempo.set_fast_response()", "fast")

    def get_fast_response(self):
        """1 if changes of the tempo are followed fast, 0 if not."""
        with cython.critical_section(self):
            return aubio_tempo_get_fast_response(self.o)

    def set_tatum_signature(self, signature, /):
        """Set the number of tatums in a beat, from 1 to 64: 4 by default. See
        was_tatum(). Raises ValueError if it is out of this range."""
        set_count(
            self, self.o, aubio_tempo_set_tatum_signature, signature,
            "tempo.set_tatum_signature()", "signature")

    def get_tatum_signature(self):
        """The number of tatums in a beat."""
        with cython.critical_section(self):
            return aubio_tempo_get_tatum_signature(self.o)

    def was_tatum(self):
        """Whether the last hop has a beat (2), a tatum (1) or neither (0). None comes
        before the first beat.

        Tatums divide the time after a beat, at the period of the tempo, into 4 parts a
        beat unless set_tatum_signature() was called. There can be more or fewer of them
        between two beats while the tempo changes. The phase advance moves them earlier,
        with the beats.

        They stop with the beats, in silence after the time of set_hold_s(), and while
        there is no phase. The next one comes after the next beat.

        Call this once after each hop, as tatums are only found by asking. The tatum of a
        hop that wasn't asked about can come with the next one, but a beat is lost. If
        several tatums fall in one hop, the latest counts."""
        with cython.critical_section(self):
            return aubio_tempo_was_tatum(self.o)

    def get_last_tatum(self):
        """Time of the last beat, or of a tatum that was_tatum() has reported since, in
        samples, with the delay and the phase advance added as in get_last(), but below 0
        if it is before the start."""
        with cython.critical_section(self):
            return aubio_tempo_get_last_tatum(self.o)

    def set_delay(self, delay, /):
        """Set how much is added to the time of each beat, in samples: 0 by default. It
        can be negative.

        It is for a latency before aubio, such as that of the audio input. The latency
        of the analysis is taken off already."""
        cdef uint_t err
        cdef int samples = as_int(delay, "tempo.set_delay()", "delay")
        with cython.critical_section(self):
            begin()
            err = aubio_tempo_set_delay(self.o, samples)
        refused(err, "tempo.set_delay()")

    def set_delay_s(self, delay, /):
        """Set how much is added to the time of each beat, in seconds, see set_delay().
        Raises ValueError if it is not finite or, in samples, over 32 bits."""
        set_float(
            self, self.o, aubio_tempo_set_delay_s, delay, "tempo.set_delay_s()",
            "delay")

    def set_delay_ms(self, delay, /):
        """Set how much is added to the time of each beat, in milliseconds, see
        set_delay(). Raises ValueError if it is not finite or, in samples, over 32
        bits."""
        set_float(
            self, self.o, aubio_tempo_set_delay_ms, delay, "tempo.set_delay_ms()",
            "delay")

    def get_delay(self):
        """What is added to the time of each beat, in samples."""
        with cython.critical_section(self):
            return aubio_tempo_get_delay(self.o)

    def get_delay_s(self):
        """What is added to the time of each beat, in seconds."""
        with cython.critical_section(self):
            return aubio_tempo_get_delay_s(self.o)

    def get_delay_ms(self):
        """What is added to the time of each beat, in milliseconds."""
        with cython.critical_section(self):
            return aubio_tempo_get_delay_ms(self.o)
