.. make sure our default-domain is python here
.. default-domain:: py

.. set current module
.. currentmodule:: aubio

..
   we follow numpy type docstrings, see:
   https://numpydoc.readthedocs.io/en/latest/format.html#docstring-standard
..
   note: we do not import aubio's docstring, which will be displayed from an
   interpreter.

.. .. automodule:: aubio


.. _python:

Python documentation
====================

This module provides a number of classes and functions for the analysis of
music and audio signals.

Contents
--------

.. toctree::
   :maxdepth: 1

   py_datatypes
   py_temporal
   py_spectral
   py_analysis
   py_utils

Introduction
------------

This document provides a reference guide. For documentation on how to
install aubio, see :ref:`python-install`.

Examples included in this guide and within the code are written assuming
both `aubio` and `numpy`_ have been imported:

.. code-block:: python

    >>> import aubio
    >>> import numpy as np

Where the audio comes from
--------------------------

Since aubio-ledfx 1.0, aubio reads and writes no files: you give it the
samples as arrays of :data:`float_type`, one channel, a hop at a time. To
read them from a file, use a library such as `soundfile
<https://pypi.org/project/soundfile/>`_ (``pip install soundfile``):

.. code-block:: python

    import aubio
    import soundfile as sf

    hop_size = 512
    tempo = aubio.tempo("default", 1024, hop_size, 44100)
    for block in sf.blocks("song.wav", blocksize=hop_size, fill_value=0,
                           dtype="float32", always_2d=True):
        tempo(block.mean(axis=1))
        if tempo.is_beat():
            print(tempo.get_last_s())

The file must have the sampling rate the objects were made with (44100 Hz
here): resample it first, for instance with `soxr
<https://pypi.org/project/soxr/>`_, when it does not. With a build in double
precision, read with ``dtype="float64"``.

Type checking
-------------

`Added in aubio-ledfx 0.6`: the package carries type stubs (``.pyi``
files) and a ``py.typed`` marker, so mypy, pyright and pyrefly check code
that uses aubio. Vectors are typed ``numpy.typing.NDArray[numpy.float32]``,
the wheels' :data:`float_type`, and the getters return Python scalars:
see :ref:`py-named-outputs` for the getters that replace indices such as
``out[6]``. CI checks the stubs against the built extension with mypy's
stubtest, and code that uses them with pyrefly.

Threads
-------

Different objects can be used by different threads at the same time. On
ordinary Python the GIL still lets only one of them compute at a time: the
objects keep it during a call. Only :class:`livebeat` lets go of it, as it takes
far longer than the others.

The wheels for free-threaded Python (3.14t and 3.15t, added in aubio-ledfx
1.1) leave the GIL off, so threads compute at the same time, each with its
own objects.

An object keeps state between calls: a :class:`tempo` its beat history, a
:class:`pvoc` its last window. Threads that share one do not crash, as its
calls run one after another, but their blocks mix into one stream and the
results are of no use. Give each thread its own objects, or keep the calls in
order with a lock. A :class:`livebeat` that another thread is calling raises a
RuntimeError instead of waiting.

An object reuses its output arrays (``a = o(x); b = o(y)`` gives ``a is b``),
so another thread's call overwrites the values you are reading. With a shared
object, copy them (``out.copy()``) inside your lock before you hand them on.
The same holds for the ``norm`` and ``phas`` of a returned :class:`cvec`.

For the arrays you pass or get back, and for :func:`min_removal`,
:func:`shift` and :func:`ishift`, which change their argument in place,
numpy's rule holds: do not write to an array in one thread while another uses
it, and do not resize it. A call raises ValueError if its output array, or the
``norm`` or ``phas`` of the :class:`cvec` it returns, was resized or made
read-only. (A :class:`digital_filter` makes a new array instead when the
length differs, as its input may have any length.)

.. _numpy: https://numpy.org/
