# Instructions for coding agents

aubio-ledfx is a C library that analyzes audio in real time (onsets, tempo,
pitch, notes, spectra), with a Python module on top. It is a maintained fork of
[aubio](https://aubio.org), and [LedFx](https://github.com/LedFx/LedFx) is its
main user. It reads and writes no files, plays no sound and has no command line
programs, and its wheels bundle no other library.

[CONTRIBUTING.md](CONTRIBUTING.md) is for you too. It has the setup, the checks
and tests, the rules for C code and for pull request titles, and what CI runs.
This file adds what is easy to get wrong.

## Before you start

- Prove a fault before you mend it. A fix comes with a test that fails without
  it.
- **Did you find a crash or a memory fault that a caller can trigger?** Don't
  write about it in an issue, a pull request or a commit message. Report it as
  [Security](CONTRIBUTING.md#security) says.
- Change workflows, dependencies and lockfiles only if the task asks for it.
- Leave `CHANGELOG.md` and the version numbers alone: release-please writes them.
  Merging its release pull request publishes to PyPI, which only a maintainer
  does.

## Commands

```sh
mise run setup    # builds the Python module
mise run check    # lint, C style and types
mise run test     # Python tests, then the C tests
```

Without mise, use the `uv` commands in
[Checks and tests](CONTRIBUTING.md#checks-and-tests), never a bare `python` or
`pip`. After a change in C, also run the clang-tidy check, which
`mise run check` leaves out, and the C tests under the
[sanitizers](tests/README.md#sanitizers).

## Where things are

```
src/                 the C library; aubio.h includes all public headers
  spectral/pffft/    third-party code, as is spectral/ooura_fft8g.c: leave it as it is
python/ext/          the Python module: _aubio.pyx and its .pxi files in Cython, and the
                     classes that are still in C
python/lib/          gen_external.py and gen_code.py, which generate the rest of the C
python/lib/aubio/    the Python package and its type stubs (.pyi)
tests/               C tests and fuzzers
python/tests/        Python tests
scripts/             training of the models in the library, and numerical checks; no build
                     runs them
ci/, tools/          what the workflows and checks run
doc/                 the manual (Sphinx) and the C reference's settings (Doxygen)
```

## The C library

- C is in the LLVM style (`.clang-format`): `mise run fix` formats it.
- An object has `new_aubio_X()`, `del_aubio_X()` and `aubio_X_do()`. The `_do`
  functions run in real time: they must not allocate, block or do I/O.
- Use `smpl_t`, not `float` or `double`: `-Ddouble=true` changes its size, and CI
  tests both.
- The FFT differs by platform: Accelerate in the macOS wheels, pffft in the
  others, and FFTW, Intel IPP or ooura in other builds. A test must hold for all
  of them, so compare with a tolerance.
- List a new source file in `src/meson.build`, and a new C test in
  `tests/meson.build`. A new public header is included in `src/aubio.h` and listed
  in `subdir_headers` in `src/meson.build`, which installs it.
- `*_weights.h` and `*_model.h` are made by the scripts that they name. Change the
  script, not the header.
- The three libtool numbers in `VERSION` are changed by hand, when the C ABI
  changes.

## The Python module

- It is being rewritten in Cython, class by class. New bindings are in Cython:
  `onset.pxi` is the pattern, and
  [Writing the Python module](CONTRIBUTING.md#writing-the-python-module) has the
  rules. Name such a class in `default_skip_objects` in `python/lib/gen_external.py`.
- The generator writes the C for the other classes from the headers that
  `src/aubio.h` includes. `python/meson.build` names each `gen-X.c`.
- A new or changed function also needs its type in
  `python/lib/aubio/_aubio.pyi`. CI compares the stubs with the built module.
  Then update `python/tests/snapshot.json`, as
  [CONTRIBUTING.md](CONTRIBUTING.md#tests-that-go-with-a-change) says.
- The free-threaded wheels run without the GIL, so different objects compute at
  the same time. Don't add global state that can change. What users are promised
  is under [Threads](doc/python.rst).
- `pyrefly_errors.json` lists the old type errors. Fix the ones you add, and never
  run `tools/pyrefly_check.py` with `--update-baseline` to get past the check.
  When you mend an old one, the check also fails, until you run
  `uv run --isolated --locked --python 3.12 --only-group typing python tools/pyrefly_check.py --prune-baseline`.
- Most of the Python code comes from upstream and keeps its style. Don't
  reformat it.
