# pffft

[pffft](https://github.com/marton78/pffft) v1.3.2 (commit
74d3570c5f291814454447888ae6bcc4d986b4e3), the single-precision FFT and its
SIMD headers only, unchanged. `src/spectral/fft.c` uses it in single-precision
builds without fftw3f, Accelerate or Intel IPP (`-Dpffft`, see
`meson_options.txt`).

Files, from the upstream tree:

- `pffft.c`, `pffft_common.c`, `pffft_priv_impl.h`: `src/`
- `pffft.h`: `include/pffft/`
- `simd/`: the single-precision headers of `src/simd/`
- `LICENSE.txt`: pffft's licence (a BSD-like licence, from FFTPACK)

To update, copy the same files from a newer release and run the C and Python
tests.
