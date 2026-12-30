aubio-ledfx
===========

[![DOI](https://zenodo.org/badge/396389.svg)](https://zenodo.org/badge/latestdoi/396389)

> **Note:** This is a fork of the original [aubio project](https://github.com/aubio/aubio) maintained by the [LedFx](https://github.com/LedFx) team.
>
> **Why this fork exists:**
> - The original aubio project is no longer actively maintained and released
> - We need pre-built wheels on PyPI for current Pythons (3.11 and later)
> - We require the latest fixes and improvements from the main branch of aubio
> - LedFx depends on aubio and needs a reliable, up-to-date release
>
> All credit for aubio goes to the original authors. This fork exists solely to provide maintained releases for projects that depend on aubio.
>
> **Original project:** https://github.com/aubio/aubio
> **This fork:** https://github.com/LedFx/aubio-ledfx

---

## About aubio

aubio is a library to label music and sounds. It listens to audio signals and
attempts to detect events. For instance, when a drum is hit, at which frequency
is a note, or at what tempo is a rhythmic melody.

aubio provides several algorithms and routines, including:

  - several onset detection methods
  - different pitch detection methods
  - tempo tracking and beat detection
  - MFCC (mel-frequency cepstrum coefficients)
  - FFT and phase vocoder
  - digital filters (low pass, high pass, and more)
  - spectral filtering
  - transient/steady-state separation
  - various mathematics utilities for music applications

The name aubio comes from _audio_ with a typo: some errors are likely to be
found in the results.

Python module
-------------

A python module for aubio is provided. For more information on how to use it,
please see the file [`python/README.md`](python/README.md) and the
[manual](https://ledfx.github.io/aubio-ledfx/).

## 1.0: analysis only, no file input or output

aubio-ledfx 1.0 removed the reading and writing of files, the effects, the
synthesis classes and the command line tools. The analysis API stayed the same.
[`python/README.md`](python/README.md#10-analysis-only-no-file-input-or-output)
lists what was removed, from the C library too, with what to use instead, and
shows how to read a file with soundfile.

Documentation
-------------

  - [manual](https://ledfx.github.io/aubio-ledfx/), generated with Sphinx
  - [C reference](https://ledfx.github.io/aubio-ledfx/api/), generated with Doxygen

To build the manual yourself, see [`CONTRIBUTING.md`](CONTRIBUTING.md#building-the-documentation).

Quick Start - Building aubio
----------------------------

aubio uses the [Meson build system](https://mesonbuild.com/) and needs no external libraries. It compiles on Linux, macOS, and Windows.

### Prerequisites

- **Meson** >= 1.9.0: `pip install "meson>=1.9.0"` (some distributions have an
  older one)
- **Ninja**: `pip install ninja` or `apt install ninja-build`
- **C compiler**: GCC, Clang, or MSVC
- **Python 3**, which the build runs; 3.11 or later for the Python module
- **NumPy** and **Cython** >= 3.3 (for the Python module):
  `pip install numpy "cython>=3.3"`

### Building the C Library

```bash
# Configure the build, without the Python module (without a build type, meson
# makes a debug build)
meson setup builddir --buildtype=release -Dpython=false

# Compile
meson compile -C builddir

# Install (optional)
meson install -C builddir
```

### Building Python Wheels

aubio uses [meson-python](https://meson-python.readthedocs.io/) for Python packaging.

#### Using pip (recommended)

```bash
# Install from source directory
pip install .

# Or build a wheel
pip wheel . --no-deps
```

#### Using uv (faster alternative)

```bash
# Install uv if you haven't already
pip install uv

# Build a wheel
uv build --wheel

# Install the wheel
pip install dist/aubio_ledfx-*.whl
```

### Build Options

Common build options (use with `meson setup -Doption=value builddir`):

- `-Dtests=true/false` - Build test suite (default: false)
- `-Ddouble=true/false` - Compile in double precision (default: false)
- `-Dassertions=true/false` - Abort on a wrong index or buffer length, for tests
  (default: false, but always on in debug builds)

Example:
```bash
meson setup builddir -Dtests=true -Dpython=false
meson compile -C builddir
meson test -C builddir
```

### Platform-Specific Notes

**Windows:** Requires MSVC or MinGW-w64. Only a static library and the Python extension are built, no shared library, and `meson install` leaves the static one in `builddir/src`.

**macOS:** Automatically detects and uses the Accelerate framework for optimized FFT operations.

**Linux:** nothing else is needed. Install `libfftw3-dev` for the FFTW3 FFT
implementation (`-Dfftw3f=enabled`, or `-Dfftw3=enabled` in double precision),
and `libopenblas-dev` for BLAS in a few vector operations (`-Dblas=enabled`).

For all the build options and how to link the library, see
[Building the C library](https://ledfx.github.io/aubio-ledfx/building.html).

Citation
--------

The DOI above is the original aubio project's. The manual says [how to cite
aubio](https://ledfx.github.io/aubio-ledfx/about.html#citation).

Homepage
--------

**Original aubio project:** https://aubio.org/
**This fork (aubio-ledfx):** https://github.com/LedFx/aubio-ledfx

License
-------

aubio is free software: you can redistribute it and/or modify it under the
terms of the GNU General Public License as published by the Free Software
Foundation, either version 3 of the License, or (at your option) any later
version.

This fork maintains the same license as the original aubio project.

Contributing
------------

Patches are welcome: see [`CONTRIBUTING.md`](CONTRIBUTING.md).
