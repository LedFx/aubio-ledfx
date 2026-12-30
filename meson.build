project('aubio', 'c',
  version: '1.1.1', # x-release-please-version
  license: 'GPL-3.0-or-later',
  default_options: [
    'warning_level=2',
    'c_std=c99',
    # The Python module keeps to Python's stable ABI (python/meson.build), but
    # not on free-threaded Python, where Cython can't. It is asked here because
    # meson-python reads this option to name the wheel. It tells meson which
    # Python it builds for by the name "python".
    'python.allow_limited_api=' + (run_command(
      find_program(find_program('python', required: false).found() ? 'python' : 'python3'),
      '-c',
      'import sysconfig; print("false" if sysconfig.get_config_var("Py_GIL_DISABLED") else "true")',
      check: false
    ).stdout().strip() == 'false' ? 'false' : 'true'),
  ],
  meson_version: '>=1.9.0',
)

# Parse version from VERSION file
fs = import('fs')
version_contents = fs.read('VERSION').strip()

version_data = {}
foreach line : version_contents.split('\n')
  if line.contains('=')
    parts = line.split('=')
    key = parts[0]
    value = parts[1]
    if key == 'AUBIO_MAJOR_VERSION'
      version_data += {'major': value.to_int()}
    elif key == 'AUBIO_MINOR_VERSION'
      version_data += {'minor': value.to_int()}
    elif key == 'AUBIO_PATCH_VERSION'
      version_data += {'patch': value.to_int()}
    elif key == 'AUBIO_VERSION_STATUS'
      version_data += {'status': value.strip().strip('\'"')}
    elif key == 'LIBAUBIO_LT_CUR'
      version_data += {'lt_cur': value.to_int()}
    elif key == 'LIBAUBIO_LT_REV'
      version_data += {'lt_rev': value.to_int()}
    elif key == 'LIBAUBIO_LT_AGE'
      version_data += {'lt_age': value.to_int()}
    endif
  endif
endforeach

aubio_version = '@0@.@1@.@2@@3@'.format(
  version_data.get('major'),
  version_data.get('minor'),
  version_data.get('patch'),
  version_data.get('status', '')
)

# Library version (soversion)
lib_version = '@0@.@1@.@2@'.format(
  version_data.get('lt_cur'),
  version_data.get('lt_rev'),
  version_data.get('lt_age')
)

if aubio_version != meson.project_version()
  error('VERSION (' + aubio_version + ') and meson.build (' + meson.project_version() + ') disagree; release-please keeps them in step')
endif

message('Building aubio version: ' + aubio_version)
message('Library version: ' + lib_version)

# Compiler setup
cc = meson.get_compiler('c')
host_system = host_machine.system()

# Ensure POSIX feature macros expose prototypes like strerror_r on glibc
if host_system != 'windows'
  # The Python extension drops this again (python/meson.build): Python.h sets
  # its own value, which differs between Python versions.
  add_project_arguments('-D_POSIX_C_SOURCE=200809L', language: 'c')
endif

# Security hardening compiler flags
# These flags add runtime protections and compile-time checks
# Can be disabled with -Dsecurity_hardening=false if needed for compatibility
if get_option('security_hardening')
  security_flags = []

  # Stack protection - prevents stack buffer overflows
  if cc.has_argument('-fstack-protector-strong')
    security_flags += ['-fstack-protector-strong']
  elif cc.has_argument('-fstack-protector')
    security_flags += ['-fstack-protector']
  endif

  # Fortify source - adds buffer overflow checks for standard library functions
  # Only works in optimized builds (-O1 or higher)
  if get_option('buildtype') != 'plain' and get_option('buildtype') != 'debug'
    if cc.has_argument('-D_FORTIFY_SOURCE=2')
      security_flags += ['-D_FORTIFY_SOURCE=2']
    endif
  endif

  # Format string security - warns about potentially insecure format strings
  if cc.has_argument('-Wformat')
    security_flags += ['-Wformat']
  endif
  if cc.has_argument('-Wformat-security')
    security_flags += ['-Wformat-security']
  endif

  # Treat implicit function declarations as errors (security issue)
  if cc.has_argument('-Werror=implicit-function-declaration')
    security_flags += ['-Werror=implicit-function-declaration']
  endif

  # Additional hardening warnings
  if cc.has_argument('-Warray-bounds')
    security_flags += ['-Warray-bounds']
  endif

  if security_flags.length() > 0
    add_project_arguments(security_flags, language: 'c')
    message('Security hardening flags enabled: ' + ' '.join(security_flags))
  endif
else
  message('Security hardening disabled')
endif

# Position-independent code for shared libraries (security best practice)
# PIE (Position Independent Executable) is handled separately for executables via b_pie option
# Note: -fPIC is automatically handled by meson for shared libraries
# We don't add -pie here as it will be applied at link time for executables only

# Configuration data
conf_data = configuration_data()
conf_data.set('HAVE_CONFIG_H', 1)

# Build type
if get_option('buildtype') == 'debug'
  conf_data.set('DEBUG', 1)
else
  conf_data.set('NDEBUG', 1)
endif

# The index and length checks at the end of src/aubio_priv.h
assertions = get_option('assertions') or get_option('buildtype') == 'debug'
if assertions
  conf_data.set('AUBIO_SECURITY_CHECKS', 1)
endif

# Check for standard headers
check_headers = [
  'stdlib.h',
  'stdio.h',
  'math.h',
  'string.h',
  'limits.h',
  'stdarg.h',
]

foreach h : check_headers
  if cc.has_header(h)
    conf_data.set('HAVE_' + h.to_upper().underscorify(), 1)
  endif
endforeach

# Check for math library
math_dep = cc.find_library('m', required: false)

# Double precision mode
enable_double = get_option('double')
# smpl_t is chosen in the public header types.h, so code built against
# libaubio (its tests here, and users through aubio.pc) must
# see the same HAVE_AUBIO_DOUBLE as the library, not only config.h.
aubio_public_c_args = []
if enable_double
  conf_data.set('HAVE_AUBIO_DOUBLE', 1)
  aubio_public_c_args += ['-DHAVE_AUBIO_DOUBLE=1']
  message('Building in double precision mode')
else
  message('Building in single precision mode')
endif

# Complex number support
if get_option('complex')
  if cc.has_header('complex.h')
    conf_data.set('HAVE_COMPLEX_H', 1)
  endif
endif

# Check for C99 __VA_ARGS__ macros
va_args_code = '''
#include <stdio.h>
#define AUBIO_ERR(...) fprintf(stderr, __VA_ARGS__)
int main(void) { return 0; }
'''
if cc.compiles(va_args_code, name: 'C99 __VA_ARGS__ macro')
  conf_data.set('HAVE_C99_VARARGS_MACROS', 1)
endif

# Memcpy hacks
if get_option('memcpy')
  conf_data.set('HAVE_MEMCPY_HACKS', 1)
endif

# Dependencies
dependencies = [math_dep]

# FFT implementation. FFTW must match the precision (fft.c refuses a
# mismatch): fftw3f for single precision, fftw3 for double. Both default to
# disabled, so the bundled pffft (single precision, below) or ooura is used
# unless FFTW is asked for. pffft was as fast as FFTW on x86_64 and faster on
# ARM64 at 512 to 4096 points; FFTW_ESTIMATE plans are not tuned.
# -Dfftw3f=enabled adds non-power-of-two sizes.
fftw3_dep = dependency('', required: false)
fftw3f_dep = dependency('', required: false)

if not enable_double
  if get_option('fftw3').enabled()
    error('fftw3 is the double-precision FFTW: use -Dfftw3f=enabled, or -Ddouble=true')
  endif
  fftw3f_dep = dependency('fftw3f', version: '>=3.0.0', required: get_option('fftw3f'))
  if fftw3f_dep.found()
    conf_data.set('HAVE_FFTW3F', 1)
    conf_data.set('HAVE_FFTW3', 1)
    dependencies += fftw3f_dep
  endif
else
  if get_option('fftw3f').enabled()
    error('fftw3f is the single-precision FFTW: use -Dfftw3=enabled with -Ddouble=true')
  endif
  fftw3_dep = dependency('fftw3', version: '>=3.0.0', required: get_option('fftw3'))
  if fftw3_dep.found()
    conf_data.set('HAVE_FFTW3', 1)
    dependencies += fftw3_dep
  endif
endif

# Intel IPP
if not get_option('intelipp').disabled()
  ipp_headers = ['ippcore.h', 'ippvm.h', 'ipps.h']
  has_ipp_headers = true
  foreach h : ipp_headers
    if not cc.has_header(h)
      has_ipp_headers = false
    endif
  endforeach

  if has_ipp_headers
    ipp_dep = cc.find_library('ippcore', required: false)
    ippvm_dep = cc.find_library('ippvm', required: false)
    ipps_dep = cc.find_library('ipps', required: false)

    if ipp_dep.found() and ippvm_dep.found() and ipps_dep.found()
      conf_data.set('HAVE_INTEL_IPP', 1)
      dependencies += [ipp_dep, ippvm_dep, ipps_dep]
      message('Intel IPP support: enabled')

      if cc.get_id() == 'msvc'
        conf_data.set('_IPP_SEQUENTIAL_STATIC', 1)
      endif
    endif
  endif
  if get_option('intelipp').enabled() and not conf_data.has('HAVE_INTEL_IPP')
    error('Intel IPP support was requested but its headers or libraries could not be found')
  endif
endif

# MSVC deprecates the standard C and POSIX functions (strncpy, fopen, strdup)
# in favour of its own non-portable variants (strncpy_s, _strdup, ...).
if cc.get_id() == 'msvc'
  add_project_arguments('-D_CRT_SECURE_NO_WARNINGS',
    '-D_CRT_NONSTDC_NO_DEPRECATE', language: 'c')
endif

# smpl_t math stays in smpl_t, and setup math done in double is narrowed
# once, explicitly: an implicit double -> float or float -> integer
# conversion is a mistake to report, as MSVC does by default (C4244, C4305).
add_project_arguments(cc.get_supported_arguments('-Wfloat-conversion'), language: 'c')

# Strict warnings for our own C code, not the bundled one: src/meson.build
# gives them to the library. They are errors only in CI, through meson's own
# -Dwerror=true. Not for MSVC, whose cl reads some of these names as other
# options.
strict_c_args = []
numeric_c_args = []
if cc.get_argument_syntax() == 'gcc'
  strict_c_args = cc.get_supported_arguments(
    '-Wshadow',
    '-Wmissing-prototypes',
    '-Wstrict-prototypes',
    '-Wold-style-definition',
    '-Wcast-qual',
    '-Wpointer-arith',
    '-Wwrite-strings',
    '-Wundef',
    '-Wvla',
    '-Wredundant-decls',
  )
  # about the width of numbers
  numeric_c_args = cc.get_supported_arguments(
    '-Wdouble-promotion',
    '-Wconversion',
  )
endif

# Calling an Apple API newer than the deployment target, without checking
# it's there, makes the library fail to load on older macOS: an error, not a
# warning.
if host_system == 'darwin'
  add_project_arguments(cc.get_supported_arguments('-Werror=unguarded-availability-new'), language: 'c')
endif

# Accelerate framework (macOS)
accelerate_opt = get_option('accelerate').require(host_system == 'darwin',
  error_message: 'the Accelerate framework is only available on macOS')
accelerate_dep = dependency('', required: false)
if not accelerate_opt.disabled()
  accelerate_dep = dependency('Accelerate', required: accelerate_opt)
  if accelerate_dep.found()
    conf_data.set('HAVE_ACCELERATE', 1)
    dependencies += accelerate_dep
    message('Accelerate framework: enabled')
  endif
endif

# pffft (src/spectral/pffft), the FFT of single-precision builds that use no
# FFT library: SIMD (SSE on x86, NEON on ARM) and 3 to 4 times as fast as
# ooura at 1024 to 4096 points. ooura stays for the sizes under 32.
pffft_opt = get_option('pffft')
if (not enable_double and not conf_data.has('HAVE_FFTW3')
    and not conf_data.has('HAVE_ACCELERATE')
    and not conf_data.has('HAVE_INTEL_IPP'))
  if not pffft_opt.disabled()
    conf_data.set('HAVE_PFFFT', 1)
  endif
elif pffft_opt.enabled()
  error('pffft is used by single-precision builds without fftw3f, Accelerate or Intel IPP')
endif

# BLAS, for some vector operations. Accelerate brings its own, and a second
# cblas.h beside it would clash.
if not conf_data.has('HAVE_ACCELERATE')
  blas_dep = dependency('blas', required: get_option('blas'))
  if blas_dep.found()
    foreach h : ['cblas.h', 'openblas/cblas.h', 'atlas/cblas.h']
      # with ATLAS's header, aubio also calls catlas_sset
      extra = h == 'atlas/cblas.h' ? 'catlas_sset(1, 0.f, x, 1);' : ''
      code = '''
        #include <@0@>
        int main(void) {
          float x[1] = {1.f};
          @1@
          return (int)cblas_sdot(1, x, 1, x, 1);
        }
      '''.format(h, extra)
      if cc.links(code, dependencies: blas_dep, name: 'BLAS with ' + h)
        conf_data.set('HAVE_' + h.to_upper().underscorify(), 1)
        conf_data.set('HAVE_BLAS', 1)
        dependencies += blas_dep
        break
      endif
    endforeach
    if not conf_data.has('HAVE_BLAS') and get_option('blas').enabled()
      error('BLAS was requested, but no cblas.h compiles and links with the "blas" library')
    endif
  endif
endif

# Generate config.h
configure_file(
  output: 'config.h',
  configuration: conf_data,
  install: false,
)

# Add configuration include
config_inc = include_directories('.')

# Subdirectories
# libFuzzer steers by which code an input reaches, so the library itself has
# to be instrumented, and this has to come before its targets. UBSan otherwise
# only prints a finding and goes on, which a fuzzer would not notice. The
# stack-depth coverage is off: how deep the stack gets depends on where it
# starts, so on the environment and the command line, and with it the same seed
# would not repeat a run.
if get_option('fuzzing')
  if cc.get_id() != 'clang'
    error('-Dfuzzing=true needs clang, which has libFuzzer; this compiler is ' + cc.get_id())
  endif
  # the shared library leaves libFuzzer's functions to the harnesses
  if get_option('b_lundef')
    error('-Dfuzzing=true needs -Db_lundef=false')
  endif
  add_project_arguments('-fsanitize=fuzzer-no-link', '-fno-sanitize-recover=all',
    '-fno-sanitize-coverage=stack-depth', language: 'c')
endif

subdir('src')

if get_option('fuzzing')
  subdir('tests/fuzz')
endif

if get_option('tests')
  subdir('tests')
endif

# Python bindings
if get_option('python')
  subdir('python')
endif

# pkg-config file
pkg = import('pkgconfig')
pkg.generate(
  libaubio,
  name: 'aubio',
  description: 'a library for audio labelling',
  version: aubio_version,
  filebase: 'aubio',
  subdirs: 'aubio',
  extra_cflags: aubio_public_c_args,
)

# What this build actually uses. Wheel builds print it too (cibuildwheel
# build-verbosity in pyproject.toml), so CI logs show each platform's
# feature set.
if conf_data.has('HAVE_FFTW3F')
  fft_backend = 'fftw3f'
elif conf_data.has('HAVE_FFTW3')
  fft_backend = 'fftw3'
elif conf_data.has('HAVE_ACCELERATE')
  fft_backend = 'Accelerate (vDSP)'
elif conf_data.has('HAVE_INTEL_IPP')
  fft_backend = 'Intel IPP'
elif conf_data.has('HAVE_PFFFT')
  fft_backend = 'pffft, ooura under 32 points (power-of-two sizes only)'
else
  fft_backend = 'ooura (power-of-two sizes only)'
endif

summary({
  'Precision': enable_double ? 'double' : 'single',
  'Security hardening': get_option('security_hardening'),
  'Python bindings': get_option('python'),
  'C tests': get_option('tests'),
  'Assertions': assertions,
}, section: 'Configuration')

summary({
  'FFT': fft_backend,
  'Accelerate (vector ops)': conf_data.has('HAVE_ACCELERATE'),
  'Intel IPP': conf_data.has('HAVE_INTEL_IPP'),
  'BLAS': conf_data.has('HAVE_ACCELERATE') ? 'Accelerate' : conf_data.has('HAVE_BLAS'),
}, section: 'Math')
