.. currentmodule:: aubio
.. default-domain:: py

Analysis
--------

.. members of generated classes are not shown

.. autoclass:: onset

.. autoclass:: drums
  :members:

.. autoclass:: pitch

.. autoclass:: tempo

.. autoclass:: sections
  :members:

.. autoclass:: notes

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
A getter whose array the caller has resized raises ValueError.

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
the last :meth:`drums.do_kick` and are 0 before it. Every getter is 0 (or
False) before the first call. ``drums.NOUT``, ``drums.KICK_NOUT``,
``sections.NOUT`` and the feature counts ``drums.KICK_NFEAT`` and
``sections.NFEAT`` give the array sizes.

An early drop start
...................

``sections.get_drop_start()`` comes about a second into a drop. After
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
