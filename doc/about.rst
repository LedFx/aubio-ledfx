About
=====

This library gathers a collection of music signal processing algorithms written
by several people. The documentation of each algorithm contains a brief
description and references to the corresponding papers.

aubio is the work of Paul Brossier and its contributors: the credits and the
publications below are theirs. **aubio-ledfx** is a fork that the `LedFx
<https://github.com/LedFx>`_ team maintains. Among other things it adds drum
onsets, song sections, the note finder, chroma, PCEN, probabilistic YIN and
SuperFlux, publishes wheels on PyPI, and since 1.0 reads and writes no files:
see the `changelog
<https://github.com/LedFx/aubio-ledfx/blob/main/CHANGELOG.md>`_.

Credits
-------

Many thanks to everyone who contributed to aubio, including:

  - Martin Hermant (`MartinHN <https://github.com/MartinHN>`_)
  - Eduard Müller (`emuell <https://github.com/emuell>`_)
  - Nils Philippsen (`nphilipp <https://github.com/nphilipp>`_)
  - Tres Seaver (`tseaver <https://github.com/tseaver>`_)
  - Dirkjan Rijnders (`dirkjankrijnders <https://github.com/dirkjankrijnders>`_)
  - Jeffrey Kern (anwserman)
  - Sam Alexander (`sxalexander <https://github.com/sxalexander>`_)

Special thanks to Juan Pablo Bello, Chris Duxbury, Samer Abdallah, Alain de
Cheveigne for their help. Also many thanks to Miguel Ramirez and Nicolas Wack
for their advice and help fixing bugs.

Publications
------------

Substantial information about several of the algorithms and their evaluation
is gathered in:

  - Paul Brossier, `Automatic annotation of musical audio for interactive
    systems <https://aubio.org/phd/>`_, PhD thesis, Centre for Digital music,
    Queen Mary University of London, London, UK, 2006.

Additional results obtained with this software were discussed in the following
papers:

  - P. M. Brossier and J. P. Bello and M. D. Plumbley, `Real-time temporal
    segmentation of note objects in music signals
    <https://aubio.org/articles/brossier04realtimesegmentation.pdf>`_ in *Proceedings of
    the International Computer Music Conference*, 2004, Miami, Florida, ICMA

  - P. M. Brossier and J. P. Bello and M. D. Plumbley, `Fast labelling of notes
    in music signals
    <https://aubio.org/articles/brossier04fastnotes.pdf>`_, in *Proceedings of
    the International Symposium on Music Information Retrieval*, 2004,
    Barcelona, Spain

Citation
--------

To cite aubio, use the DOI of the original project,
https://doi.org/10.5281/zenodo.598084. aubio-ledfx has no DOI of its own: say
which version of it you used.

Copyright
---------

Copyright © 2003-2018 Paul Brossier <piem@aubio.org>

Copyright © 2025-2026 the aubio-ledfx contributors

License
-------

aubio is a `free <https://www.debian.org/intro/free>`_ and `open source
<https://opensource.org/osd>`_ software; **you** can
redistribute it and/or modify it under the terms of the `GNU
<https://www.gnu.org/>`_ `General Public License
<https://www.gnu.org/licenses/gpl.html>`_ as published by the `Free Software
Foundation <https://www.fsf.org/>`_, either version 3 of the License, or (at your
option) any later version.

.. note::

   aubio is not MIT or BSD licensed. For the original aubio in a commercial
   product, https://aubio.org says to contact its author. aubio-ledfx offers no
   other license.
