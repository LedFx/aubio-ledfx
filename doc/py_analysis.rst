.. currentmodule:: aubio
.. default-domain:: py

Analysis
--------

Some methods have no description here. The C function of the same name has one,
in the `C reference <https://ledfx.github.io/aubio-ledfx/api/>`_: for
``tempo.set_prior`` it is ``aubio_tempo_set_prior``.

.. autoclass:: onset
  :members:
  :undoc-members:

.. autoclass:: drums
  :members:

.. autoclass:: pitch
  :members:
  :undoc-members:

.. autoclass:: tempo
  :members:
  :undoc-members:

.. autoclass:: sections
  :members:

.. autoclass:: notes
  :members:
  :undoc-members:

.. autoclass:: notefinder
  :members:

Several notes at once
.....................

:class:`notefinder` follows the pitch classes of chords: up to 12 notes,
each with a position on the circle of pitch classes (0 for C to 12, with
a fraction), a strength, a slower strength and an id that stays the same
while the note lasts. Give it the spectra of the phase vocoder an effect
already runs, at 4096 points or more:

.. code-block:: python

    pv = aubio.pvoc(4096, 500)
    finder = aubio.notefinder(4096, 30000)
    strengths = finder(pv(samples))     # 12 values, C first, 0 to 1
    for pos, amp, nid in zip(finder.get_positions(), finder.get_amplitudes(),
                             finder.get_ids()):
        if nid > 0:
            hue = pos / 12              # a color for each note
            ...

Its default front end, ``"nn"``, is a small causal network trained on
piano, chamber music and guitar recordings and on synthetic pop and rock
renders (MAESTRO, which is CC BY-NC-SA 4.0, and MusicNet, GuitarSet and
Slakh2100, all CC BY 4.0; the provenance is in
``src/notes/notefinder_nn_weights.h``); ``"dsp"`` folds the spectrum onto
one octave and picks its peaks (see :meth:`notefinder.set_frontend`). On a
desktop x86 the network takes about 30 microseconds a hop and the DSP front
end about 3, not counting the FFT.
The note finding follows ColorChord's (Charles Lohr et al.,
https://github.com/cnlohr/colorchord); it is a new implementation.

.. _py-named-outputs:

Reading outputs by name
.......................

A call returns an array, the same one on each call, which the next call
overwrites. Since aubio-ledfx 0.6 every value of those arrays that has a
meaning of its own has a getter, which reads it from the last call without
copying anything, and returns a Python ``float``, ``bool`` or ``int``
the type stubs describe. :class:`drums` and :class:`sections` also have
index constants, for code that keeps the arrays.

.. code-block:: python

    tempo(samples)
    if tempo.is_beat():          # was: if tempo(samples)[0]:
        ...
    drums.do_kick(spectrum, samples)
    if drums.get_filtered_kick() > 0:    # was: out[7] > 0
        ...
    p_drop = sections.get_probability(aubio.sections.DROP)   # was: out[2]

The arrays are unchanged: indexing them gives the same values as before.
A getter is no slower than indexing (8 to 22 ns against 24 to 51 ns for
``out[k]`` or ``float(out[k])``, CPython 3.12) and allocates no array.
A getter whose array the caller has resized raises ValueError, and so does the
next call that writes into it.

.. list-table:: Instead of an index, use
   :header-rows: 1

   * - Instead of
     - Use
     - Constant
   * - ``tempo(x)[0] != 0``
     - ``tempo.is_beat()``
     -
   * - ``onset(x)[0] != 0``
     - ``onset.is_onset()``
     -
   * - ``pitch(x)[0]``
     - ``pitch.get_pitch()``
     -
   * - ``specdesc(s)[0]``
     - ``specdesc.get_descriptor()``
     -
   * - ``notes(x)[0]``, ``[1]``, ``[2]``
     - ``get_note_on()``, ``get_velocity()``, ``get_note_off()``
     -
   * - ``drums(s)[0]``, ``[1]``, ``[2]``
     - ``get_kick()``, ``get_snare()``, ``get_hat()``
     - ``KICK``, ``SNARE``, ``HAT``
   * - ``drums(s)[3]``, ``[4]``, ``[5]``
     - ``get_kick_flux()``, ``get_snare_flux()``, ``get_hat_flux()``
     - ``KICK_FLUX``, ``SNARE_FLUX``, ``HAT_FLUX``
   * - ``drums.do_kick(s, x)[6]``
     - ``get_kick_probability()``
     - ``KICK_PROBABILITY``
   * - ``drums.do_kick(s, x)[7]``
     - ``get_filtered_kick()``
     - ``FILTERED_KICK``
   * - ``sections(x, t)[0]`` to ``[3]``
     - ``get_probability(section)``
     - ``OTHER``, ``BUILDUP``, ``DROP``, ``BREAKDOWN``
   * - ``sections(x, t)[4]``
     - ``get_intensity()``
     - ``INTENSITY``
   * - ``sections(x, t)[5]``
     - ``get_breakdown()``
     - ``BREAKDOWN_FLAG``
   * - ``sections(x, t)[6]``
     - ``get_drop_start()``
     - ``DROP_START``
   * - ``sections(x, t)[7]``
     - ``get_riser()``
     - ``RISER``

The drums getters read the last call or :meth:`drums.do_kick`, whichever
ran last; ``get_kick_probability()`` and ``get_filtered_kick()`` read
the last :meth:`drums.do_kick` and are 0 before it. Before the first
call every getter in the table is 0 (or False), but for ``get_intensity()``,
which starts at 0.4, the intensity of ``OTHER``. ``drums.NOUT``, ``drums.KICK_NOUT``,
``sections.NOUT`` and the feature counts ``drums.KICK_NFEAT`` and
``sections.NFEAT`` give the array sizes.

An early drop start
...................

``sections.get_drop_start()`` comes about 1.5 s into a drop. After
``sections.set_provisional(True)`` there is an early signal beside it, which
may be wrong and is settled afterwards; the outputs of the call stay the same.

.. code-block:: python

    s = aubio.sections(1024, hop_size, samplerate)
    s.set_provisional(True)
    ...
    s(samples, tempo)
    early = s.get_provisional_drop_start()
    if early == s.PROVISIONAL_STARTED:        # a drop may just have started
        ...
    elif early == s.PROVISIONAL_CONFIRMED:    # with the drop start: it was one
        ...
    elif early == s.PROVISIONAL_WITHDRAWN:    # no drop start came: take it back
        ...
    if s.get_drop_start() and early != s.PROVISIONAL_CONFIRMED:
        ...                                   # a drop with no early signal
