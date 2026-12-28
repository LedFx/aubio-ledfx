aubio-ledfx
===========

[![Documentation](https://readthedocs.org/projects/aubio/badge/?version=latest)](http://aubio.readthedocs.io/en/latest/?badge=latest "Latest documentation")
[![DOI](https://zenodo.org/badge/396389.svg)](https://zenodo.org/badge/latestdoi/396389)

> **Note:** This is a fork of the original [aubio project](https://github.com/aubio/aubio) maintained by the [LedFx](https://github.com/LedFx) team.
>
> **Why this fork exists:**
> - The original aubio project is no longer actively maintained and released
> - We need Python 3.13 support with pre-built wheels on PyPI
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

Its features include onset and pitch detection, tapping the beat and
producing midi streams from live audio.

aubio provide several algorithms and routines, including:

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
[manual](https://aubio.org/manual/latest/) .

## 1.0: analysis only, no file input or output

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

  - [manual](https://aubio.org/manual/latest/), generated with sphinx
  - [developer documentation](https://aubio.org/doc/latest/), generated with Doxygen

The latest version of the documentation can be found at:

  https://aubio.org/documentation

### Building the documentation

The pages above are the original project's. This fork's manual isn't published,
but you can build it, with [mise](https://mise.jdx.dev):

```sh
mise run docs
```

or with [uv](https://docs.astral.sh/uv/) alone:

```sh
uv run --locked --no-editable --python 3.12 --group docs sphinx-build -E -W --keep-going -b html doc doc/_build/html
```

Both compile the Python module first, so they need a C compiler. The pages start
at `doc/_build/html/index.html`. A warning fails the build, in CI too.

Quick Start - Building aubio
----------------------------

aubio uses the [Meson build system](https://mesonbuild.com/) and needs no external libraries. It compiles on Linux, macOS, Windows, and iOS.

### Prerequisites

- **Meson** >= 1.9.0: `pip install "meson>=1.9.0"` or `apt install meson`
- **Ninja**: `pip install ninja` or `apt install ninja-build`
- **C compiler**: GCC, Clang, or MSVC
- **Python** >= 3.11 (for Python bindings)
- **NumPy** (for Python bindings): `pip install numpy`

### Building the C Library

```bash
# Configure the build (without a build type, meson makes a debug build)
meson setup builddir --buildtype=release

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
meson setup builddir -Dtests=true
meson compile -C builddir
meson test -C builddir
```

### Platform-Specific Notes

**Windows:** Requires MSVC or MinGW-w64. The shared library is not built on Windows by default (only static library and Python extension).

**macOS:** Automatically detects and uses the Accelerate framework for optimized FFT operations.

**Linux:** `libfftw3-dev` is the one optional dependency, for the FFTW3 FFT
implementation (`-Dfftw3f=enabled`, or `-Dfftw3=enabled` in double precision).

### Documentation

For comprehensive build documentation, see:
- [`doc/building.rst`](doc/building.rst) - Complete build guide
- [`doc/meson_reference.rst`](doc/meson_reference.rst) - Quick reference for common tasks

Citation
--------

Please use the DOI link above to cite this release in your publications. For
more information, see also the [about
page](https://aubio.org/manual/latest/about.html) in [aubio
manual](https://aubio.org/manual/latest/).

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

Patches are welcome: please fork the latest git repository and create a feature
branch. Submitted requests should pass all continuous integration tests.

- **Pull request titles** follow [Conventional Commits](https://www.conventionalcommits.org/)
  (`fix(tempo): ...`, `feat: ...`, `ci: ...`). PRs are squash-merged with the
  title as the commit message, and a check comments with a suggestion when a
  title does not parse.
- **Checks and tests**: see [how to run them](#checks-and-tests). CI runs the
  same checks, and autofix.ci pushes whatever they can fix to the PR.
  Wheel builds run the Python suite on every platform and fail on any failure.
  A pull request, and a push to `main`, builds what its changes can affect
  (the `Plan` job in `.github/workflows/build.yml` says why). Where the C
  tests run, they also run under sanitizers and Valgrind, and a failure there
  stops a merge.
- **Releases** are made by [release-please](https://github.com/googleapis/release-please):
  it keeps a release PR open with the next version and changelog, built from
  the `fix:`/`feat:` titles on `main`. Merging it tags the release, and CI
  publishes the wheels to PyPI and the GitHub release. Pull requests and pushes
  to `main` build macOS wheels only for macOS-relevant changes (GitHub's macOS
  runners are scarce), so before merging the release PR run CI on `main` by
  hand (`gh workflow run CI --ref main`), which builds every platform, and
  merge only once it passes.
- **Dependencies** (GitHub Actions, `uv.lock`, the tools in `mise.toml`, the
  shared checks) are kept current by Renovate with the shared
  [LedFx policy](https://github.com/LedFx/renovate-config).

### Checks and tests

You need a C compiler. With [uv](https://docs.astral.sh/uv/) alone:

```sh
# Build the Python module, and again whenever its sources changed
uv sync --locked --no-editable --group typing --managed-python --python 3.12

# Python tests, then the C library's
uv run --locked --no-editable --group typing pytest python/tests
uv run --no-sync meson setup builddir_tests -Dtests=true -Dpython=false
uv run --no-sync meson test -C builddir_tests

# Lint and types
uv run --frozen --only-group dev ruff check --fix
uv run --isolated --locked --python 3.12 --only-group typing python tools/pyrefly_check.py --error-stale-baseline
```

CI runs the other checks (actionlint, zizmor, ...).

To run all of them yourself, install [mise](https://mise.jdx.dev). It provides
uv and the other tools, in the versions that CI uses:

```sh
mise install
mise run setup                      # the same uv sync as above
mise run check                      # ruff, Pyrefly, actionlint, zizmor, ...
mise run fix                        # repairs what can be repaired
mise run test                       # the same tests as above
mise run docs                       # builds the documentation, a warning fails it
mise exec -- hk install --mise      # optional: git checks each commit
```

The checks run in [hk](https://hk.jdx.dev), which has no build for Intel Macs.
There, `check` and `fix` don't work: use the uv commands, and leave the other
checks to CI. Most of the checks come from
[LedFx/.github](https://github.com/LedFx/.github#checks); `hk.pkl` names its
commit and adds what only this repository needs.

To see which C code the tests reach, with GCC (CI does the same, as the
artifact `coverage` and in the summary of the run; nothing fails on it):

```sh
cov=$(mktemp -d)   # outside the checkout: meson refuses numpy's headers inside it
UV_PROJECT_ENVIRONMENT="$cov/venv" uv sync --locked --managed-python --python 3.12 --no-install-project --only-group typing --only-group coverage
. "$cov/venv/bin/activate"
uv pip install --no-build-isolation -Cbuild-dir="$cov/build" -Csetup-args=-Db_coverage=true -Csetup-args=-Dtests=true -Csetup-args=-Dbuildtype=debugoptimized .
meson test -C "$cov/build"
(cd python/tests && python -m pytest -q)
mkdir -p coverage
gcovr "$cov/build"   # writes coverage/index.html
deactivate
```

### Speed

To compare the speed of two builds, install each in a virtual environment of
its own, outside the source tree, and give `compare` the two interpreters. Both
environments need the same Python and numpy versions, or their difference counts
as aubio's:

```sh
python tools/bench.py compare /path/to/base/bin/python /path/to/head/bin/python
```

A change is marked as notable only when the timings of the two builds don't
overlap over all rounds. A slowdown of some 10 % can stay unmarked, above all on
a busy machine, and more rounds only widen the ranges: look at the medians too.

A pull request that touches the library gets this table, against its base, in
the summary of its Benchmark run. It only informs: a number never fails it.

### GitHub Copilot Support

This repository includes automated environment setup for GitHub Copilot Coding Agent. The `.github/workflows/copilot-setup-steps.yml` file ensures that Copilot has all necessary build tools, dependencies, and testing infrastructure pre-installed. For details, see [`.github/COPILOT_SETUP_README.md`](.github/COPILOT_SETUP_README.md).

### Verified production publication

Production keeps `build.yml` and environment `pypi`, with the SHA-pinned
[shared release transaction](https://github.com/LedFx/release-ci) with the
generated native wheel plan and existing `pyproject.toml` metadata. One queued job downloads both
`wheels-*` and `cibw-sdist` from the same tested run. The existing Meson
version guards, C tests, wheel/native dependency and bundled-library/license
contracts are unchanged. Publication targets production PyPI only; manual
workflow runs build and test without publishing.

Production uses a scoped App token plus caller OIDC and GitHub attestations to
validate archive metadata, source/tag, exact hashes and provenance before
publishing the existing release-please draft last. Softprops finalization is
replaced by explicit immutable release-ID finalization, preserving release
notes. Missing drafts/conflicting files fail without creation or clobber.
Matching partial uploads can retry from the original run after checksum checks.
Higher stable drafts/releases veto latest; abandoned newer drafts can delay it
without blocking immutable version publication. Keep snapshots/attestation
bundles and follow the shared recovery guide rather than rebuilding a version.

Wheel support is maintained in `[tool.cibuildwheel]`; platform rows live in
`[[tool.release-ci.targets]]` in `pyproject.toml`. Update the single `wheel-build`
cibuildwheel dependency pin and `uv.lock` together. Planning and builds use that
locked tool and configuration; publication rejects missing platform coverage.
