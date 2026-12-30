# Python bindings for aubio

py = import('python').find_installation('python3', modules: ['numpy'], required: true)

cc = meson.get_compiler('c')

# Get numpy include directory
numpy_inc_result = run_command(py,
  ['-c', 'import numpy; print(numpy.get_include())'],
  check: false
)

if numpy_inc_result.returncode() == 0
  # Not is_system: -isystem is searched after Python's headers, and Debian 12
  # and Ubuntu 22.04 have a link to an older numpy among those.
  numpy_inc = include_directories(numpy_inc_result.stdout().strip())
else
  error('NumPy is required for building Python bindings. Please install numpy: pip install numpy')
endif

# The module is being rewritten in Cython, class by class. ext/_aubio.pyx makes
# it and adds what is still in C.
pyaubio_sources = files(
  'ext/aubiomodule.c',
  'ext/aubioproxy.c',
  'ext/py-drums.c',
  'ext/py-notefinder.c',
  'ext/py-filter.c',
  'ext/py-filterbank.c',
  'ext/py-musicutils.c',
  'ext/ufuncs.c',
)

pyaubio_inc = include_directories('ext', '../src')

# Determine if we should build using installed libaubio or embed it
# For now, we'll link against the libaubio we just built
pyaubio_c_args = [
  '-DHAVE_CONFIG_H',
  '-DUSE_LOCAL_AUBIO',
  '-DAUBIO_VERSION=' + aubio_version,
]
# the public headers pick smpl_t: the bindings must agree with the library
pyaubio_c_args += aubio_public_c_args

# strict_c_args (meson.build) but for -Wwrite-strings, as CPython's API takes
# char ** for the names of arguments, and for those that the headers of numpy
# and CPython cause. Not numeric_c_args: Python's floats are double.
foreach arg : strict_c_args
  if arg not in ['-Wwrite-strings', '-Wcast-qual', '-Wundef',
      '-Wstrict-prototypes', '-Wold-style-definition']
    pyaubio_c_args += [arg]
  endif
endforeach

# Python.h defines _POSIX_C_SOURCE itself (200809L up to 3.14, 202405L from
# 3.15) and every extension source includes it first, through aubio-types.h.
# The project-wide define (meson.build) would redefine it in every file, so the
# extension leaves the value to Python.h.
if host_system != 'windows'
  pyaubio_c_args += ['-U_POSIX_C_SOURCE']
endif

# MSVC reads sources and writes string literals in the system code page
# unless told otherwise, which mangles the non-ASCII note names (♯, ♭) and
# paths the bindings pass around (upstream 6595ed6a, gh-293/316/371/385).
if cc.get_id() == 'msvc'
  pyaubio_c_args += ['/utf-8']
endif

# The Cython part. A library of its own, for its own C arguments: none of
# strict_c_args, as Cython writes the C, and Python's stable ABI, which the C
# files above don't keep to. Free-threaded Python has none that this can use.
add_languages('cython', native: false)
if meson.get_compiler('cython').version().version_compare('<3.3')
  error('The Python bindings need Cython 3.3 or later: pip install "cython>=3.3"')
endif
cython_c_args = aubio_public_c_args + [
  '-DNPY_NO_DEPRECATED_API=NPY_1_7_API_VERSION',
  '-DCYTHON_USE_TYPE_SPECS=1',
]
if host_system != 'windows'
  cython_c_args += ['-U_POSIX_C_SOURCE'] # as above
endif
# Cython takes smpl_t for a double (ext/libaubio.pxi)
cython_c_args += cc.get_supported_arguments('-Wno-float-conversion')
if py.get_variable('Py_GIL_DISABLED', 0) != 1
  cython_c_args += ['-DPy_LIMITED_API=0x030B0000']
endif
# Copies in the build directory, where Cython runs: a traceback then says
# python/onset.pxi, and not how to get from there to here.
pyaubio_cython_sources = []
foreach name : [
  '_aubio.pyx',
  'chroma.pxi',
  'convert.pxi',
  'cvec.pxi',
  'dct.pxi',
  'fft.pxi',
  'libaubio.pxi',
  'messages.pxi',
  'mfcc.pxi',
  'notes.pxi',
  'onset.pxi',
  'pcen.pxi',
  'pitch.pxi',
  'pvoc.pxi',
  'sections.pxi',
  'shared.pxi',
  'specdesc.pxi',
  'tempo.pxi',
  'tss.pxi',
]
  pyaubio_cython_sources += fs.copyfile('ext' / name, name)
endforeach
pyaubio_cython = static_library('aubio_cython',
  pyaubio_cython_sources,
  include_directories: [pyaubio_inc, numpy_inc, config_inc],
  dependencies: py.dependency(),
  cython_args: ['--module-name', 'aubio'], # see _aubio.pyx
  c_args: cython_c_args,
  pic: true,
)

# For the stable ABI, Python's headers tell MSVC to link python3.lib, which isn't
# where the linker looks. The C files link the library of this Python version,
# which has all that is in it.
pyaubio_link_args = []
if cc.get_argument_syntax() == 'msvc'
  pyaubio_link_args += ['/NODEFAULTLIB:python3.lib']
endif

# Build Python extension module
# For portable wheels, always link against the static library
# This bundles all aubio code into the Python extension
pyaubio_link_with = libaubio_static
pyaubio_deps = [py.dependency()]
# Add aubio's dependencies directly since we're linking statically
pyaubio_deps += dependencies

py.extension_module('_aubio',
  pyaubio_sources,
  include_directories: [pyaubio_inc, numpy_inc, config_inc],
  dependencies: pyaubio_deps,
  c_args: pyaubio_c_args,
  link_with: pyaubio_link_with,
  link_whole: pyaubio_cython,
  link_args: pyaubio_link_args,
  install: true,
  # Meson tags an extension module 'runtime', like the shared libaubio; this
  # tag lets the wheel install the Python package alone (pyproject.toml
  # [tool.meson-python.args]).
  install_tag: 'python-runtime',
  subdir: 'aubio',
)

# Install Python package files, with the type stubs and the PEP 561 marker
# (py.typed) that tells type checkers to read them
py.install_sources(
  'lib/aubio/__init__.py',
  'lib/aubio/__init__.pyi',
  'lib/aubio/_aubio.pyi',
  'lib/aubio/midiconv.py',
  'lib/aubio/midiconv.pyi',
  'lib/aubio/py.typed',
  subdir: 'aubio',
  pure: false,
)
