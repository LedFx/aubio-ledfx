# where the values are in the output of a call, which has the first 6, and of do_kick()
cdef enum:
    DRUMS_KICK
    DRUMS_SNARE
    DRUMS_HAT
    DRUMS_KICK_FLUX
    DRUMS_SNARE_FLUX
    DRUMS_HAT_FLUX
    DRUMS_NOUT
    DRUMS_KICK_PROBABILITY = DRUMS_NOUT
    DRUMS_FILTERED_KICK


@cython.final
@cython.no_gc
cdef class drums:
    """drums(buf_size=1024, hop_size=512, samplerate=44100)\n--\n
    Kick, snare and hi-hat onsets from the flux of three bands.

    A call takes a :class:`cvec` of `buf_size // 2 + 1` bins and returns 6
    values: for the kick (30-120 Hz), the snare (150-400 Hz with 2-6 kHz)
    and the hi-hat (8-15 kHz), the strength of a hit on this frame (at
    least 1) or 0, then the three onset functions over their recent means
    (about 1 when nothing changes). The next call writes into the same
    array. Nothing looks ahead. These are band onsets, not a drum
    transcription: a bassline moves the kick band too. Tuned with a
    1024-point window at 30 kHz. :meth:`set_threshold` scales the three
    thresholds.

    A snare also needs its upper band to vary more than steady noise
    does, which :meth:`set_threshold` does not scale. Hiss has almost no
    snares, nor has a hum with weak harmonics; a mains buzz with strong
    ones still has many, and hiss a few in the 0.8 s after a louder sound.

    :meth:`do_kick` takes the hop's samples as well as its spectrum and
    returns 8 values: the 6 above, then the probability that the kick
    hit of :meth:`get_kick_delay` hops ago was a kick drum and not a bass
    note (0 if that hop had none), and the filtered kick: that hit's
    strength if its probability reached :meth:`get_kick_threshold`, else
    0. Both arrive 2 hops after the hit: 33 ms at
    a hop of 500 at 30 kHz, 23 ms at a hop of 512 at 44.1 kHz, on top of
    the 11 to 15 ms the hit itself is late. The immediate kick hit is
    unchanged; use the filtered kick where a bassline must not fire. The
    classifier learns the stream's own kick as it plays: :meth:`reset`
    forgets it, for a new song. Trained at 30 kHz with a 1024-point
    window; at 44.1 kHz with a hop of 512, use a 2048-point window.

    Each value has a getter that reads it from the last call or
    :meth:`do_kick`, and the last two, which a call doesn't give, from
    the last :meth:`do_kick` (:meth:`get_kick`, :meth:`get_snare`,
    :meth:`get_hat`, :meth:`get_kick_flux`, :meth:`get_snare_flux`,
    :meth:`get_hat_flux`, :meth:`get_kick_probability`,
    :meth:`get_filtered_kick`), and the constants `drums.KICK` to
    `drums.FILTERED_KICK` index the arrays.

    Parameters
    ----------
    buf_size : int
        size of the window that the spectra are of, in samples
    hop_size : int
        samples between two spectra
    samplerate : int
        sampling rate of the signal, in Hz

    Examples
    --------
    >>> d = aubio.drums(1024, 500, 30000)
    >>> d(aubio.cvec(1024)).shape
    (6,)
    >>> d.do_kick(aubio.cvec(1024), aubio.fvec(500)).shape
    (8,)
    """
    KICK = DRUMS_KICK
    SNARE = DRUMS_SNARE
    HAT = DRUMS_HAT
    KICK_FLUX = DRUMS_KICK_FLUX
    SNARE_FLUX = DRUMS_SNARE_FLUX
    HAT_FLUX = DRUMS_HAT_FLUX
    KICK_PROBABILITY = DRUMS_KICK_PROBABILITY
    FILTERED_KICK = DRUMS_FILTERED_KICK
    NOUT = DRUMS_NOUT
    KICK_NOUT = AUBIO_DRUMS_KICK_NOUT
    KICK_NFEAT = AUBIO_DRUMS_KICK_NFEAT

    cdef aubio_drums_t *o  # the same from __cinit__ to __dealloc__
    cdef bint _init_ran
    cdef cnp.ndarray out, kick_out  # of a call, and of do_kick()
    cdef bint last_was_kick  # which of the two the getters read
    cdef uint_t _buf_size, _hop_size, _samplerate

    def __cinit__(self, *args, **kwargs):
        self._buf_size, self._hop_size, self._samplerate = constructor_arguments(
            args, kwargs, "drums()", ("buf_size", "hop_size", "samplerate"),
            (1024, 512, 44100))
        begin()
        self.o = new_aubio_drums(self._buf_size, self._hop_size, self._samplerate)
        made(self.o is not NULL, "drums")
        self.out = new_vector(DRUMS_NOUT)
        self.kick_out = new_vector(AUBIO_DRUMS_KICK_NOUT)

    def __init__(self, *args, **kwargs):
        only_init(&self._init_ran, "drums")

    def __dealloc__(self):
        del_aubio_drums(self.o)

    @property
    def buf_size(self):
        """int: Size of the window that the spectra are of, in samples."""
        return self._buf_size

    @property
    def hop_size(self):
        """int: Samples between two spectra."""
        return self._hop_size

    @property
    def samplerate(self):
        """int: Sampling rate of the signal, in Hz."""
        return self._samplerate

    def __call__(self, *args, **kwargs):
        array = from_spectrum(
            self, self.o, aubio_drums_do,
            only_argument(args, kwargs, "drums", "spectrum"), "input of drums",
            self._buf_size, self.out, DRUMS_NOUT)
        with cython.critical_section(self):
            self.last_was_kick = False
        return array

    def do_kick(self, spectrum, samples, /):
        """Analyze one hop from its spectrum, a :class:`cvec` of
        `buf_size // 2 + 1` bins, and its `hop_size` samples.

        This returns 8 values: the 6 of a call, then, for the kick hit
        :meth:`get_kick_delay` hops ago, the probability that it was a kick drum
        and not a bass note (0 to 1, or 0 if that hop had no kick hit) and
        the filtered kick: that hit's strength if its probability reached
        :meth:`get_kick_threshold`, else 0. The next `do_kick()` writes into the same
        array. Use either this or a call on one object, not both."""
        array = from_spectrum_and_values(
            self, self.o, aubio_drums_do_kick, spectrum,
            "drums.do_kick() argument 'spectrum'", self._buf_size, samples,
            "drums.do_kick() argument 'samples'", self._hop_size, self.kick_out,
            AUBIO_DRUMS_KICK_NOUT)
        with cython.critical_section(self):
            self.last_was_kick = True
        return array

    def get_kick(self):
        """The kick hit of the last hop, of a call or do_kick(): its strength, at least 1,
        or 0 for none. The same as its output[drums.KICK]."""
        return last_value(self, DRUMS_KICK)

    def get_snare(self):
        """The snare hit of the last hop: its strength, at least 1, or 0 for none
        (output[drums.SNARE])."""
        return last_value(self, DRUMS_SNARE)

    def get_hat(self):
        """The hi-hat hit of the last hop: its strength, at least 1, or 0 for none
        (output[drums.HAT])."""
        return last_value(self, DRUMS_HAT)

    def get_kick_flux(self):
        """The kick band's onset function on the last hop over its recent mean, about 1
        when nothing changes (output[drums.KICK_FLUX])."""
        return last_value(self, DRUMS_KICK_FLUX)

    def get_snare_flux(self):
        """The snare bands' onset function on the last hop over its recent mean
        (output[drums.SNARE_FLUX])."""
        return last_value(self, DRUMS_SNARE_FLUX)

    def get_hat_flux(self):
        """The hi-hat band's onset function on the last hop over its recent mean
        (output[drums.HAT_FLUX])."""
        return last_value(self, DRUMS_HAT_FLUX)

    def get_kick_probability(self):
        """From the last do_kick(): the probability that the kick hit of get_kick_delay()
        hops ago was a kick drum and not a bass note. 0 if that hop had none, and before
        the first do_kick(). A call leaves it as it is
        (output[drums.KICK_PROBABILITY])."""
        with cython.critical_section(self):
            return output_value(self.kick_out, DRUMS_KICK_PROBABILITY)

    def get_filtered_kick(self):
        """From the last do_kick(): the strength of the kick hit of get_kick_delay() hops
        ago if its probability reached get_kick_threshold(), else 0. A call leaves it as
        it is (output[drums.FILTERED_KICK])."""
        with cython.critical_section(self):
            return output_value(self.kick_out, DRUMS_FILTERED_KICK)

    def set_kick_threshold(self, threshold, /):
        """Set the probability that a kick hit needs to pass as a filtered kick, from 0,
        which passes every one, to 1: 0.3 by default."""
        set_float(
            self, self.o, aubio_drums_set_kick_threshold, threshold,
            "drums.set_kick_threshold()", "threshold")

    def get_kick_threshold(self):
        """The probability that a kick hit needs to pass as a filtered kick."""
        with cython.critical_section(self):
            return aubio_drums_get_kick_threshold(self.o)

    def get_kick_delay(self):
        """Hops between a kick hit and its probability in do_kick(): 2. Times
        hop_size / samplerate, this is in seconds."""
        with cython.critical_section(self):
            return aubio_drums_get_kick_delay(self.o)

    def get_kick_features(self):
        """The 183 features of the last kick hit that do_kick() classified, as given to
        the classifier, in a new array: the hit's own 114, then the 69 of the second
        stage, which compares it with the hits before. All 0 before the first hit."""
        return filled_by(
            self, self.o, aubio_drums_get_kick_features, AUBIO_DRUMS_KICK_NFEAT)

    def kick_probability(self, features, /):
        """The probability that a kick hit with these 183 features was a kick drum, from 0
        to 1. get_kick_features() gives such features. This changes nothing in the
        object."""
        cdef fvec_t values
        cdef smpl_t probability
        with cython.critical_section(self):
            array = input_vector(
                features, "drums.kick_probability() argument 'features'",
                AUBIO_DRUMS_KICK_NFEAT, &values)
            begin()
            probability = aubio_drums_kick_probability(self.o, &values)
        done(RuntimeError)
        return probability

    def set_threshold(self, sensitivity, /):
        """Scale how far each of the three onset functions has to come above its recent
        mean for a hit, by 0.25 to 4: 1 by default. Above 1 there are fewer hits, below 1
        more."""
        set_float(
            self, self.o, aubio_drums_set_threshold, sensitivity,
            "drums.set_threshold()", "sensitivity")

    def get_threshold(self):
        """The factor that the three onset thresholds are scaled by."""
        with cython.critical_section(self):
            return aubio_drums_get_threshold(self.o)

    def reset(self):
        """Forget the past, to start on a new song. The settings stay. This sets the arrays
        of the last call and of the last do_kick() to 0, as the getters read them."""
        cdef fvec_t results, kick_results
        with cython.critical_section(self):
            output_vector(self.out, DRUMS_NOUT, &results)
            output_vector(self.kick_out, AUBIO_DRUMS_KICK_NOUT, &kick_results)
            aubio_drums_reset(self.o)
            fvec_zeros(&results)
            fvec_zeros(&kick_results)


cdef double last_value(drums self, cnp.npy_intp index) except? -1:
    """A value of the array that the last call or do_kick() returned."""
    with cython.critical_section(self):
        return output_value(self.kick_out if self.last_was_kick else self.out, index)
