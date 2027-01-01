# Collect all source files
aubio_sources = files(
  'aubio_priv.h',
  'cvec.c',
  'fmat.c',
  'fvec.c',
  'lvec.c',
  'mathutils.c',
  'musicutils.c',
  'nn/nn.c',
  'vecutils.c',
)

# Add subdirectory sources
aubio_sources += files(
  'notes/notes.c',
  'notes/notefinder.c',
  'onset/drums.c',
  'onset/onset.c',
  'onset/peakpicker.c',
  'pitch/pitch.c',
  'pitch/pitchfcomb.c',
  'pitch/pitchmcomb.c',
  'pitch/pitchschmitt.c',
  'pitch/pitchspecacf.c',
  'pitch/pitchyin.c',
  'pitch/pitchyinfast.c',
  'pitch/pitchyinfft.c',
  'pitch/pitchpyinfft.c',
  'spectral/awhitening.c',
  'spectral/dct.c',
  'spectral/dct_accelerate.c',
  'spectral/dct_fftw.c',
  'spectral/dct_ipp.c',
  'spectral/fft.c',
  'spectral/filterbank.c',
  'spectral/filterbank_mel.c',
  'spectral/chroma.c',
  'spectral/mfcc.c',
  'spectral/pcen.c',
  'spectral/phasevoc.c',
  'spectral/specdesc.c',
  'spectral/statistics.c',
  'spectral/tss.c',
  'tempo/bandtracker.c',
  'tempo/beatnn.c',
  'tempo/beattracking.c',
  'tempo/livebeat.c',
  'tempo/livebeat_base.c',
  'tempo/sections.c',
  'tempo/tempo.c',
  'temporal/a_weighting.c',
  'temporal/biquad.c',
  'temporal/c_weighting.c',
  'temporal/filter.c',
  'utils/hist.c',
  'utils/log.c',
  'utils/parameter.c',
  'utils/scale.c',
)

# FFT implementation sources
# Always compile plain/ooura as fallback for all cases. Like the other dct_*.c
# files above, dct_ooura.c is empty unless spectral/dct_priv.h chooses it.
aubio_sources += files(
  'spectral/dct_plain.c',
  'spectral/dct_ooura.c',
)

# Include directories
aubio_inc = include_directories('.')

# pffft, bundled (spectral/pffft, see its README): its own target, to keep
# aubio's warning flags off its code and its symbols out of libaubio's ABI
aubio_extra_objects = []
if conf_data.has('HAVE_PFFFT')
  pffft_lib = static_library('aubio_pffft',
    files('spectral/pffft/pffft.c', 'spectral/pffft/pffft_common.c'),
    c_args: ['-DPFFFT_STATIC_DEFINE', '-D_USE_MATH_DEFINES'],
    dependencies: math_dep,
    gnu_symbol_visibility: 'hidden',
    override_options: ['warning_level=0'],
    pic: true,
    install: false,
  )
  aubio_extra_objects += pffft_lib.extract_all_objects(recursive: false)
endif

# ooura's FFT is bundled too, and gets its own target for the warnings' sake.
# Its functions stay visible: they are part of what libaubio exports.
ooura_lib = static_library('aubio_ooura',
  files('spectral/ooura_fft8g.c'),
  c_args: ['-DHAVE_CONFIG_H'],
  include_directories: [aubio_inc, config_inc],
  dependencies: dependencies,
  override_options: ['warning_level=0'],
  pic: true,
  install: false,
)
aubio_extra_objects += ooura_lib.extract_all_objects(recursive: false)

# The network of tempo/livebeat.c, once more for the vector instructions that only
# some x86 processors have. It asks the processor before it uses them.
livebeat_c_args = []
if host_machine.cpu_family() == 'x86_64'
  if cc.get_argument_syntax() == 'msvc'
    livebeat_simd = {'avx2': ['/arch:AVX2'], 'avx512': ['/arch:AVX512']}
  else
    livebeat_simd = {
      'avx2': ['-mavx2', '-mfma', '-mf16c'],
      'avx512': ['-mavx2', '-mfma', '-mf16c', '-mavx512f', '-mprefer-vector-width=512'],
    }
  endif
  # GCC 7 has the flags, but can't ask the processor for VBMI2.
  livebeat_asks = {
    'avx2': '',
    'avx512': '''int main(void) {
      __builtin_cpu_init();
      return __builtin_cpu_supports("avx512vbmi2");
    }''',
  }
  foreach name, args : livebeat_simd
    if cc.has_multi_arguments(args) and (
      cc.get_id() == 'msvc' or livebeat_asks[name] == ''
      or cc.compiles(livebeat_asks[name], name: 'the compiler knows the name avx512vbmi2')
    )
      livebeat_lib = static_library('aubio_livebeat_' + name,
        files('tempo/livebeat_' + name + '.c'),
        c_args: ['-DHAVE_CONFIG_H'] + args,
        include_directories: [aubio_inc, config_inc],
        dependencies: math_dep,
        gnu_symbol_visibility: 'hidden',
        override_options: ['optimization=3'],
        pic: true,
        install: false,
      )
      aubio_extra_objects += livebeat_lib.extract_all_objects(recursive: false)
      livebeat_c_args += '-DLIVEBEAT_HAVE_' + name.to_upper()
    endif
  endforeach
endif

# Build library objects
aubio_lib_objects = static_library('aubio_objects',
  aubio_sources,
  objects: aubio_extra_objects,
  include_directories: [aubio_inc, config_inc],
  dependencies: dependencies,
  c_args: ['-DHAVE_CONFIG_H'] + livebeat_c_args + strict_c_args + numeric_c_args,
  pic: true,
  install: false,
)

# Build static library
libaubio_static = static_library('aubio',
  objects: aubio_lib_objects.extract_all_objects(recursive: true),
  include_directories: [aubio_inc, config_inc],
  dependencies: dependencies,
  install: false,  # Never install static library
)

if host_system == 'windows'
  # On Windows, don't build the shared library since we can't create
  # a proper import library without explicit dllexport declarations.
  # The Python extension and the tests link against the static library.
  libaubio = libaubio_static
else
  libaubio = shared_library('aubio',
    objects: aubio_lib_objects.extract_all_objects(recursive: true),
    include_directories: [aubio_inc, config_inc],
    dependencies: dependencies,
    version: lib_version,
    soversion: version_data.get('lt_cur').to_string(),
    install: true,
    gnu_symbol_visibility: 'default',
  )
endif

# Install headers
install_headers('aubio.h', subdir: 'aubio')

# Install headers from subdirectories, excluding *_priv.h files
subdir_headers = [
  'notes/notes.h',
  'notes/notefinder.h',
  'onset/drums.h',
  'onset/onset.h',
  'onset/peakpicker.h',
  'pitch/pitch.h',
  'pitch/pitchfcomb.h',
  'pitch/pitchmcomb.h',
  'pitch/pitchschmitt.h',
  'pitch/pitchspecacf.h',
  'pitch/pitchyin.h',
  'pitch/pitchyinfast.h',
  'pitch/pitchyinfft.h',
  'pitch/pitchpyinfft.h',
  'spectral/awhitening.h',
  'spectral/dct.h',
  'spectral/fft.h',
  'spectral/filterbank_mel.h',
  'spectral/filterbank.h',
  'spectral/chroma.h',
  'spectral/mfcc.h',
  'spectral/pcen.h',
  'spectral/phasevoc.h',
  'spectral/specdesc.h',
  'spectral/tss.h',
  'tempo/beattracking.h',
  'tempo/livebeat.h',
  'tempo/sections.h',
  'tempo/tempo.h',
  'temporal/a_weighting.h',
  'temporal/biquad.h',
  'temporal/c_weighting.h',
  'temporal/filter.h',
  'utils/hist.h',
  'utils/log.h',
  'utils/parameter.h',
  'utils/scale.h',
  'cvec.h',
  'fmat.h',
  'fvec.h',
  'lvec.h',
  'mathutils.h',
  'musicutils.h',
  'types.h',
  'vecutils.h',
]

foreach header : subdir_headers
  # Get the directory part to maintain structure
  header_dir = ''
  if header.contains('/')
    parts = header.split('/')
    if parts.length() > 1
      header_dir = parts[0]
    endif
  endif

  if header_dir != ''
    install_headers(header, subdir: 'aubio' / header_dir)
  else
    install_headers(header, subdir: 'aubio')
  endif
endforeach

# Declare dependency for use by other parts of the build
aubio_dep = declare_dependency(
  link_with: libaubio,
  include_directories: aubio_inc,
  dependencies: dependencies,
  compile_args: aubio_public_c_args,
)
