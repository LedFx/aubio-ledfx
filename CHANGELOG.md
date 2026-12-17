# Changelog

## [0.5.1](https://github.com/LedFx/aubio-ledfx/compare/v0.5.0...v0.5.1) (2026-12-17)


### Bug Fixes

* **tempo,onset:** fast_response off by default; keep onsets before digital silence ([#123](https://github.com/LedFx/aubio-ledfx/issues/123)) ([0ae55c6](https://github.com/LedFx/aubio-ledfx/commit/0ae55c6942b844f64626ec0d53ab27e40d83675b))

## [0.5.0](https://github.com/LedFx/aubio-ledfx/compare/v0.4.13...v0.5.0) (2026-12-17)


### Features

* **onset:** add a SuperFlux log-mel flux method and a low-latency peak picker mode ([#114](https://github.com/LedFx/aubio-ledfx/issues/114)) ([fd00e25](https://github.com/LedFx/aubio-ledfx/commit/fd00e2586a137b8a2bef6ee43870ff40946e2f7b))
* **pitch:** add pyinfft, a streaming probabilistic YIN on top of yinfft ([#118](https://github.com/LedFx/aubio-ledfx/issues/118)) ([870d3a4](https://github.com/LedFx/aubio-ledfx/commit/870d3a4bf80ef47891a298af4daf475c8f8a4c6f))
* **spectral:** add pcen, per-channel energy normalisation for filterbank outputs ([#110](https://github.com/LedFx/aubio-ledfx/issues/110)) ([cf0f777](https://github.com/LedFx/aubio-ledfx/commit/cf0f777979c706ad469ed6c7d88b1cee53942903))
* **tempo:** streaming beat phase output ([#116](https://github.com/LedFx/aubio-ledfx/issues/116)) ([e9e35b7](https://github.com/LedFx/aubio-ledfx/commit/e9e35b78c00b8e5b7c151803bc101dcd79c5ed79))
* **tempo:** tempo prior hint and faster response ([#115](https://github.com/LedFx/aubio-ledfx/issues/115)) ([d45ba0c](https://github.com/LedFx/aubio-ledfx/commit/d45ba0ca77bc2a3a9df6022458ea651edd7fb71e))


### Bug Fixes

* **io:** skip invalid packets in source_avcodec, and settle two stale FIXMEs ([#105](https://github.com/LedFx/aubio-ledfx/issues/105)) ([914814b](https://github.com/LedFx/aubio-ledfx/commit/914814bb5d23b858a135467c9d47b0a7cc62895d))
* **mathutils:** keep fvec_quadratic_peak_mag inside the vector ([#101](https://github.com/LedFx/aubio-ledfx/issues/101)) ([d3398a9](https://github.com/LedFx/aubio-ledfx/commit/d3398a908a7e1ae9fd7fb92479205e8abbc177d3))
* **notes,pitch:** keep low notes, choose the notes onset method, implement the cent unit, and unbias yinfft in the bass ([#119](https://github.com/LedFx/aubio-ledfx/issues/119)) ([9dce1f6](https://github.com/LedFx/aubio-ledfx/commit/9dce1f61bb4282189fd0001606b85e27a9a7377a))
* **onset:** survive 2^32 samples, and make phase-based methods level independent ([#112](https://github.com/LedFx/aubio-ledfx/issues/112)) ([b6f3d76](https://github.com/LedFx/aubio-ledfx/commit/b6f3d76a468b950aba5e450201721eab6f1f74ac))
* **pitch:** yinfft confidence, specacf confidence and small-buffer crashes ([#107](https://github.com/LedFx/aubio-ledfx/issues/107)) ([1db0e88](https://github.com/LedFx/aubio-ledfx/commit/1db0e887a8c838824587aff8965ccb055fadb678))
* **python:** free objects on constructor errors and guard uninitialised objects ([#106](https://github.com/LedFx/aubio-ledfx/issues/106)) ([fb1682f](https://github.com/LedFx/aubio-ledfx/commit/fb1682f4229f698f80581fe297743679bf127ebe))
* **spectral:** correct narrow mel triangles, keep set_power off the caller's spectrum ([#111](https://github.com/LedFx/aubio-ledfx/issues/111)) ([907563f](https://github.com/LedFx/aubio-ledfx/commit/907563f366df4a317a53c534af4071b0f02c5fe0))
* **spectral:** keep filterbank, mfcc and pvoc inside their buffers ([#103](https://github.com/LedFx/aubio-ledfx/issues/103)) ([e313592](https://github.com/LedFx/aubio-ledfx/commit/e313592163b4ffbf94abaf9bca053ce32d4af0b4))
* **tempo:** bound confidence, hold the tempo on silence, and stop overrunning the beat buffer ([#104](https://github.com/LedFx/aubio-ledfx/issues/104)) ([b63a24b](https://github.com/LedFx/aubio-ledfx/commit/b63a24bc643e4b85dc85567e7d49fff9724bd563))
* **tempo:** don't drop beats at the silence gate, and never report a beat as zero ([#113](https://github.com/LedFx/aubio-ledfx/issues/113)) ([e23cc2f](https://github.com/LedFx/aubio-ledfx/commit/e23cc2f321dde2aa76dbecdcaeb4cc406e712e64))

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
