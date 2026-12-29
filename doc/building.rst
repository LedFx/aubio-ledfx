.. highlight:: console

.. _building:

Building the C library
======================

aubio is built with `Meson <https://mesonbuild.com/>`_ (see its `manual
<https://mesonbuild.com/Manual.html>`_ for what is not specific to aubio). To
use aubio from Python, see :ref:`python-install` instead.

What you need
-------------

- a C99 compiler (GCC, Clang or MSVC)
- meson 1.9.0 or later, and ninja
- Python 3, which the build runs
- numpy, only to build the Python module too

Some distributions have an older meson. ``pip install "meson>=1.9.0" ninja``
gets a recent one.

The source
----------

::

    $ git clone https://github.com/LedFx/aubio-ledfx
    $ cd aubio-ledfx

Build and install
-----------------

::

    $ meson setup builddir --buildtype=release -Dpython=false
    $ meson compile -C builddir
    $ sudo meson install -C builddir

Meson builds a debug version unless you give ``--buildtype=release``. A debug
version also has assertions: it aborts on a wrong index or buffer length.
``-Dpython=false`` leaves out the Python module, which is built and installed by
default and needs numpy.

On Linux, run ``sudo ldconfig`` afterwards, so that programs find the new
library. Fedora and some others don't search ``/usr/local/lib64``, where meson
installs it there: add that folder to a file in ``/etc/ld.so.conf.d/`` first.

``meson setup`` ends with a summary of the precision, the FFT implementation and
the libraries it uses. To install somewhere else, without ``sudo``, give a
prefix:

::

    $ meson setup builddir --buildtype=release -Dpython=false --prefix="$HOME/aubio" --libdir=lib
    $ meson compile -C builddir
    $ meson install -C builddir

Meson has no uninstall command, but ninja can remove what was installed from
this build folder (with ``sudo`` if you installed with it):

::

    $ ninja -C builddir uninstall

Using the library
-----------------

The install includes a ``pkg-config`` file named ``aubio``. This program,
``example.c``, prints the pitch of a 440 Hz sine:

.. code-block:: c

    #include <math.h>
    #include <stdio.h>
    #include <aubio.h>

    int main (void)
    {
      uint_t samplerate = 44100, win_size = 2048, hop_size = 512;
      uint_t i, n;
      fvec_t *input = new_fvec (hop_size);
      fvec_t *output = new_fvec (1);
      aubio_pitch_t *pitch = new_aubio_pitch ("default", win_size, hop_size,
          samplerate);

      for (n = 0; n < 8; n++) {
        for (i = 0; i < hop_size; i++) {
          input->data[i] = sin (2. * 3.14159265 * 440.
              * (n * hop_size + i) / samplerate);
        }
        aubio_pitch_do (pitch, input, output);
      }
      printf ("%.1f Hz\n", output->data[0]);

      del_aubio_pitch (pitch);
      del_fvec (output);
      del_fvec (input);
      aubio_cleanup ();
      return 0;
    }

Compile and run it:

::

    $ cc example.c -o example $(pkg-config --cflags --libs aubio) -lm
    $ ./example

With the prefix above, tell ``pkg-config`` where the file is, and on Linux tell
the loader where the library is:

::

    $ export PKG_CONFIG_PATH="$HOME/aubio/lib/pkgconfig"
    $ cc example.c -o example $(pkg-config --cflags --libs aubio) -lm
    $ LD_LIBRARY_PATH="$HOME/aubio/lib" ./example

.. _requirements:

Build options
-------------

aubio needs no external libraries. Give options to ``meson setup`` as
``-Dname=value``, or change them later with ``meson configure builddir
-Dname=value``. An option with the values ``auto``, ``enabled`` and ``disabled``
is used if found when ``auto``, and must be found when ``enabled``.

.. list-table::
   :header-rows: 1
   :widths: 25 15 60

   * - Option
     - Default
     - Effect
   * - ``double``
     - ``false``
     - Double precision, see :ref:`doubleprecision`.
   * - ``complex``
     - ``false``
     - Use the C99 ``complex.h`` types, in FFTW builds.
   * - ``fftw3f``
     - ``disabled``
     - FFT with FFTW, in single precision.
   * - ``fftw3``
     - ``disabled``
     - FFT with FFTW, in double precision (``-Ddouble=true``).
   * - ``pffft``
     - ``auto``
     - FFT with the bundled pffft, in single precision without FFTW,
       Accelerate or Intel IPP.
   * - ``accelerate``
     - ``auto``
     - Apple's Accelerate framework (macOS only), for FFT and vector math.
   * - ``intelipp``
     - ``auto``
     - Intel IPP, for FFT and vector math.
   * - ``blas``
     - ``disabled``
     - A BLAS library, for a few vector operations. See below.
   * - ``memcpy``
     - ``true``
     - Copy and clear vectors with ``memcpy`` and ``memset``.
   * - ``tests``
     - ``false``
     - Build the C tests.
   * - ``assertions``
     - ``false``
     - Abort on a wrong index or buffer length: for tests, not for releases. A
       debug version always has this.
   * - ``python``
     - ``true``
     - Build the Python module.
   * - ``security_hardening``
     - ``true``
     - Compiler flags such as ``-fstack-protector-strong`` and
       ``-D_FORTIFY_SOURCE=2``.

FFT implementations
~~~~~~~~~~~~~~~~~~~

A build uses the first of these that applies:

.. list-table::
   :header-rows: 1

   * - Implementation
     - Used when
     - Window sizes
   * - FFTW
     - ``-Dfftw3f=enabled``, or ``-Dfftw3=enabled`` in double precision
     - any
   * - Accelerate
     - on macOS
     - f * 2\ :sup:`n`, with f 1, 3, 5 or 15 and n at least 4
   * - Intel IPP
     - its headers and libraries are found
     - powers of two above 4
   * - pffft
     - in single precision
     - powers of two (sizes under 32 run on ooura)
   * - ooura
     - otherwise
     - powers of two

The DCT, which ``mfcc`` uses, runs on the first of FFTW, Accelerate (in single
precision only), Intel IPP and ooura that the build has. FFTW and Intel IPP take
any size, Accelerate the sizes f * 2\ :sup:`n` above, and ooura powers of two.
Other sizes are computed directly, which is slower.

pffft and ooura are part of aubio. FFTW is found with ``pkg-config`` (on Debian
and Ubuntu, install ``libfftw3-dev``).

BLAS
~~~~

``-Dblas=enabled`` uses a BLAS library for a few vector operations, such as
dot products and copies, among them those of the filterbank. The FFT does not
use it. It needs a ``pkg-config`` file named ``blas``, whose library has the
CBLAS functions, and its ``cblas.h`` (on Debian and Ubuntu, install
``libopenblas-dev``). BLAS can add in another order, so results can differ in the
last digits.

Accelerate, on macOS, brings its own BLAS: a build that uses it looks for no
other.

.. _doubleprecision:

Double precision
~~~~~~~~~~~~~~~~

aubio stores samples as ``smpl_t``. Some computations, such as recursive
filters, use the longer ``lsmp_t``. ``-Ddouble=true`` changes both:

.. list-table::
   :header-rows: 1

   * -
     - single (default)
     - double
   * - ``smpl_t``
     - ``float``
     - ``double``
   * - ``lsmp_t``
     - ``double``
     - ``long double``

Code that uses the library must be compiled with the same precision. The flags
from ``pkg-config`` take care of this.

Platform notes
--------------

Linux
  CI builds and runs the C tests on x86_64, in single and double precision, and
  in single precision with FFTW and OpenBLAS. The Python wheels are built for
  x86_64, ARM64 and ARMv7.

macOS
  Accelerate is used by default. CI builds and tests the Python wheels on Intel
  and Apple Silicon.

Windows
  Build with MSVC or MinGW-w64. From a shell without the compiler set up, add
  ``--vsenv`` to ``meson setup`` to use MSVC. Only a static library is built,
  and ``meson install`` does not install it: link your program with
  ``builddir/src/libaubio.a`` itself, not through ``pkg-config``. CI builds and
  tests the Python wheels on AMD64.

iOS, Android and Emscripten are not built or tested here.

C tests
-------

::

    $ meson setup builddir -Dtests=true -Dpython=false
    $ meson compile -C builddir
    $ meson test -C builddir

To run one test, give its name, the file name without ``test-``. ``--gdb`` runs
it under the debugger:

::

    $ meson test -C builddir fvec
    $ meson test -C builddir fvec --gdb

.. _build_docs:

Building this manual
--------------------

The meson build doesn't build the documentation.

This manual is built with `Sphinx <https://www.sphinx-doc.org>`_, which `uv
<https://docs.astral.sh/uv/>`_ installs. From the source directory:

::

    $ uv run --isolated --locked --no-editable --python 3.14 --group docs sphinx-build -E -W --keep-going -b html doc doc/_build/html

This compiles the Python module first, so it needs a C compiler. The pages start
at ``doc/_build/html/index.html``. A warning fails the build.

The :ref:`doxygen-documentation` is built with `Doxygen
<https://www.doxygen.nl>`_, and starts at ``doc/web/html/index.html``:

::

    $ cd doc
    $ doxygen web.cfg
