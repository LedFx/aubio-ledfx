# Copilot Instructions for aubio-ledfx

## Project Overview

**aubio-ledfx** is a maintained fork of the aubio audio analysis library, providing Python 3.11-3.15 support with pre-built wheels. This fork migrated from waf to the **Meson build system**. Since 1.0 it is analysis only: no file input or output (no source/sink, effects or synthesis), and the wheels need no external libraries.

- **Purpose**: Provide reliable, up-to-date aubio releases for projects like LedFx
- **Core**: C library (`libaubio`) for real-time audio analysis (onset detection, pitch tracking, tempo, MFCC)
- **Python**: NumPy-integrated extension module built via `meson-python`
- **Platforms**: Linux (x64/ARM64), macOS (Intel/Apple Silicon), Windows (AMD64)

## Build System Architecture

### Meson Workflow

**Critical**: This project uses Meson (NOT waf anymore). All build configuration is in `meson.build`, `meson_options.txt`, and `pyproject.toml`.

```bash
# Standard C library build
meson setup builddir
meson compile -C builddir

# Python wheel build (uses meson-python)
pip install .  # or: uv build --wheel
```

### Build Directory Structure

```
builddir/                 # Meson build output (C library)
├── src/                  # Compiled libaubio
└── python/              # Python extension (_aubio.so/.pyd)
```

## Python Package Build

### meson-python Integration

The Python package uses **meson-python** (PEP 517 backend) instead of setuptools:

1. **Entry point**: `pyproject.toml` (NOT `setup.py` - deleted during migration)
2. **Build config**: `python/meson.build` orchestrates:
   - Code generation via `python/lib/gen_external.py` (wraps C API)
   - Static linking against `libaubio_static` for portable wheels
   - NumPy integration (requires `numpy.get_include()`)

3. **Generated code**: `python/gen/gen-*.c` files are auto-generated at build time from `src/aubio.h`

### Critical Build Details

**Windows**: Only static `libaubio.a` is built (no DLL) because aubio lacks `dllexport` declarations. Python extension links statically.

**macOS**:
- Deployment targets: 10.15 (x86_64), 11.0 (ARM64)

## CI/CD (`.github/workflows/build.yml`)

**cibuildwheel** builds wheels for cp311-cp315, cp314t and cp315t on all platforms (ARMv7: no cp315 or cp315t):

```yaml
matrix:
  include:
    - os: ubuntu-latest, arch: x86_64
    - os: ubuntu-24.04-arm, arch: aarch64  # Native ARM (no QEMU!)
    - os: windows-latest, arch: AMD64
    - os: macos-15-intel, arch: x86_64
    - os: macos-latest, arch: arm64
```

**Environment variables matter**:
- `MACOSX_DEPLOYMENT_TARGET`: Platform compatibility (10.15/11.0)

## Key Files & Their Roles

### Build System
- `meson.build`: Root build file, handles dependencies and library compilation
- `src/meson.build`: Compiles libaubio (shared + static), installs headers
- `python/meson.build`: Python extension build, links static libaubio
- `meson_options.txt`: Build options (double precision, FFT backend, dependencies)
- `pyproject.toml`: Python packaging (meson-python backend, cibuildwheel config)

### Code Generation
- `python/lib/gen_external.py`: Parses `src/aubio.h`, generates Python C API wrappers
  - **Removed distutils dependency** (PR #13): Now uses direct compiler detection
  - Generates `gen-onset.c`, `gen-pitch.c`, etc. at build time

## Common Tasks

### Adding a Meson Build Option

1. Add to `meson_options.txt`:
   ```meson
   option('new-feature', type: 'feature', value: 'auto', description: '...')
   ```
2. Use in `meson.build`:
   ```meson
   if get_option('new-feature').enabled()
     conf_data.set('HAVE_NEW_FEATURE', 1)
   endif
   ```

### Testing Locally

```bash
# C tests
meson setup builddir -Dtests=true
meson test -C builddir

# Python tests
pip install -e . --no-build-isolation
pytest python/tests/
```

### Running the Checks

```bash
mise run check   # every check of CI's Lint job: ruff, Pyrefly, actionlint, zizmor, ...
mise run fix     # repairs what can be repaired
```

The README's "Checks and tests" has the commands for uv alone. The checks are in
`hk.pkl`, their tools in `mise.toml`.

### Debugging Build Issues

**Check Meson logs**: `builddir/meson-logs/meson-log.txt` shows dependency detection

**Python build issues**:
- Use `--no-build-isolation` to see environment variables
- Check NumPy is installed: `python -c "import numpy; print(numpy.get_include())"`

## Project-Specific Conventions

### Library Structure
- **Core types**: `fvec_t` (float vector), `cvec_t` (complex), `fmat_t` (matrix) - see `src/types.h`
- **Modules**: Organized by function (`onset/`, `pitch/`, `spectral/`, `temporal/`)
- **Object pattern**: All objects use `new_aubio_<type>()` / `del_aubio_<type>()` / `aubio_<type>_do()` convention

### FFT Backends (Priority Order)
1. **fftw3f** (single precision, recommended)
2. **Accelerate** (macOS, auto-detected)
3. **Intel IPP** (Windows/Linux, optional)
4. **ooura** (fallback, always compiled)

Configured via `meson_options.txt`, detected in `meson.build` lines 229-255.

### Platform-Specific Code Paths

- **macOS**: Uses the Accelerate framework
- **Windows**: `src/utils/windll.c` for DLL entry point, static-only builds
- **All**: Conditional compilation via `config.h` defines (`HAVE_ACCELERATE`, `HAVE_PFFFT`, etc.)

## Migration Context (waf → Meson)

**What changed in PR #13**:
- Removed: `waf`, `wscript*`, `setup.py`, `Makefile`, `python/lib/moresetuptools.py`
- Added: `meson.build` files, `meson_options.txt`, `vcpkg.json`
- Python: Now uses `meson-python` backend (declarative `pyproject.toml`)
- CI: Switched from per-platform matrix to cibuildwheel with vcpkg

**Old commands → New equivalents**:
- `./waf configure` → `meson setup builddir`
- `./waf build` → `meson compile -C builddir`
- `./waf install` → `meson install -C builddir`
- `python setup.py build` → `pip install .`

See `doc/building.rst` for comprehensive command reference.

## When Editing C Code

1. **Header changes**: If modifying `src/aubio.h`, Python wrappers regenerate automatically
2. **New source files**: Add to `aubio_sources` in `src/meson.build`
3. **New dependencies**: Update `dependencies` list in `meson.build`
4. **Config defines**: Use `conf_data.set()` in `meson.build`, access via `config.h`

### Memory Safety Requirements (CRITICAL)

**All C code MUST follow defensive programming patterns**. See `/SECURITY/` directory for comprehensive guidelines.

#### Where an Assertion Belongs

- `AUBIO_ASSERT_BOUNDS` goes in a function that takes an index.
- `AUBIO_ASSERT_LENGTH` goes in a function that trusts the length of a caller's buffer.
- Neither goes where a function refuses or clamps wrong input. That is defined behavior, and a public function should do it when callers can get the input wrong with ordinary values.
- Not for errors a user can cause, such as a file that can't be opened. Not every function needs one.

The assertions are on in debug builds (meson's default) and with `-Dassertions=true`, and off in other builds and in the wheels. A failed one aborts, so they are for tests, not for releases. A new one gets a case in `tests/src/test-security-assertions.c` and `tests/meson.build`.

#### When to Consult Security Documentation

**REQUIRED before writing C code**:
- **`SECURITY/DEFENSIVE_PROGRAMMING.md`** - Memory safety patterns, assertion macros
  - Use for: All new C functions, array operations, pointer handling
  - Contains: AUBIO_ASSERT_* macros, input validation patterns, safe loop bounds

**REQUIRED before committing C code**:
- **`SECURITY/SANITIZERS.md`** - Testing with ASAN/UBSAN
  - Use for: Running tests before commits
  - Command: `meson setup builddir -Db_sanitize=address,undefined -Dtests=true`
  - All C changes must pass sanitizer tests with zero errors

**When reviewing similar code**:
- **`SECURITY/REVIEW.md`** - Historical vulnerability fixes
  - Use for: Understanding past security issues, checking similar patterns
  - Contains: 5 fixed vulnerabilities, safe coding patterns, what NOT to do

**When configuring builds**:
- **`SECURITY/HARDENING.md`** - Compiler security flags
  - Use for: Build setup, CI/CD configuration
  - Contains: Stack protection, fortify source, PIE settings

**Overview and status**:
- **`SECURITY/README.md`** - Quick reference and navigation
- **`SECURITY/STRENGTHENING_SUMMARY.md`** - Current security metrics

#### Critical Memory Safety Patterns

**Vector operations** (fvec, cvec, fmat, lvec):
```c
// A function that takes an index checks it
void cvec_norm_set_sample (cvec_t *s, smpl_t data, uint_t position) {
  AUBIO_ASSERT_BOUNDS (position, s->length);
  s->norm[position] = data;
}
```

**Object constructors**:
```c
// Check all allocations, use goto beach for cleanup
aubio_obj_t *obj = AUBIO_NEW(aubio_obj_t);
if (!obj) return NULL;

obj->buffer = new_fvec(size);
if (!obj->buffer) goto beach;
// ... more allocations

return obj;

beach:
  if (obj->buffer) del_fvec(obj->buffer);
  AUBIO_FREE(obj);
  return NULL;
```

Add each new constructor, and each setter that allocates, to
`tests/src/test-alloc-failures.c`, which makes every one of their allocations
fail in turn.

**Array indexing with lookahead**:
```c
// When accessing data[i+1], stop one early (length - 1 wraps when length is 0)
for (i = 0; i + 1 < length; i++) {
  result[i] = (data[i] + data[i + 1]) / 2.0;
}
```

**String handling**:
```c
// Allocate size+1, use strncpy, explicit null termination
size_t len = strnlen(src, PATH_MAX);
dest = AUBIO_ARRAY(char_t, len + 1);  // +1 for null!
strncpy(dest, src, len);
dest[len] = '\0';  // Explicit termination
```

#### Prohibited Patterns

❌ **Never use**: `strcpy`, `sprintf`, `gets`, `strcat`
❌ **Never**: Access arrays without bounds checking
❌ **Never**: Dereference pointers without NULL checks
❌ **Never**: Allocate `strnlen(...)` bytes - always add +1 for null terminator

#### Testing Checklist

Before committing C code:
- [ ] Added assertions where they belong (see "Where an Assertion Belongs")
- [ ] Built with: `meson setup builddir -Db_sanitize=address,undefined`
- [ ] All tests pass: `meson test -C builddir`
- [ ] Zero sanitizer errors in output
- [ ] Reviewed similar patterns in `SECURITY/REVIEW.md`

See `/SECURITY/README.md` for comprehensive security documentation overview.

## When Editing CI

- **Python versions**: `build = ["cp311-*", ..., "cp314t-*", "cp315-*", "cp315t-*"]` in `pyproject.toml` (ARMv7 skips cp315 and cp315t)
- **Architecture changes**: Update `[[tool.release-ci.targets]]` in `pyproject.toml`
- **Tests**: a failing test fails the wheel build, and with it `CI passed`
- **Tools**: uv comes from mise in every job (`mise.toml`, `mise.lock`), Python from uv

## External References

- Meson docs: https://mesonbuild.com/
- meson-python: https://meson-python.readthedocs.io/
- aubio-ledfx manual: https://ledfx.github.io/aubio-ledfx/

## Questions to Clarify

If you encounter unclear areas, consider:
- Should Windows build shared library with proper exports?
