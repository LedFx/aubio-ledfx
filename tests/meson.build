# Tests build file

# Generate test sound file
test_sound_target = '44100Hz_44100f_sine441_stereo.wav'

python3 = find_program('python3', 'python')

test_sound_gen = custom_target('generate_test_sound',
  output: test_sound_target,
  command: [
    python3,
    files('create_tests_source.py'),
    '@OUTPUT@'
  ],
)

# Get the path to the generated test sound
test_sound_path = meson.current_build_dir() / test_sound_target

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
  # Effects tests
  'src/effects/test-pitchshift.c',
  'src/effects/test-timestretch.c',
  # I/O tests
  'src/io/test-sink.c',
  'src/io/test-sink_wavwrite.c',
  'src/io/test-source.c',
  'src/io/test-source_wavread.c',
  # Notes tests
  'src/notes/test-notes.c',
  # Onset tests
  'src/onset/test-drums.c',
  'src/onset/test-drums-kick.c',
  'src/onset/test-onset.c',
  'src/onset/test-peakpicker.c',
  # Pitch tests
  'src/pitch/test-pitch.c',
  'src/pitch/test-pitchfcomb.c',
  'src/pitch/test-pitchmcomb.c',
  'src/pitch/test-pitchschmitt.c',
  'src/pitch/test-pitchspecacf.c',
  'src/pitch/test-pitchyin.c',
  'src/pitch/test-pitchyinfft.c',
  'src/pitch/test-pitchpyinfft.c',
  'src/pitch/test-pitchpyinfft-triangle.c',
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
  # Synth tests
  'src/synth/test-sampler.c',
  'src/synth/test-wavetable.c',
  # Tempo tests
  'src/tempo/test-beattracking.c',
  'src/tempo/test-tempo-advance.c',
  'src/tempo/test-tempo-bar.c',
  'src/tempo/test-tempo-beatnn.c',
  'src/tempo/test-tempo-fills.c',
  'src/tempo/test-tempo-kick.c',
  'src/tempo/test-tempo-loudhats.c',
  'src/tempo/test-tempo-rolling.c',
  'src/tempo/test-sections.c',
  'src/tempo/test-tempo-swing.c',
  'src/tempo/test-tempo-trance.c',
  'src/tempo/test-tempo.c',
  'src/tempo/test-tempo-offbeat.c',
  # Temporal tests
  'src/temporal/test-a_weighting.c',
  'src/temporal/test-biquad.c',
  'src/temporal/test-c_weighting.c',
  'src/temporal/test-filter.c',
  'src/temporal/test-resampler.c',
  # Utils tests
  'src/utils/test-hist.c',
  'src/utils/test-log.c',
  'src/utils/test-parameter.c',
  'src/utils/test-scale.c',
)

# Optional tests based on enabled features
if conf_data.has('HAVE_SNDFILE')
  test_sources += files(
    'src/io/test-sink_sndfile.c',
    'src/io/test-source_sndfile.c',
  )
endif

if conf_data.has('HAVE_LIBAV')
  test_sources += files('src/io/test-source_avcodec.c')
endif

if conf_data.has('HAVE_VORBISENC')
  test_sources += files('src/io/test-sink_vorbis.c')
endif

if conf_data.has('HAVE_FLAC')
  test_sources += files('src/io/test-sink_flac.c')
endif

if host_system == 'darwin' and conf_data.has('HAVE_SOURCE_APPLE_AUDIO')
  test_sources += files(
    'src/io/test-sink_apple_audio.c',
    'src/io/test-source_apple_audio.c',
  )
endif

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
      '-DAUBIO_TESTS_SOURCE=' + test_sound_path,
    ],
    install: false,
  )

  # Test depends on the generated sound file. fft-sizes sweeps every FFT
  # size: 64-86 s under valgrind (sanitizers.yml, --timeout-multiplier=4) on
  # a fast runner, 116-120 s on a slow one, against 4 x 30 s; it gets 4 x
  # 75 s there, and 75 s anywhere else.
  test(test_name, test_exe, depends: test_sound_gen,
    timeout: test_name == 'fft-sizes' ? 75 : 30)
endforeach
