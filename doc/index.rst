Welcome
=======

aubio is a collection of algorithms to label and transform music and sounds.
It scans or `listens` to audio signals and attempts to detect musical events.
For instance, when a drum is hit, at which frequency is a note, or at what
tempo is a rhythmic melody.

aubio features include onset and pitch detection and tapping the beat.

This is the manual of **aubio-ledfx**, a fork of aubio that the
`LedFx <https://github.com/LedFx>`_ team maintains. aubio itself is the work of
Paul Brossier and its contributors, and we thank them for it. The original
project is at https://aubio.org and https://github.com/aubio/aubio.

Quick links
===========

* :ref:`python-install`
* :ref:`python`
* :ref:`building`
* :ref:`develop`

Project pages
=============

* `Source code on GitHub <https://github.com/LedFx/aubio-ledfx>`_
* `aubio-ledfx on PyPI <https://pypi.org/project/aubio-ledfx/>`_
* `Changelog <https://github.com/LedFx/aubio-ledfx/blob/main/CHANGELOG.md>`_
* `Issue tracker <https://github.com/LedFx/aubio-ledfx/issues>`_

Features
========

aubio provides several algorithms and routines, including:

- several onset detection methods
- kick, snare and hi-hat onsets
- different pitch detection methods
- note detection, for melodies and for chords
- tempo tracking and beat detection, with the position in the bar
- song sections of electronic dance music: buildup, drop and breakdown
- chroma (the energy of each of the 12 pitch classes)
- MFCC (mel-frequency cepstrum coefficients)
- FFT, DCT and phase vocoder
- digital filters (biquad, A-weighting, C-weighting and others)
- spectral filtering, mel filterbanks, spectral descriptors and whitening
- PCEN (per-channel energy normalization)
- transient/steady-state separation
- various mathematics utilities for music applications

aubio analyzes audio that you give it, as arrays of samples. It does not read
or write files, and it has no command line programs.

The name aubio comes from *audio* with a typo: some errors are likely to be
found in the results.

Content
=======

.. toctree::
   :maxdepth: 2

   python_module
   python
   building
   develop
   about
