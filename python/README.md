aubio-ledfx
===========

> **Note:** This is a maintained fork of the original [aubio project](https://github.com/aubio/aubio) by Paul Brossier, maintained by the [LedFx](https://github.com/LedFx) team.
>
> **Why this fork exists:**
> - The original aubio project is no longer actively maintained with regular releases
> - We provide Python 3.11-3.15 and free-threaded 3.14t and 3.15t support with pre-built wheels on PyPI
> - This fork includes the latest fixes and improvements from aubio's main branch
> - LedFx and other projects depend on aubio and need a reliable, up-to-date package
>
> **All credit for aubio goes to the original author Paul Brossier and contributors.**
>
> **Original project:** https://github.com/aubio/aubio
> **This fork:** https://github.com/LedFx/aubio-ledfx
> **PyPI package:** https://pypi.org/project/aubio-ledfx/

---

## About aubio

aubio is a collection of tools for music and audio analysis.

This package integrates the aubio library with [NumPy] to provide a set of
efficient tools to process and analyse audio signals, including:

- high quality phase vocoder, spectral filterbanks, and linear filters
- Mel-Frequency Cepstrum Coefficients and standard spectral descriptors
- detection of note attacks (onset)
- pitch tracking (fundamental frequency estimation)
- beat detection and tempo tracking

It analyses audio you give it as NumPy arrays: read files with soundfile or
PyAV, and live audio with sounddevice or PyAudio.

This fork supports **Python 3.11 through 3.15**, and free-threaded 3.14t and 3.15t, on Linux (x86_64, ARM64; ARMv7 up to 3.14 and 3.14t), macOS (Intel, Apple Silicon), and Windows (AMD64).

Installation
------------

Install from PyPI:

```bash
pip install aubio-ledfx
```

Pre-built wheels are available for:
- **Linux:** x86_64, ARM64 (manylinux); ARMv7 (manylinux_2_31: 32-bit
  Raspberry Pi OS Bullseye and later, CPython 3.11 to 3.14 and 3.14t). numpy publishes
  no ARMv7 wheels, so an installer builds it from source unless it finds one
  elsewhere, such as [piwheels](https://www.piwheels.org/) for Raspberry Pi
  OS's own Python (pip there uses piwheels by default; uv does not read
  pip.conf). The Pi 1 and Zero (ARMv6) have no PyPI wheel; piwheels builds
  aubio-ledfx for them.
- **macOS:** Intel (x86_64), Apple Silicon (ARM64)
- **Windows:** AMD64

Threads
-------

Different objects can be used by different threads at the same time, and on
free-threaded Python they run in parallel. Threads that share an object need a
lock: see [Threads][doc_python_threads] in the module documentation.

1.0: analysis only, no file input or output
-------------------------------------------

From 1.0, aubio-ledfx has no file input or output. The source and sink
classes, the effects built on Rubber Band, the synthesis classes and the
command line tools have been removed. These were the only parts that needed
libsndfile, libsamplerate, FFmpeg, Vorbis, FLAC or Rubber Band. Without them
the wheels have no bundled libraries: the Linux x86_64 wheel is 0.79 MB
(14.5 MB in 0.6.0). The analysis API (onset, pitch, tempo, notes, pvoc,
filterbank, mfcc, pcen, digital_filter and the other classes and functions)
is unchanged.

| Removed in 1.0 | Use instead |
| --- | --- |
| `aubio.source` (read and decode audio files) | [soundfile](https://pypi.org/project/soundfile/) (`soundfile.read`, or `soundfile.blocks(path, blocksize=hop_size, fill_value=0)` for hop-sized blocks); [PyAV](https://pypi.org/project/av/) for AAC/M4A, MP4 and other FFmpeg formats |
| resampling in `aubio.source(path, samplerate)` | [soxr](https://pypi.org/project/soxr/) or [samplerate](https://pypi.org/project/samplerate/) |
| `aubio.sink` (write audio files) | `soundfile.write` |
| `aubio.pitchshift`, `aubio_timestretch` (Rubber Band) | [pylibrb](https://pypi.org/project/pylibrb/), or `librosa.effects.pitch_shift` / `time_stretch` |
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
    if tempo(block.mean(axis=1)):
        print(tempo.get_last_s())
```

The file must be at the samplerate the objects were made with: resample it
first (soxr) when it is not.

Links
-----

- [PyPI package][pypi]
- [module documentation][doc_python]
- [installation instructions][doc_python_install]
- [aubio manual][manual]
- [original aubio homepage][homepage]
- [issue tracker (this fork)][bugtracker]

Demos
-----

A few examples are in the [`python/demos` folder][demos_dir]:

- `demo_filterbank.py`, `demo_filterbank_slaney.py`,
  `demo_filterbank_triangle_bands.py` plot filterbank shapes with [matplotlib]
- `demo_pitch_sinusoid.py`, `demo_yin_compare.py` and `demo_bench_yin.py`
  compare pitch methods on synthetic signals
- `demo_alsa.py` detects pitch in live audio with [pyalsaaudio]
- `demo_keyboard.py` and `demo_miditofreq.py` plot a keyboard and the MIDI to
  frequency conversion

Building from Source
--------------------

This fork uses the [Meson build system](https://mesonbuild.com/) and needs no
external libraries.

### Quick Build

```bash
# Install build dependencies
pip install "meson>=1.9.0" meson-python ninja numpy

# Build and install
pip install .
```

For detailed build instructions, see the [main README](https://github.com/LedFx/aubio-ledfx#readme).

Built with
----------

The core of aubio is written in C for portability and speed. The **pre-built
wheels on PyPI** bundle no other library: each is the extension module and its
Python files.

| Feature | Linux | macOS | Windows | Description |
|---------|:-----:|:-----:|:-------:|-------------|
| Accelerate (vDSP) | — | ✅ | — | Apple's FFT and vector maths |
| pffft | ✅ | — | ✅ | Bundled SIMD FFT (SSE, NEON), power-of-two sizes from 32 |
| ooura | ✅ | — | ✅ | aubio's built-in FFT, for sizes under 32 |

Each wheel build prints meson's feature summary in its CI log, so this table
can be checked against any release's build. Minimum macOS: 10.15 (Intel), 11.0
(Apple Silicon).

These can be enabled when [building from source][doc_building]:

- **FFTW:** `-Dfftw3f=enabled` adds non-power-of-two FFT sizes. The bundled
  pffft measured as fast as FFTW on x86_64, and faster on ARM64, at the usual
  power-of-two sizes.
- **Intel IPP** (Intel's proprietary libraries) and **BLAS:** speed-ups only,
  with no new features.
- **Double precision:** the wheels use single precision (float32).

[pypi]: https://pypi.org/project/aubio-ledfx/
[manual]: https://aubio.org/manual/latest/
[doc_python]: https://aubio.org/manual/latest/python.html
[doc_python_threads]: https://github.com/LedFx/aubio-ledfx/blob/main/doc/python.rst#threads
[doc_python_install]: https://aubio.org/manual/latest/python_module.html
[doc_building]: https://github.com/LedFx/aubio-ledfx#quick-start---building-aubio
[homepage]: https://aubio.org
[NumPy]: https://www.numpy.org
[bugtracker]: https://github.com/LedFx/aubio-ledfx/issues
[matplotlib]: https://matplotlib.org/
[pyalsaaudio]: https://larsimmisch.github.io/pyalsaaudio/
[demos_dir]: https://github.com/LedFx/aubio-ledfx/tree/main/python/demos
