.. default-domain:: py
.. currentmodule:: aubio

Utilities
---------

This section documents various helper functions included in the aubio library.

Note name conversion
....................

.. midiconv.py

.. autofunction:: note2midi

.. autofunction:: midi2note

.. autofunction:: freq2note

.. autofunction:: note2freq

Frequency conversion
....................

.. python/ext/functions.pxi has the rest

.. autofunction:: freqtomidi

.. autofunction:: miditofreq

.. autofunction:: mel_frequencies

The first argument of the conversions from here to :func:`freqtobin` is a number or a
numpy array. An array gives a new one with the same shape, but one with 0 dimensions
counts as a number. The mask of a masked array is ignored.

.. autofunction:: meltohz

.. autofunction:: hztomel

.. autofunction:: meltohz_htk

.. autofunction:: hztomel_htk

.. autofunction:: bintomidi
.. autofunction:: miditobin
.. autofunction:: bintofreq
.. autofunction:: freqtobin

Windowing
.........

.. autofunction:: window

Audio level detection
.....................

.. autofunction:: level_lin
.. autofunction:: db_spl
.. autofunction:: silence_detection
.. autofunction:: level_detection

Vector utilities
................

.. autofunction:: alpha_norm
.. autofunction:: zero_crossing_rate
.. autofunction:: min_removal

.. autofunction:: shift
.. autofunction:: ishift

.. autofunction:: unwrap2pi
