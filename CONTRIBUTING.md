# Contributing to aubio-ledfx

Thank you for helping. Report bugs and ideas in the
[issues](https://github.com/LedFx/aubio-ledfx/issues). To send a change, fork
the repository, make a branch and open a pull request.

## Set up

You need a C compiler. With [mise](https://mise.jdx.dev), which provides uv and
the other tools in the versions that CI uses:

```sh
mise install
mise run setup
```

With [uv](https://docs.astral.sh/uv/) alone:

```sh
uv sync --locked --no-editable --group typing --managed-python --python 3.12
```

Both build the Python module. Build it again whenever its sources change. Meson,
Cython, Python and NumPy come with the uv sync.

The checks run in [hk](https://hk.jdx.dev), which has no build for Intel Macs.
There, `mise run check`, `mise run fix` and `hk install` don't work: use the uv
commands, and leave the other checks to CI.

## Checks and tests

With mise:

```sh
mise run check                      # ruff, clang-format, Pyrefly, ...
mise run fix                        # repairs what can be repaired
mise run test                       # Python tests, then the C library's
mise run docs                       # builds the manual, a warning fails it
mise exec -- hk install --mise      # optional: git checks each commit
```

With uv alone:

```sh
# Python tests, then the C library's
uv run --locked --no-editable --group typing pytest python/tests
uv run --no-sync meson setup builddir_tests -Dtests=true -Dpython=false
uv run --no-sync meson test -C builddir_tests

# Lint, the C style and types
uv run --frozen --only-group dev ruff check --fix
git ls-files -z 'src/*.[ch]' 'tests/*.[ch]' | xargs -0 uv run --frozen --only-group dev clang-format -i
uv run --isolated --locked --python 3.12 --only-group typing python tools/pyrefly_check.py --error-stale-baseline

# clang-tidy on the C library (Linux only; mise run check leaves it out)
uv run --isolated --locked --python 3.12 --only-group clang-tidy python tools/clang_tidy_check.py
```

CI runs the other checks (actionlint, zizmor, ...). Most of the checks come from
[LedFx/.github](https://github.com/LedFx/.github#checks); `hk.pkl` names its
commit and adds what only this repository needs.

The clang-tidy check fails when a file has more, or fewer, findings of a check
than `clang_tidy_findings.json` says. After fixing some, or moving or renaming
code, add `--update-baseline` to the command and commit the file. Do the same
when the merge queue or `main` fails because two pull requests changed the same
number. When clang-tidy is wrong about a new finding, mark its line with
`// NOLINT(check-name)` and the reason. The check builds the default Linux
configuration, so it doesn't cover the FFTW, IPP and Accelerate sources, nor
the tests and the fuzzers.

For a change in C, also run the C tests with AddressSanitizer and
UndefinedBehaviorSanitizer. [tests/README.md](tests/README.md#sanitizers) has the
commands, and those for CI's other runs, Valgrind and the fuzzers.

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

### What CI runs

CI must pass before a pull request is merged. It runs:

- The same checks. autofix.ci pushes what they can repair to the pull request.
- The C tests, where a compiler warning fails, and the C tests again under the
  sanitizers and Valgrind (the `Sanitizers (...)` jobs).
- clang-tidy on the C library, where a new finding fails.
- The Python tests in double precision, and the type stubs
  (`python/lib/aubio/*.pyi`) against the built module, whose build fails on a
  compiler warning too.
- Wheel builds, which run the Python tests on every platform and in every Python
  version, and fail on any failure.
- The manual and the C reference (the `Documentation` job). A warning fails it.

CodeQL checks C, Python and the workflows on pull requests, on `main` and weekly.
It is GitHub's default setup, so it has no workflow file here.

Two jobs only inform and never stop a merge: `Coverage`, and the `Benchmark`
workflow (see [Speed](#speed)). The
[fuzzers](tests/README.md#fuzzing) run once a week, not for pull requests.

A pull request builds what its changes can affect. A push to `main` builds what
changed since the last commit there whose CI passed. The `Plan` job in
`.github/workflows/build.yml` decides, and its comments say why.
An update of a linter, a type checker, clang-tidy, gcovr or Sphinx alone builds
no wheels. A release's version bump runs lint alone (on `main`, when nothing
before it is left to build).
The weekly run and runs by hand build everything. So do release tags, except for
the documentation, which is published after the release. Pull requests leave out
the 32-bit Arm wheels, which can take the longest: they are built after the merge.

GitHub's macOS runners are scarce, so a pull request gets macOS wheels only for
changes that matter to macOS, and may be merged without them when GitHub has no
Mac free. `CI passed` is then green, with a warning that names what is missing.
Before you merge a change made for macOS, ask for a Mac again:
`gh run rerun RUN_ID --failed`. A macOS job that had a runner has to succeed. The
release pull request, `main` and releases never pass without their macOS wheels.

With a [merge queue](https://github.com/LedFx/.github/blob/main/docs/merge-queue.md)
on `main`, a pull request still runs all of this. To stay short, the queue runs
only what two pull requests most easily break together: the checks and, where the
changes call for them, the release build of the C tests, clang-tidy, the type
stubs, and the Linux x86_64 and Windows wheels. The push to `main` of a commit the
queue tested leaves out the jobs that passed there. It runs the rest that its
changes call for: the sanitizers, Valgrind, the other builds of the C tests, the
documentation, the 64-bit and 32-bit Arm wheels for Linux and, for the same
changes as on a pull request, macOS wheels (for a release, nothing). So a failure
there, or a missing Mac, shows on `main`, after the merge.

## Speed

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

## Building the documentation

To build the manual, use [mise](https://mise.jdx.dev):

```sh
mise run docs
```

or with [uv](https://docs.astral.sh/uv/) alone:

```sh
uv run --isolated --locked --no-editable --python 3.14 --group docs sphinx-build -E -W --keep-going -b html doc doc/_build/html
```

Both compile the Python module first, so they need a C compiler. The pages start
at `doc/_build/html/index.html`. A warning fails the build, in CI too.

## Writing C

- **Style:** the LLVM style, as `.clang-format` sets it. `mise run fix` formats
  the code. `// clang-format off` and `on` are only for tables whose columns a
  reader compares. For `git blame` to skip the commit that formatted the code,
  run `git config blame.ignoreRevsFile .git-blame-ignore-revs` (GitHub does it
  by itself).
- **Warnings:** `meson.build` sets which are on (`strict_c_args` and
  `numeric_c_args`; the tests get only some, and the Python module none, as
  Cython writes its C). CI fails on
  a new one with GCC; add `-Dwerror=true` to `meson setup` to get the same.
  Mend one without changing the numbers: a double literal makes `smpl_t` math
  run in double, so writing it as a `float` changes results. A cast is the last
  resort.
- **Input:** where callers can get an argument wrong with ordinary values, a
  public function refuses or clamps it, in every build. A constructor returns
  `NULL` for a size it can't work with. A refusal logs why with
  `AUBIO_ERR`, with the value as the caller gave it: a time in the unit it came in.
  Log nothing after it: the last error is the one that Python raises.
- **Refused settings:** a setter that returns non-zero has changed nothing. Check
  every value, and allocate, before the first change. Add the values that a new
  setter refuses to `tests/src/test-refused-settings.c`. Only a setter that
  clamps, and says so in its header, may return non-zero after a change
  (`aubio_parameter_set_target_value()`).
- **Allocation:** check every one. On failure, free what was already made and
  return `NULL`, without an error. The constructors do this with `goto beach`.
- **Assertions:** `AUBIO_ASSERT_BOUNDS` goes in a function that takes an index, and
  `AUBIO_ASSERT_LENGTH` in one that trusts the length of a caller's buffer. Neither
  goes where a function already refuses or clamps the input. They are
  [for tests only](tests/README.md#assertions).
- **Loops:** a loop that reads `data[i + 1]` runs while `i + 1 < length`. With
  `length - 1`, an unsigned `length` of 0 wraps around.
- **Strings:** no `strcpy`, `strcat`, `sprintf` or `gets`. Leave room for the
  final null byte, and write it.

## Writing the Python module

The module is written in [Cython](https://cython.org): `python/ext/_aubio.pyx` makes
it and includes the `.pxi` files. `onset.pxi` shows how a class looks, and
`functions.pxi` has the functions. A new `.pxi` goes into `python/meson.build` too.
The rules:

- **Write it once:** `shared.pxi` has what every class does, `convert.pxi` the arguments
  and arrays, `messages.pxi` what aubio logs. What a second class needs goes there too.
- **The aubio object** is made in `__cinit__` with `constructor_arguments()` and `made()`,
  freed in `__dealloc__`, and never replaced: so a method uses `self.o` without a check.
  The defaults say which arguments are numbers, where 0 stands for the default, and
  which are texts. `only_size()` is for a class that takes one number. `__init__` has
  only `only_init()`, which refuses a second call.
- **Arguments:** take each as an object and convert it with `as_int()`, `as_count()`,
  `as_float()` or `as_text()`. With `int x`, Cython cuts 1.5 to 1, with `str x` it
  takes `None`, and its errors don't say which argument is wrong. If a method takes
  several, convert all with `as_int()` before `not_negative()` refuses one. Write `/`
  after the arguments of a method: they can't be given by name.
- **Swapped functions:** many of aubio's functions have the same type, so the
  compiler doesn't see when a method calls the wrong one. `test_snapshot.py` finds it
  for `set_x()` and `get_x()`; all others need a test that tells them apart, as those
  in `test_functions.py`.
- **Setters** go through `set_count()`, `set_float()`, `set_floats()` or `set_text()`. A
  class that uses one of these, or of the functions of the next point, goes into the
  list `object_t`.
- **Calls** that take one array and return one go through `from_samples()` or
  `from_spectrum()`, as in `dct.pxi` and `mfcc.pxi`, those that take a `cvec` and an
  array through `from_spectrum_and_values()`. A getter that fills a new array is one
  line with `filled_by()`.
- **Arrays** in any other call go through `input_vector()`, `input_matrix()` or, if any
  length will do, `input_of_any_length()` and then `point_at()`. These can return a
  copy: keep it in a variable until aubio is done. An array that aubio writes into goes
  through `writable_vector()` and, if any length will do, `check_any_length()`. One of
  numbers to convert one by one goes through `as_numbers()`.
- **Errors** say which argument is wrong, what is allowed and what came, with the names
  that the caller wrote: `onset() argument 'buf_size' must be an integer, not float`,
  never `__cinit__()` or `aubio_onset_set_silence`. So `__cinit__` and `__call__` take
  `*args, **kwargs` and read them with `constructor_arguments()` and
  `only_argument()`. Errors that aubio itself logged are given as they are. Each kind
  of error has a row in `python/tests/test_error_texts.py`.
- **Python code runs where you don't expect it:** when an argument is converted,
  a warning given or an object released. It can call any method of the same object.
  And while an array is copied, other threads get in, also into a critical section.
  So get the pointers into the arrays that the object keeps last, and do nothing but
  checks between that and the call into aubio. From the first pointer on, make no
  tuple, list or other object: on Python 3.11 that can start the garbage collector,
  whose callbacks can resize an array. `test_garbage_collector.py` tries it on every
  method that takes an array.
- **A `cvec`** as an argument goes through `input_cvec()`, one that the object keeps
  for its results through `output_cvec()`. Keep the arrays that they return in a
  variable until aubio is done. `tss.pxi` does both.
- **Threads:** call aubio with `self.o`, and read what it writes, only in
  `with cython.critical_section(self):`.
- **Messages:** a call into aubio that can log stands between `begin()` and `done()`,
  `made()` or `refused()`, with nothing else in between. Those come after the critical
  section, as they give aubio's warnings and errors. When a setter fails, the reason
  that aubio logged is the text of the error, also if it logged it as a warning.
  What aubio logs in any other call is lost.
- **Python's C API:** one wheel serves Python 3.11 and every later version, so the
  module may only use what is in the [stable ABI](https://docs.python.org/3/c-api/stable.html)
  of 3.11. The compiler refuses the rest, and each wheel build runs
  [abi3audit](https://github.com/pypa/abi3audit) on it. When support for a version
  ends, raise `limited_api` in `python/meson.build` with `requires-python` and the
  `build` list of `[tool.cibuildwheel]` in `pyproject.toml`. Free-threaded Pythons
  have a wheel each.
- **Docstrings:** every class, method and attribute has one. That of a class starts
  with its signature and says what a call takes and returns: Python doesn't show a
  docstring of `__call__`. Cython adds the signatures of the methods.

## Tests that go with a change

- A fix comes with a test that fails without it. A feature comes with tests of
  what it does.
- C tests are in `tests/src` and registered in `tests/meson.build`. Python tests
  are in `python/tests`.
- Add a new constructor, or a setter that allocates, to
  `tests/src/test-alloc-failures.c`.
- Make a new class a case in `python/tests/test_rest_after_music.py`: when the music
  stops, all it gives has to come to rest. What a class or a new getter keeps on
  purpose goes on a list there, with the reason.
- `python/tests/snapshot.json` holds the Python module's names and default values, and
  what it answers to odd arguments (an error, or a result). When a change means to
  alter one of these, write the file again from the module you built, and check what
  became different:

  ```sh
  uv run --locked --no-editable --group typing python python/tests/test_snapshot.py --update
  git diff python/tests/snapshot.json
  ```

- A change to the Python bindings that means to keep every result: compare two
  builds, each in an environment of its own as for [Speed](#speed). If a value
  differs by even a bit, this prints the first one and exits with 1:

  ```sh
  python tools/compare_bindings.py /path/to/base/bin/python /path/to/head/bin/python
  ```

- A change of behavior, options or setup updates its documents in the same pull
  request.

## Commits and pull request titles

Pull request titles follow
[Conventional Commits](https://www.conventionalcommits.org/)
(`fix(tempo): ...`, `feat: ...`, `ci: ...`). Pull requests are squash-merged with
the title as the commit message. A check fails when a title does not parse, and
its log suggests one that does.

| Type | In the changelog | Version |
| --- | --- | --- |
| `feat` | yes, under Features | minor bump |
| `fix` | yes, under Bug Fixes | patch bump |
| `docs` | yes, under Documentation | patch bump |
| `perf`, `revert` | yes | patch bump |
| `refactor`, `test`, `build`, `ci`, `chore`, `style` | no | no bump |

Put `!` before the colon for a breaking change (`feat!: ...`).

Keep commits small, each one working by itself, because a reviewer reads them.
The title is what stays in the history.

## Security

Report a vulnerability privately, not in an issue or a pull request: use
[this form](https://github.com/LedFx/aubio-ledfx/security/advisories/new), under
the LedFx [security policy](https://github.com/LedFx/.github/blob/main/SECURITY.md).

## For maintainers

- **Releases** are made by [release-please](https://github.com/googleapis/release-please):
  it keeps a release PR open with the next version and changelog, built from
  the `fix:`/`feat:` titles on `main`. Merging it tags the release, and CI
  publishes the wheels to PyPI and the GitHub release. Pull requests and pushes
  to `main` build macOS wheels only for macOS-relevant changes (GitHub's macOS
  runners are scarce). The merge queue builds none. So before merging the
  release PR run CI on `main` by hand (`gh workflow run CI --ref main`), which
  builds every platform, and merge only once it passes. With the merge queue, add
  it when the queue is empty: what is queued ahead of it would be in the release
  but not in its notes.
- **Dependencies** (GitHub Actions, `uv.lock`, the tools in `mise.toml`, the
  shared checks) are kept current by Renovate with the shared
  [LedFx policy](https://github.com/LedFx/renovate-config).
- **Build tools**: the released wheels and CI's source distribution are built
  with the meson, ninja, meson-python and numpy of `uv.lock` (the group
  `build-tools` in `pyproject.toml`), so a new version comes in through a pull
  request. Only the numpy of the 32-bit Arm wheels is set elsewhere, in
  `ci/armv7l-constraints.txt`. A build from source takes what
  `[build-system]` allows.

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
