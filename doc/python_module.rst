.. _python-install:

Installing aubio for Python
===========================

The package is called ``aubio-ledfx`` and the module you import is called
``aubio``:

.. code-block:: console

    $ pip install aubio-ledfx

.. code-block:: python

    import aubio

It needs Python 3.11 or later and depends on numpy only.

Wheels
------

`PyPI <https://pypi.org/project/aubio-ledfx/>`_ has wheels, so no compiler is
needed on these platforms:

.. list-table::
   :header-rows: 1

   * - System
     - Processor
     - Requirement
   * - Linux (glibc)
     - x86_64, ARM64
     - glibc 2.27 or later
   * - Linux (glibc)
     - ARMv7 (32-bit)
     - glibc 2.31 or later; no wheel for free-threaded 3.15t
   * - macOS
     - Intel
     - macOS 10.15 or later
   * - macOS
     - Apple Silicon
     - macOS 11 or later
   * - Windows
     - AMD64
     -

Each platform has one wheel for CPython 3.11 and every later version, also for
those that come out after it: its name has ``cp311-abi3`` in it, for `Python's
stable ABI <https://docs.python.org/3/c-api/stable.html>`_. It is tested on 3.11
to 3.15 (on ARMv7, to 3.14). Free-threaded Python needs a wheel for each version:
there are some for 3.14t and 3.15t. Up to aubio-ledfx 1.1 every version of
Python had a wheel of its own.

Elsewhere, for example on musl Linux such as Alpine, pip builds the module from
the source package.

numpy publishes no ARMv7 wheels. pip builds numpy from source there, unless it
finds a wheel elsewhere, such as on `piwheels <https://www.piwheels.org/>`_,
which pip on Raspberry Pi OS uses by default. piwheels also has aubio-ledfx for
the Raspberry Pi 1 and Zero (ARMv6).

The original aubio
------------------

The package named ``aubio`` on PyPI, conda-forge, Debian and Homebrew is the
original aubio, not this fork. Both install a Python module named ``aubio``,
in the same ``aubio/`` folder, so install only one of them in an environment.
If both are there, uninstall both, then install the one you want:

.. code-block:: console

    $ pip uninstall aubio aubio-ledfx
    $ pip install aubio-ledfx

Installing from source
----------------------

You need git, a C compiler and the Python headers (on Debian and Ubuntu, ``git``,
``build-essential`` and ``python3-dev``). pip downloads the other build tools,
meson, ninja, Cython and numpy, into a temporary environment.

From the git repository:

.. code-block:: console

    $ pip install git+https://github.com/LedFx/aubio-ledfx

From a checkout:

.. code-block:: console

    $ git clone https://github.com/LedFx/aubio-ledfx
    $ cd aubio-ledfx
    $ pip install .

On Windows, add ``-Csetup-args=--vsenv`` to build with MSVC, as the wheels are.
Without it, meson can pick another compiler that it finds, such as GCC.

A wheel that you build this way works on the Python that built it and on all later
ones: built on 3.12, its name has ``cp312-abi3`` in it. On free-threaded Python the
build notices that, and makes a wheel for that one version. To get one for a
single version on ordinary Python too, turn the stable ABI off:

.. code-block:: console

    $ pip install -Csetup-args=-Dpython.allow_limited_api=false .

.. _py-doubleprecision:

Double precision
----------------

The wheels use single precision: :data:`aubio.float_type` is ``"float32"``. To
use 64-bit floats, build the module from source with the ``double`` option:

.. code-block:: console

    $ pip install --no-binary aubio-ledfx --no-cache-dir -Csetup-args=-Ddouble=true aubio-ledfx

``--no-binary`` makes pip build from the source package instead of taking a
wheel, and ``--no-cache-dir`` keeps it from reusing a single-precision build.
If aubio-ledfx is already installed, uninstall it first. From a checkout:

.. code-block:: console

    $ pip install -Csetup-args=-Ddouble=true .

Checking the installation
-------------------------

.. code-block:: console

    $ python -c "import aubio; print(aubio.version, aubio.float_type)"

This prints the version and ``float32``, or ``float64`` in double precision.

Python tests
------------

The tests are in `python/tests
<https://github.com/LedFx/aubio-ledfx/tree/main/python/tests>`_. To run them
against the module you build from a checkout:

.. code-block:: console

    $ pip install . pytest
    $ pytest python/tests
