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

# ext/_aubio.pyx makes the module, in Cython. Its C gets none of strict_c_args
# (meson.build), as Cython writes it.
add_languages('cython', native: false)
if meson.get_compiler('cython').version().version_compare('<3.3')
  error('The Python bindings need Cython 3.3 or later: pip install "cython>=3.3"')
endif
# the public headers pick smpl_t: the bindings must agree with the library
pyaubio_c_args = aubio_public_c_args + [
  '-DAUBIO_VERSION=' + aubio_version,
  '-DNPY_NO_DEPRECATED_API=NPY_1_7_API_VERSION',
  '-DCYTHON_USE_TYPE_SPECS=1',
]
# Python.h defines _POSIX_C_SOURCE itself (200809L up to 3.14, 202405L from
# 3.15) and Cython's code includes it first. The project-wide define
# (meson.build) would redefine it, so the extension leaves the value to Python.h.
if host_system != 'windows'
  pyaubio_c_args += ['-U_POSIX_C_SOURCE']
endif
# Cython takes smpl_t for a double (ext/libaubio.pxi)
pyaubio_c_args += cc.get_supported_arguments('-Wno-float-conversion')
# The code keeps to Python's stable ABI. Free-threaded Python has none that this
# can use.
if py.get_variable('Py_GIL_DISABLED', 0) != 1
  pyaubio_c_args += ['-DPy_LIMITED_API=0x030B0000']
endif
# Copies in the build directory, where Cython runs: a traceback then says
# python/onset.pxi, and not how to get from there to here.
pyaubio_sources = []
foreach name : [
  '_aubio.pyx',
  'chroma.pxi',
  'convert.pxi',
  'cvec.pxi',
  'dct.pxi',
  'digital_filter.pxi',
  'drums.pxi',
  'fft.pxi',
  'filterbank.pxi',
  'functions.pxi',
  'libaubio.pxi',
  'messages.pxi',
  'mfcc.pxi',
  'notefinder.pxi',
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
  pyaubio_sources += fs.copyfile('ext' / name, name)
endforeach

# For the stable ABI, Python's headers tell MSVC to link python3.lib, which isn't
# where the linker looks. The library of this Python version, which meson links, has
# all that is in it.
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
  include_directories: [include_directories('../src'), numpy_inc, config_inc],
  dependencies: pyaubio_deps,
  cython_args: ['--module-name', 'aubio'], # see _aubio.pyx
  c_args: pyaubio_c_args,
  link_with: pyaubio_link_with,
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
