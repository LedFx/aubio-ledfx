# Tests build file

# The test programs get strict_c_args (meson.build), not numeric_c_args: they
# compute and print in double all the time, and casts would only be noise.

# Include directories
tests_inc = include_directories('.', '../src')

# List all test source files explicitly
test_sources = files(
  # Base tests
  'src/test-cvec.c',
  'src/test-fmat.c',
  'src/test-fvec.c',
  'src/test-lvec.c',
  'src/test-mathutils.c',
  'src/test-mathutils-window.c',
  'src/test-vecutils.c',
  'src/test-null-alloc.c',
  # Shared network layers
  'src/nn/test-nn.c',
  # Notes tests
  'src/notes/test-notefinder.c',
  'src/notes/test-notes.c',
  # Onset tests
  'src/onset/test-drums.c',
  'src/onset/test-drums-kick.c',
  'src/onset/test-onset.c',
  'src/onset/test-peakpicker.c',
  # Pitch tests
  'src/pitch/test-pitch.c',
  'src/pitch/test-pitch-edges.c',
  'src/pitch/test-pitchfcomb.c',
  'src/pitch/test-pitchmcomb.c',
  'src/pitch/test-pitchschmitt.c',
  'src/pitch/test-pitchspecacf.c',
  'src/pitch/test-pitchyin.c',
  'src/pitch/test-pitchyinfast.c',
  'src/pitch/test-pitchyinfft.c',
  'src/pitch/test-pitchpyinfft.c',
  'src/pitch/test-pitchpyinfft-triangle.c',
  'src/pitch/test-pitchpyinfft-bandmax.c',
  # Spectral tests
  'src/spectral/test-awhitening.c',
  'src/spectral/test-dct.c',
  'src/spectral/test-fft.c',
  'src/spectral/test-fft-sizes.c',
  'src/spectral/test-filterbank.c',
  'src/spectral/test-filterbank_mel.c',
  'src/spectral/test-filterbank-spans.c',
  'src/spectral/test-mfcc.c',
  'src/spectral/test-chroma.c',
  'src/spectral/test-pcen.c',
  'src/spectral/test-phasevoc.c',
  'src/spectral/test-phasevoc-norm.c',
  'src/spectral/test-specdesc.c',
  'src/spectral/test-tss.c',
  # Tempo tests
  'src/tempo/test-beattracking.c',
  'src/tempo/test-tempo-advance.c',
  'src/tempo/test-tempo-bar.c',
  'src/tempo/test-tempo-beatnn.c',
  'src/tempo/test-tempo-fills.c',
  'src/tempo/test-tempo-human.c',
  'src/tempo/test-tempo-invalid.c',
  'src/tempo/test-tempo-kick.c',
  'src/tempo/test-tempo-loudhats.c',
  'src/tempo/test-tempo-range.c',
  'src/tempo/test-tempo-rolling.c',
  'src/tempo/test-sections.c',
  'src/tempo/test-sections-provisional.c',
  'src/tempo/test-tempo-swing.c',
  'src/tempo/test-tempo-trance.c',
  'src/tempo/test-tempo.c',
  'src/tempo/test-tempo-offbeat.c',
  # Temporal tests
  'src/temporal/test-a_weighting.c',
  'src/temporal/test-biquad.c',
  'src/temporal/test-c_weighting.c',
  'src/temporal/test-filter.c',
  # Utils tests
  'src/utils/test-hist.c',
  'src/utils/test-log.c',
  'src/utils/test-parameter.c',
  'src/utils/test-scale.c',
)

# Build and register each test
foreach test_src : test_sources
  # test-foo.c builds test-foo and registers the test as foo. fs.stem takes
  # the files() object directly; formatting it into a string is deprecated.
  test_exe_name = fs.stem(test_src)
  test_name = test_exe_name.replace('test-', '')

  test_exe = executable(test_exe_name,
    test_src,
    include_directories: [tests_inc, config_inc],
    dependencies: aubio_dep,
    c_args: [
      '-DHAVE_CONFIG_H=1',
      '-DAUBIO_UNSTABLE_API=1',
    ] + strict_c_args,
    install: false,
  )

  # Under Valgrind (build.yml's sanitizers job) the slowest tests took 64 to 126 s
  # each, by the runner: --timeout-multiplier=10 gives them 300 s. fft-sizes,
  # which sweeps every FFT size, needs more than 30 s in other builds too.
  test(test_name, test_exe,
    timeout: test_name == 'fft-sizes' ? 75 : 30)
endforeach

# Not in test_sources: each case ends in an abort that only the assertions
# cause, so it is built only when they are compiled in, and takes the name of
# the case as its argument.
if assertions
  security_exe = executable('test-security-assertions',
    'src/test-security-assertions.c',
    include_directories: [tests_inc, config_inc],
    dependencies: aubio_dep,
    c_args: [
      '-DHAVE_CONFIG_H=1',
      '-DAUBIO_UNSTABLE_API=1',
    ] + strict_c_args,
    install: false,
  )
  foreach name : ['bounds', 'null', 'length', 'fvec-set', 'cvec-norm-set',
      'cvec-phas-set', 'cvec-norm-get', 'cvec-phas-get', 'fmat-set-channel',
      'fmat-set-position', 'fmat-get-channel', 'fmat-get-position',
      'fmat-channel', 'fmat-channel-data', 'lvec-set', 'lvec-get',
      'peakpick-first', 'peakpick-last', 'fft-input', 'fft-compspec',
      'fft-rdo-compspec', 'fft-rdo-output', 'fft-phas', 'fft-norm', 'fft-imag',
      'fft-real', 'pvoc-rdo', 'complex', 'phase', 'wphase', 'specdiff', 'kl',
      'mkl', 'specflux', 'superflux', 'tss-input', 'tss-trans', 'tss-stead',
      'filtfilt', 'notes', 'pitch-slideblock', 'pitchfcomb',
      'pitchmcomb', 'pitchspecacf', 'pitchyin',
      'vecmul-output', 'vecmul-scale', 'moving-thres', 'autocorr']
    test('security-assertions-' + name, security_exe, args: [name])
  endforeach
endif

# alloc-failures makes every allocation of the constructors fail in turn. The
# linker sends the static library's calls to malloc and its kin to the test,
# which only GNU ld and lld can do: other platforms skip it.
wrap_args = []
foreach name : ['malloc', 'calloc', 'free']
  wrap_args += '-Wl,--wrap=' + name
endforeach
foreach prefix : ['fftw_', 'fftwf_']
  foreach name : ['malloc', 'free', 'plan_dft_r2c_1d', 'plan_dft_c2r_1d',
      'plan_r2r_1d', 'destroy_plan']
    wrap_args += '-Wl,--wrap=' + prefix + name
  endforeach
endforeach
if host_system == 'linux' and cc.has_multi_link_arguments(wrap_args)
  test('alloc-failures',
    executable('test-alloc-failures',
      'src/test-alloc-failures.c',
      include_directories: [tests_inc, config_inc, aubio_inc],
      dependencies: dependencies,
      link_with: libaubio_static,
      c_args: aubio_public_c_args + ['-DHAVE_CONFIG_H=1'] + strict_c_args,
      link_args: wrap_args,
      install: false,
    ),
    # 27 s under valgrind, and 95 s on a busy machine
    timeout: 60)
endif
