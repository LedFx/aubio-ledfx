# Testing the C library

The C tests are in `src`, the fuzzers in `fuzz`. For how to run the tests, see
[Checks and tests](../CONTRIBUTING.md#checks-and-tests). This page is about
finding memory errors and undefined behavior with them. The Python tests are in
[`python/tests`](../python/tests).

## Assertions

With the assertions on, a wrong index or length logs a message with the file and
line, then calls `abort()`. This finds a wrong access that stays inside a buffer,
which the sanitizers can't see. They are for tests, not for releases: they end the
program that uses the library.

They are on in debug builds (what meson makes when you name no build type) and
with `-Dassertions=true`, as CI has it under the sanitizers and Valgrind. They
are off in all other builds, also in the wheels.

The macros are at the end of `src/aubio_priv.h`:

| Macro | Fails when |
| --- | --- |
| `AUBIO_ASSERT_BOUNDS(idx, len)` | `idx >= len` |
| `AUBIO_ASSERT_LENGTH(buf, expected)` | `buf->length` is not `expected` |
| `AUBIO_ASSERT(x)` | `x` is false |
| `AUBIO_ASSERT_NOT_NULL(ptr)` | `ptr` is `NULL` |

[Writing C](../CONTRIBUTING.md#writing-c) says where one belongs.

`src/test-security-assertions.c` tests them, one test per case:

```sh
uv run --no-sync meson test -C builddir_asan 'security-assertions-*'
```

A new assertion gets a row in the `cases` table of that file, and its name in the
list in `meson.build`. If another test aborts on an assertion, the length in the
library or in the test is wrong, or the assertion is in the wrong place.

## Sanitizers

CI runs the C tests in the four `Sanitizers (...)` jobs of
[`build.yml`](../.github/workflows/build.yml). A failure on a pull request stops
the merge. The job's log shows the failure, and the full test logs are in the
artifact `sanitizer-logs-<entry name>` on the run's summary page.

To repeat them on Linux:

```sh
uv sync --locked --no-editable --group typing --managed-python --python 3.12
export ASAN_OPTIONS=detect_leaks=1:symbolize=1:abort_on_error=1:detect_stack_use_after_return=1
export UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1:report_error_type=1
```

If mise is not active in your shell, write `mise exec -- uv` for `uv`.

**ASan and UBSan** find buffer overflows, use after free, leaks and undefined
behavior. Run at least these for every change in C. They work on macOS too, there
without `detect_leaks=1`, which Apple's compiler doesn't support:

```sh
uv run --no-sync meson setup builddir_asan -Dtests=true -Dpython=false -Dassertions=true -Db_sanitize=address,undefined -Dbuildtype=debugoptimized
uv run --no-sync meson test -C builddir_asan --timeout-multiplier=4 --print-errorlogs
```

**UBSan, release** finds undefined behavior in optimized code:

```sh
uv run --no-sync meson setup builddir_ubsan -Dtests=true -Dpython=false -Dassertions=true -Db_sanitize=undefined -Dbuildtype=release
uv run --no-sync meson test -C builddir_ubsan --print-errorlogs
```

**Valgrind** (install `valgrind`) fails a test on a memory error, and only lists
leaks:

```sh
uv run --no-sync meson setup builddir_valgrind -Dtests=true -Dpython=false -Dassertions=true -Dbuildtype=debugoptimized
uv run --no-sync meson test -C builddir_valgrind \
  --wrap='valgrind --error-exitcode=1 --track-origins=yes --leak-check=full --show-leak-kinds=definite,possible --errors-for-leak-kinds=none' \
  --timeout-multiplier=10 --print-errorlogs
grep -A 12 -E 'are (definitely|possibly) lost' builddir_valgrind/meson-logs/testlog-valgrind.txt || echo "none found"
```

**MemorySanitizer** (install `clang`, as GCC doesn't have it) finds reads of
memory that was never written. CI's job also compiles the fuzzers, without
running them:

```sh
CC=clang CFLAGS="-Qunused-arguments -fsanitize-memory-track-origins" \
  uv run --no-sync meson setup builddir_msan -Dtests=true -Dpython=false -Dassertions=true -Db_sanitize=memory -Db_lundef=false -Dbuildtype=debugoptimized -Dfuzzing=true
uv run --no-sync meson compile -C builddir_msan
MSAN_SYMBOLIZER_PATH=$(clang --print-prog-name=llvm-symbolizer) \
  uv run --no-sync meson test -C builddir_msan --no-suite fuzz --timeout-multiplier=3 --print-errorlogs
```

- `-Dpython=false`: MemorySanitizer needs all code in the process to be built
  with it, and Python isn't.
- `-Db_lundef=false`: the shared library leaves the sanitizer's functions
  undefined. Only the test programs carry them.
- `-fsanitize-memory-track-origins`: a report says where the unwritten memory
  came from. Meson also tries the compiler without the sanitizer, where this
  option would be an error without `-Qunused-arguments`.
- `MSAN_SYMBOLIZER_PATH`: on systems that have `llvm-symbolizer` only with a
  version in its name, such as Ubuntu, a report would otherwise have addresses
  instead of lines.

## Fuzzing

The libFuzzer harnesses in [`fuzz`](fuzz) make up arguments and audio and give
them to the library, built with ASan and UBSan. There are five: `specdesc`
(spectral descriptors), `onset`, `pitch`, `tempo` and `livebeat`.
[`fuzz.yml`](../.github/workflows/fuzz.yml) runs each for 10 minutes once a week,
and when started by hand (`gh workflow run Fuzzing`).

To build and run one (Linux, with clang):

```sh
uv sync --locked --no-editable --group typing --managed-python --python 3.12
CC=clang uv run --no-sync meson setup builddir_fuzz -Dfuzzing=true -Dpython=false -Dassertions=true -Db_sanitize=address,undefined -Db_lundef=false -Dbuildtype=debugoptimized
uv run --no-sync meson compile -C builddir_fuzz

ASAN_OPTIONS=quarantine_size_mb=32 builddir_fuzz/tests/fuzz/fuzz-pitch -seed=1 -max_total_time=600 -use_cmp=0 -len_control=0 -max_len=4096 -timeout=10 -rss_limit_mb=1024 -malloc_limit_mb=64
```

`uv run --no-sync meson test -C builddir_fuzz --suite fuzz` runs all five for a
few seconds each.

The limits:

- `-len_control=0 -max_len=4096`: inputs of up to 4 KB from the start.
  libFuzzer otherwise begins with a few bytes, which leave nothing for the audio.
- `-timeout=10`, `-rss_limit_mb=1024`, `-malloc_limit_mb=64` and
  `quarantine_size_mb=32`: an input that takes too long or too much memory is a
  finding, and does not take the computer down with it.

Clang's `undefined` includes two checks that GCC's leaves out: conversions of a
float that doesn't fit the integer type, and calls through a function pointer of
another type. A fuzzer can stop at one of these where the C tests, built with
GCC, pass.

### A failed weekly run

The log of a run is public, so it shows only the harness and the seed, and no
input, stack or file is kept. To find the fault again, check out the run's
commit, build as above and run the same command with that harness and seed.
A seed repeats a run only with `-use_cmp=0`, which keeps compared values,
addresses among them, out of new inputs; the build leaves out libFuzzer's stack
depth coverage for the same reason. Use the clang version that the run's Build
step names, as another one can take another path. On a slower computer, give a
larger `-max_total_time`.

libFuzzer prints the report and writes the input to a file such as
`crash-<hash>` (or `timeout-`, `oom-`, `leak-`) in the current directory. To run
one input again:

```sh
ASAN_OPTIONS=quarantine_size_mb=32 builddir_fuzz/tests/fuzz/fuzz-pitch -timeout=10 -rss_limit_mb=1024 -malloc_limit_mb=64 crash-<hash>
```

**A crash can be a security fault. Do not open an issue or a pull request about
it.** Report it privately, as [Security](../CONTRIBUTING.md#security) says. Each
fault gets a C test together with its fix.

To add a harness, write `fuzz/fuzz-NAME.c` with the helpers of `fuzz.h`, and add
`NAME` to `fuzz_harnesses` in `fuzz/meson.build` and to the matrix in `fuzz.yml`.
