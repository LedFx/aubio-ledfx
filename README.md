aubio-ledfx
===========

[![DOI](https://zenodo.org/badge/396389.svg)](https://zenodo.org/badge/latestdoi/396389)

> **Note:** This is a fork of the original [aubio project](https://github.com/aubio/aubio) maintained by the [LedFx](https://github.com/LedFx) team.
>
> **Why this fork exists:**
> - The original aubio project is no longer actively maintained and released
> - We need pre-built wheels on PyPI for current Pythons (3.11 to 3.15)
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

From 1.0, aubio-ledfx has no file input or output. The source and sink
classes, the effects built on Rubber Band, the synthesis classes and the
command line tools have been removed. These were the only parts that needed
libsndfile, libsamplerate, FFmpeg, Vorbis, FLAC or Rubber Band. Without them
the wheels have no bundled libraries: the Linux x86_64 wheel went from 14.5 MB
in 0.6.0 to 2.2 MB in 1.0.0. The analysis API (onset, pitch, tempo, notes, pvoc,
filterbank, mfcc, pcen, digital_filter and the other classes and functions)
is unchanged.

| Removed in 1.0 | Use instead |
| --- | --- |
| `aubio.source` (read and decode audio files) | [soundfile](https://pypi.org/project/soundfile/) (`soundfile.read`, or `soundfile.blocks(path, blocksize=hop_size, fill_value=0)` for hop-sized blocks); [PyAV](https://pypi.org/project/av/) for AAC/M4A, MP4 and other FFmpeg formats |
| resampling in `aubio.source(path, samplerate)` | [soxr](https://pypi.org/project/soxr/) or [samplerate](https://pypi.org/project/samplerate/) |
| `aubio.sink` (write audio files) | `soundfile.write` |
| `aubio.pitchshift`, and `aubio_timestretch` in C (Rubber Band) | [pylibrb](https://pypi.org/project/pylibrb/), or `librosa.effects.pitch_shift` / `time_stretch` |
| `aubio.sampler`, `aubio.wavetable` | numpy |
| `aubio.slice_source_at_stamps` | soundfile, slicing the array at the stamps |
| the `aubio` and `aubiocut` commands, and the C tools (`aubioonset`, `aubiopitch`, `aubiotrack`, `aubionotes`, `aubiomfcc`, `aubioquiet`) | no replacement here: pin `aubio-ledfx<1` |

The C library has lost `aubio_source_*`, `aubio_sink_*`, `aubio_resampler_*`,
`aubio_pitchshift_*`, `aubio_timestretch_*`, `aubio_sampler_*` and
`aubio_wavetable_*`, and their headers; its soname version moved on.

An analysis loop that read a file with `aubio.source` reads it with soundfile:

```python
import aubio
import soundfile as sf

hop_size = 512
tempo = aubio.tempo("default", 1024, hop_size, 44100)
for block in sf.blocks("song.wav", blocksize=hop_size, fill_value=0,
                       dtype="float32", always_2d=True):
    tempo(block.mean(axis=1))
    if tempo.is_beat():
        print(tempo.get_last_s())
```

The file must be at the samplerate the objects were made with: resample it
first (soxr) when it is not.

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
- **NumPy** (for the Python module): `pip install numpy`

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

**Linux:** nothing else is needed. Two libraries are optional: `libfftw3-dev`,
for the FFTW3 FFT implementation (`-Dfftw3f=enabled`, or `-Dfftw3=enabled` in
double precision), and `libopenblas-dev`, for BLAS in a few vector operations
(`-Dblas=enabled`).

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
