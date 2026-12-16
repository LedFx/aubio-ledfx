# Changelog

## [0.4.13](https://github.com/LedFx/aubio-ledfx/compare/v0.4.12...v0.4.13) (2026-12-16)


### Bug Fixes

* **build:** let Python.h set _POSIX_C_SOURCE in the extension ([#83](https://github.com/LedFx/aubio-ledfx/issues/83)) ([672a40b](https://github.com/LedFx/aubio-ledfx/commit/672a40b480e2b89d1478f3629633b7e7f1e2814f))
* isolate PyPI upload sidecars from verified distributions ([#66](https://github.com/LedFx/aubio-ledfx/issues/66)) ([5f29159](https://github.com/LedFx/aubio-ledfx/commit/5f29159851c02413a94e7ff95aff7c81d5c25362))
* take window types as const strings, and stop writing through a const log message ([#80](https://github.com/LedFx/aubio-ledfx/issues/80)) ([519e588](https://github.com/LedFx/aubio-ledfx/commit/519e588924ad30064665e74358f18361e38d2641))


### Performance Improvements

* skip the phase in onset and tempo when the descriptor never reads it ([#81](https://github.com/LedFx/aubio-ledfx/issues/81)) ([cd765bc](https://github.com/LedFx/aubio-ledfx/commit/cd765bcefe308e6fa1104ccc968ab64940391f0e))

## [0.4.12](https://github.com/LedFx/aubio-ledfx/compare/v0.4.11...v0.4.12) (2026-10-03)


### Bug Fixes

* copy file paths safely, rejecting paths too long instead of truncating them ([de98bdd](https://github.com/LedFx/aubio-ledfx/commit/de98bdd516ffb83627117ebd292bd1a8b9bd2504))
* design A/C-weighting for any samplerate, and fail cleanly instead of crashing in pitch mcomb ([de98bdd](https://github.com/LedFx/aubio-ledfx/commit/de98bdd516ffb83627117ebd292bd1a8b9bd2504))
* intentional float precision, and the bugs implicit conversions hid (pitch mcomb/schmitt, beat tracker prior, onset/tempo delays, 64-bit wav seeks, long sndfile durations) ([de98bdd](https://github.com/LedFx/aubio-ledfx/commit/de98bdd516ffb83627117ebd292bd1a8b9bd2504))
* **io:** source_apple_audio fails when its path is rejected ([de98bdd](https://github.com/LedFx/aubio-ledfx/commit/de98bdd516ffb83627117ebd292bd1a8b9bd2504))
* **python:** build the bindings in double precision when the library is ([de98bdd](https://github.com/LedFx/aubio-ledfx/commit/de98bdd516ffb83627117ebd292bd1a8b9bd2504))
* **python:** give every CPython slot its exact signature, and build warning-free ([de98bdd](https://github.com/LedFx/aubio-ledfx/commit/de98bdd516ffb83627117ebd292bd1a8b9bd2504))
* **tempo:** unbiased beat period, fair phase choice, window sized in time, latency taken back ([#63](https://github.com/LedFx/aubio-ledfx/issues/63)) ([595c719](https://github.com/LedFx/aubio-ledfx/commit/595c7197857e5e6c2100ed92edf6e27e6dbe4d39))
