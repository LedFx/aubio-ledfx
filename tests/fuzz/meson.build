# libFuzzer harnesses, built with -Dfuzzing=true

fuzz_inc = include_directories('.', '../../src')

fuzz_harnesses = ['specdesc', 'onset', 'pitch', 'tempo']

# A few seconds each, from a fixed seed: this shows that a harness builds and
# runs, and fuzzing takes a longer run by hand. libFuzzer starts with inputs of
# a few bytes, which leave nothing for the signal, unless -len_control=0. The
# limits end an input that takes too much time or memory.
# libFuzzer ends a finding with 77 unless told otherwise, which meson reads as
# "skipped".
fuzz_args = ['-seed=1', '-runs=1000', '-len_control=0', '-max_len=4096',
  '-error_exitcode=1', '-timeout=10', '-rss_limit_mb=1024',
  '-malloc_limit_mb=64']

foreach name : fuzz_harnesses
  fuzz_exe = executable('fuzz-' + name,
    'fuzz-' + name + '.c',
    include_directories: [fuzz_inc, config_inc],
    dependencies: aubio_dep,
    c_args: ['-DHAVE_CONFIG_H=1', '-DAUBIO_UNSTABLE_API=1'] + strict_c_args,
    link_args: ['-fsanitize=fuzzer'],
    install: false,
  )

  test(name, fuzz_exe,
    args: fuzz_args,
    env: ['ASAN_OPTIONS=quarantine_size_mb=32'],
    suite: 'fuzz',
    timeout: 120)
endforeach
