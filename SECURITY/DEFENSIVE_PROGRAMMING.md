# Defensive Programming in aubio-ledfx

> **Document Type**: Developer Guide (REQUIRED READING)
> **Last Updated**: 2026-12-28
> **Audience**: All C developers
> **Purpose**: Memory safety and defensive coding patterns

## Table of Contents
1. [When the Assertions Are On](#when-the-assertions-are-on)
2. [Where an Assertion Belongs](#where-an-assertion-belongs)
3. [Security Assertion Macros](#security-assertion-macros)
4. [Which Functions Have Them](#which-functions-have-them)
5. [Input Validation](#input-validation)
6. [Allocation](#allocation)
7. [Loop Bounds](#loop-bounds)
8. [Build and Test](#build-and-test)
9. [Other Security Features](#integration-with-other-security-features)

## When the Assertions Are On

The assertion macros are defined at the end of `src/aubio_priv.h`.

- They are on in debug builds. That is what meson makes when you name no build type.
- They are on in any other build type with `-Dassertions=true`.
- CI turns them on where it runs the C tests under the sanitizers and Valgrind (the
  `sanitizers` job in `.github/workflows/build.yml`).
- They are off otherwise, also in the wheels. The macros then compile to nothing.

When they are on, a wrong index or length logs a message with the file and line,
then calls `abort()`. They are for tests, not for releases: they end the program
that uses the library.

## Where an Assertion Belongs

- `AUBIO_ASSERT_BOUNDS` goes in a function that takes an index.
- `AUBIO_ASSERT_LENGTH` goes in a function that trusts the length of a caller's
  buffer.
- Neither goes where a function refuses or clamps wrong input. That is defined
  behavior, and a public function should do it when callers can get the input
  wrong with ordinary values.
- Do not assert on errors a user can cause, such as a file that can't be opened.

Not every function needs an assertion.

## Security Assertion Macros

### AUBIO_ASSERT_BOUNDS(idx, len)

Fails when `idx >= len`. From `src/cvec.c`:

```c
void cvec_norm_set_sample (cvec_t *s, smpl_t data, uint_t position) {
  AUBIO_ASSERT_BOUNDS (position, s->length);
  s->norm[position] = data;
}
```

### AUBIO_ASSERT_LENGTH(buf, expected)

Fails when `buf->length` is not `expected`. From `aubio_tss_do` in
`src/spectral/tss.c`:

```c
AUBIO_ASSERT_LENGTH(input, o->dev->length);
AUBIO_ASSERT_LENGTH(trans, o->dev->length);
AUBIO_ASSERT_LENGTH(stead, o->dev->length);
```

### AUBIO_ASSERT(x)

Fails when `x` is false. Use it for a condition that is not one index or one exact
length. `aubio_filter_do_filtfilt` in `src/temporal/filter.c` needs a work buffer
at least as long as its input:

```c
AUBIO_ASSERT (tmp->length >= in->length);
```

### AUBIO_ASSERT_NOT_NULL(ptr)

Fails when `ptr` is `NULL`. From `src/fvec.c`:

```c
smpl_t fvec_get_sample(const fvec_t *s, uint_t position) {
  AUBIO_ASSERT_NOT_NULL(s);
  AUBIO_ASSERT_BOUNDS(position, s->length);
  return s->data[position];
}
```

### AUBIO_ASSERT_RANGE(val, min, max)

Fails when `val` is outside `[min, max]`. Nothing uses it: no function of the
library checks the range of a value this way.

## Which Functions Have Them

`git grep -n AUBIO_ASSERT src` lists every one.

| File | BOUNDS | LENGTH | ASSERT | NOT_NULL |
|------|--------|--------|--------|----------|
| `fvec.c` | `fvec_set_sample`, `fvec_get_sample` | | | `fvec_set_sample`, `fvec_get_sample`, `fvec_get_data`, `fvec_print`, `fvec_set_all`, `fvec_zeros`, `fvec_rev`, `fvec_weight`, `fvec_weighted_copy`, `fvec_copy` |
| `cvec.c` | `cvec_{norm,phas}_{set,get}_sample` | | | |
| `fmat.c` | `fmat_{set,get}_sample`, `fmat_get_channel`, `fmat_get_channel_data` | `fmat_vecmul` | | |
| `lvec.c` | `lvec_{set,get}_sample` | | | |
| `mathutils.c` | `fvec_peakpick` | `fvec_moving_thres` (behind `fvec_adapt_thres`) | `fvec_peakpick`, `aubio_autocorr` | |
| `spectral/fft.c` | | `aubio_fft_do_complex`, `aubio_fft_rdo_complex`, `aubio_fft_get_{phas,norm,imag,real}` | | |
| `spectral/phasevoc.c` | | `aubio_pvoc_frame` (behind `aubio_pvoc_do` and `aubio_pvoc_do_norm`), `aubio_pvoc_rdo` | | |
| `spectral/specdesc.c` | | the `complex`, `phase` (also behind `wphase`), `specdiff`, `kl`, `mkl`, `specflux` and `superflux` descriptors | | |
| `spectral/tss.c` | | `aubio_tss_do` | | |
| `pitch/pitch.c` | | | `aubio_pitch_slideblock` | |
| `pitch/pitchfcomb.c` | | | `aubio_pitchfcomb_do` | |
| `pitch/pitchmcomb.c` | | `aubio_pitchmcomb_do` | | |
| `pitch/pitchspecacf.c` | | `aubio_pitchspecacf_do` | | |
| `pitch/pitchyin.c` | | | `aubio_pitchyin_do` | |
| `notes/notes.c` | | `aubio_notes_do` | | |
| `tempo/sections.c` | | | `sections_beat`, `prov_features` | |
| `temporal/filter.c` | | | `aubio_filter_do_filtfilt` | |

## Input Validation

A public function that callers can get wrong with ordinary values should refuse or
clamp the input, in every build. `fvec_copy` refuses buffers of different
lengths:

```c
if (s->length != t->length) {
  AUBIO_ERR("trying to copy %d elements to %d elements \n",
      s->length, t->length);
  return;
}
```

A constructor refuses a size it can't work with. From `new_aubio_pitchyin`:

```c
if ((sint_t)bufsize < 2) {
  AUBIO_ERR ("pitchyin: got buffer_size %d, but can not be < 2\n", bufsize);
  return NULL;
}
```

## Allocation

Check every allocation. On failure, free what was already made and return
`NULL`. From `new_aubio_pitchspecacf`, shortened:

```c
  p->fft = new_aubio_fft (bufsize);
  if (!p->fft) goto beach;
  /* ... the other buffers ... */
  if (!p->win || !p->winput || !p->fftout || !p->sqrmag || !p->acf) goto beach;
  /* ... */
  return p;

beach:
  del_aubio_pitchspecacf (p);
  return NULL;
```

Add each new constructor, and each setter that allocates, to
`tests/src/test-alloc-failures.c`, which makes every one of their allocations
fail in turn.

## Loop Bounds

A loop that reads `data[i + 1]` stops one element early. Write the condition as
`i + 1 < length`: `length - 1` wraps around when an unsigned `length` is 0.

## Build and Test

```bash
# Assertions on: a debug build, meson's default
meson setup builddir -Dtests=true
meson compile -C builddir
meson test -C builddir
```

A release build has them off unless you ask for them, for a test:

```bash
meson setup builddir-release -Dtests=true -Dbuildtype=release -Dassertions=true
meson compile -C builddir-release
meson test -C builddir-release
```

With the assertions on, `meson test` also builds and runs
`tests/src/test-security-assertions.c`, one test per case, named
`security-assertions-*`. To run only those:

```bash
meson test -C builddir 'security-assertions-*'
```

A new assertion gets a row in the `cases` table of that file and its name in the
list in `tests/meson.build`.

If another test aborts on an assertion, either a length in the library or its
test is wrong, or the assertion is in the wrong place.

## Integration with Other Security Features

Defensive programming works best when combined with:

1. **Compiler Security Flags** (see `HARDENING.md`)
   - Stack protection
   - Fortify source
   - Format security

2. **Sanitizers** (see `SANITIZERS.md`)
   - AddressSanitizer
   - UndefinedBehaviorSanitizer
   - Memory sanitizer

3. **Static Analysis**
   - CodeQL runs on this repository (GitHub's default setup, for C, Python and
     the workflows): on pull requests, on main and weekly
   - clang-tidy checks the C library in CI (`tools/clang_tidy_check.py`).
     `clang_tidy_findings.json` counts the findings that were there before; a
     change that adds one fails
   - Cppcheck is planned

## References

- [Secure Coding in C](https://wiki.sei.cmu.edu/confluence/display/c/SEI+CERT+C+Coding+Standard)
- [Defensive Programming](https://en.wikipedia.org/wiki/Defensive_programming)
- [MISRA C Guidelines](https://www.misra.org.uk/)
