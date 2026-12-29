# Changelog

## [1.1.1](https://github.com/LedFx/aubio-ledfx/compare/v1.1.0...v1.1.1) (2026-12-29)


### Bug Fixes

* correct the results of vector, window and whitening functions for edge values ([#247](https://github.com/LedFx/aubio-ledfx/issues/247)) ([4be074a](https://github.com/LedFx/aubio-ledfx/commit/4be074ab0b55c308d228afd64e3e7bab65d48e05))
* **dct:** take every size that Accelerate supports, and build with BLAS ([#240](https://github.com/LedFx/aubio-ledfx/issues/240)) ([9152414](https://github.com/LedFx/aubio-ledfx/commit/9152414db8550559abb701fa8444469792bca7b9))
* handle huge settings and samples that aren't finite ([#215](https://github.com/LedFx/aubio-ledfx/issues/215)) ([59d91e7](https://github.com/LedFx/aubio-ledfx/commit/59d91e74af91d61818aa7f92dcb3539d9efb7725))
* handle the smallest sizes, NULL names and odd FFT sizes ([#207](https://github.com/LedFx/aubio-ledfx/issues/207)) ([bd694f7](https://github.com/LedFx/aubio-ledfx/commit/bd694f71f18c674cad07e3d905728aa3e13f9307))
* keep the old setting when notes, onset or tempo refuse a value ([#241](https://github.com/LedFx/aubio-ledfx/issues/241)) ([65ac4eb](https://github.com/LedFx/aubio-ledfx/commit/65ac4eb7ca81dd90ff61fd6597a9c93a461f0b6a))
* **mathutils:** end the search for a power of two above 2^31 ([#208](https://github.com/LedFx/aubio-ledfx/issues/208)) ([a88bba9](https://github.com/LedFx/aubio-ledfx/commit/a88bba9f73dbbf379d5b4772e018c9a57a0a54fb))
* **pitch:** find the right note in specacf ([#209](https://github.com/LedFx/aubio-ledfx/issues/209)) ([7623b45](https://github.com/LedFx/aubio-ledfx/commit/7623b457efcc950f16d74aabb426f60b1f573288))
* **python:** check the size of output arrays ([#243](https://github.com/LedFx/aubio-ledfx/issues/243)) ([65d1b5c](https://github.com/LedFx/aubio-ledfx/commit/65d1b5c0c54c64e4ae9305b4c0f757e71ecdbc8a))
* **python:** correct numbers, sizes and exceptions in the bindings ([#248](https://github.com/LedFx/aubio-ledfx/issues/248)) ([094a893](https://github.com/LedFx/aubio-ledfx/commit/094a893f92f7c2d8b43f500e043c308d91d11c89))
* refuse blocks and spectra of the wrong length ([#246](https://github.com/LedFx/aubio-ledfx/issues/246)) ([fd8f207](https://github.com/LedFx/aubio-ledfx/commit/fd8f2079e2948694ff23fb37f599f8148bef6ec6))
* return NULL when memory runs out, and refuse sizes that wrap around ([#194](https://github.com/LedFx/aubio-ledfx/issues/194)) ([fbc918d](https://github.com/LedFx/aubio-ledfx/commit/fbc918dd076a20ce3fa8f020353fa4e427db56a2))
* **tempo:** count each tatum from the beat, so that lateness doesn't add up ([#252](https://github.com/LedFx/aubio-ledfx/issues/252)) ([fa700fc](https://github.com/LedFx/aubio-ledfx/commit/fa700fc81dbd70000a432d388965515021a1eccf))


### Documentation

* build the manual again, and check it in CI ([#204](https://github.com/LedFx/aubio-ledfx/issues/204)) ([c3a8410](https://github.com/LedFx/aubio-ledfx/commit/c3a84107d0bd4d146aa28464757e1de57a59536d))
* correct the C reference where it didn't match the code ([#256](https://github.com/LedFx/aubio-ledfx/issues/256)) ([80763c5](https://github.com/LedFx/aubio-ledfx/commit/80763c5a5ff8ade37d535873fe71479e4b408711))
* publish the manual, and bring it up to date ([#213](https://github.com/LedFx/aubio-ledfx/issues/213)) ([afdb4de](https://github.com/LedFx/aubio-ledfx/commit/afdb4de5acb13c0be1371fbda240e275425aaf11))
* **python:** give the figures that the C reference gives ([#259](https://github.com/LedFx/aubio-ledfx/issues/259)) ([35380cb](https://github.com/LedFx/aubio-ledfx/commit/35380cbe31fb046c4fa6a80a672bad2abcd9860c))
* **python:** say what notes and tss return, and correct wrong texts ([#254](https://github.com/LedFx/aubio-ledfx/issues/254)) ([48ede2d](https://github.com/LedFx/aubio-ledfx/commit/48ede2d59dcba55d3b012b3352565f75e2f95416))
* say which values are valid, and add a CONTRIBUTING.md ([#217](https://github.com/LedFx/aubio-ledfx/issues/217)) ([adc1fe5](https://github.com/LedFx/aubio-ledfx/commit/adc1fe56aa04bb43209cae4d75b56f1601817564))

## [1.1.0](https://github.com/LedFx/aubio-ledfx/compare/v1.0.0...v1.1.0) (2026-12-27)


### Features

* support free-threaded Python 3.14 and 3.15 ([#184](https://github.com/LedFx/aubio-ledfx/issues/184)) ([1b23f97](https://github.com/LedFx/aubio-ledfx/commit/1b23f97765b95be8de20c95b4819e12b85e791d1))


### Bug Fixes

* **onset:** find the onsets again when the music gets much quieter ([#181](https://github.com/LedFx/aubio-ledfx/issues/181)) ([0ebf709](https://github.com/LedFx/aubio-ledfx/commit/0ebf7097090870ae58d49f652e9010f7280e3b5f))
* **onset:** stop drums from hearing snares in steady hiss ([#180](https://github.com/LedFx/aubio-ledfx/issues/180)) ([238d7f2](https://github.com/LedFx/aubio-ledfx/commit/238d7f210497641b4f7502f93d68fea41da37f16))
* **python:** free the buffer of aubio.window ([#184](https://github.com/LedFx/aubio-ledfx/issues/184)) ([1b23f97](https://github.com/LedFx/aubio-ledfx/commit/1b23f97765b95be8de20c95b4819e12b85e791d1))
* **python:** keep the arrays of a call alive until the call ends ([#184](https://github.com/LedFx/aubio-ledfx/issues/184)) ([1b23f97](https://github.com/LedFx/aubio-ledfx/commit/1b23f97765b95be8de20c95b4819e12b85e791d1))
* **python:** keep the input of min_removal, shift and ishift alive as long as their result ([#184](https://github.com/LedFx/aubio-ledfx/issues/184)) ([1b23f97](https://github.com/LedFx/aubio-ledfx/commit/1b23f97765b95be8de20c95b4819e12b85e791d1))
* refuse a dct input or output of the wrong length instead of reading past its end ([#184](https://github.com/LedFx/aubio-ledfx/issues/184)) ([1b23f97](https://github.com/LedFx/aubio-ledfx/commit/1b23f97765b95be8de20c95b4819e12b85e791d1))
* **sections:** keep the song sections as they were trained ([#183](https://github.com/LedFx/aubio-ledfx/issues/183)) ([3dbe02e](https://github.com/LedFx/aubio-ledfx/commit/3dbe02e68a2880378afe720f152cc6521b21ca46))

## [1.0.0](https://github.com/LedFx/aubio-ledfx/compare/v0.6.0...v1.0.0) (2026-12-21)


### ⚠ BREAKING CHANGES

* remove file input and output, effects and synthesis ([#155](https://github.com/LedFx/aubio-ledfx/issues/155))

### Features

* add notefinder, a multi-note pitch-class tracker after ColorChord ([#159](https://github.com/LedFx/aubio-ledfx/issues/159)) ([a437573](https://github.com/LedFx/aubio-ledfx/commit/a437573ef49fd4a091129dbe0b22d1e6ed53203e))
* publish Linux armv7l wheels for 32-bit Raspberry Pi OS ([#163](https://github.com/LedFx/aubio-ledfx/issues/163)) ([4131816](https://github.com/LedFx/aubio-ledfx/commit/4131816f6b5949cd3722c8dfbe8627db4da2d772))
* remove file input and output, effects and synthesis ([#155](https://github.com/LedFx/aubio-ledfx/issues/155)) ([9ef31f8](https://github.com/LedFx/aubio-ledfx/commit/9ef31f818170f215eaec119647f4797c77a46148))
* **sections:** add an opt-in provisional drop start ([#173](https://github.com/LedFx/aubio-ledfx/issues/173)) ([bdbc615](https://github.com/LedFx/aubio-ledfx/commit/bdbc6150d25bcb535b97a50326a72dcc2e5a93f8))
* **tempo:** add "beatnn", a learned beat activation for the beat tracker (opt-in) ([#149](https://github.com/LedFx/aubio-ledfx/issues/149)) ([f8756b6](https://github.com/LedFx/aubio-ledfx/commit/f8756b646b3b62d212ddf3d098a50b6bce1c5700))


### Bug Fixes

* **onset:** don't let one loud spike hide the onsets after it ([#176](https://github.com/LedFx/aubio-ledfx/issues/176)) ([6ab8d73](https://github.com/LedFx/aubio-ledfx/commit/6ab8d73675e2d3072b2dcaeb173401130ae1efb1))
* **python:** read biquad coefficients at the build's precision ([#162](https://github.com/LedFx/aubio-ledfx/issues/162)) ([3f3ba13](https://github.com/LedFx/aubio-ledfx/commit/3f3ba1381d3d55cdd8803167805dc93cf3bbed57))
* **sections:** leave silence out of the analysis, and retrain ([#170](https://github.com/LedFx/aubio-ledfx/issues/170)) ([0657bcf](https://github.com/LedFx/aubio-ledfx/commit/0657bcfa126db3b80dd01c50146deeb85d6b2277))
* **sections:** recover from samples that are not finite ([#171](https://github.com/LedFx/aubio-ledfx/issues/171)) ([6ec2947](https://github.com/LedFx/aubio-ledfx/commit/6ec29477d6e467731d19458094c5ceea9cc8b940))
* **tempo:** recover from infinite or huge input ([#172](https://github.com/LedFx/aubio-ledfx/issues/172)) ([1acdc7d](https://github.com/LedFx/aubio-ledfx/commit/1acdc7d159a4d414ae9151e5709c72a964d28706))


### Performance Improvements

* **pitch:** let the compiler vectorise pyinfft's Viterbi inner loop ([#161](https://github.com/LedFx/aubio-ledfx/issues/161)) ([a1beee1](https://github.com/LedFx/aubio-ledfx/commit/a1beee15998d6e91c2f920a6d2df9e5848a39ad7))

## [0.6.0](https://github.com/LedFx/aubio-ledfx/compare/v0.5.1...v0.6.0) (2026-12-19)


### Features

* **onset:** kick-not-bass probability and filtered kick in aubio_drums ([#148](https://github.com/LedFx/aubio-ledfx/issues/148)) ([49cb597](https://github.com/LedFx/aubio-ledfx/commit/49cb5970dcefc9213458fa31dc58e2eded7c2be4))
* **onset:** kick, snare and hi-hat onsets from three bands ([#135](https://github.com/LedFx/aubio-ledfx/issues/135)) ([37454e1](https://github.com/LedFx/aubio-ledfx/commit/37454e1ed5e80b06a1e4449d2bdb70ba9d0bf38c))
* **python:** typed API with stubs and named output getters ([#152](https://github.com/LedFx/aubio-ledfx/issues/152)) ([e4de28a](https://github.com/LedFx/aubio-ledfx/commit/e4de28a6aa82f8dd8767689404e138c5dd646cf1))
* **sections:** stream-trained model on 554 tracks and a riser output ([#154](https://github.com/LedFx/aubio-ledfx/issues/154)) ([5134f78](https://github.com/LedFx/aubio-ledfx/commit/5134f786c111cc2269d5d7797caae631fdb210f2))
* **specdesc:** spectral flatness ([#136](https://github.com/LedFx/aubio-ledfx/issues/136)) ([26431f7](https://github.com/LedFx/aubio-ledfx/commit/26431f702c357fa5547bb69bed51b99993dc8044))
* **spectral:** chroma ([#142](https://github.com/LedFx/aubio-ledfx/issues/142)) ([79f5386](https://github.com/LedFx/aubio-ledfx/commit/79f538691b34725e1b8609a72f2b90adf39b84c1))
* **tempo:** advance the reported phase and beats for output latency ([#145](https://github.com/LedFx/aubio-ledfx/issues/145)) ([6e03ce3](https://github.com/LedFx/aubio-ledfx/commit/6e03ce3829251235c623af7b2a96e7016b9c5d70))
* **tempo:** causal song sections from live beats ([#146](https://github.com/LedFx/aubio-ledfx/issues/146)) ([c367507](https://github.com/LedFx/aubio-ledfx/commit/c367507a81f052ca36ed9b5b41b4ef20c0a8d8d2))
* **tempo:** report the position in the bar ([#134](https://github.com/LedFx/aubio-ledfx/issues/134)) ([c837840](https://github.com/LedFx/aubio-ledfx/commit/c8378406b69bc8c406946df02fd2693e5d90478f))


### Bug Fixes

* **onset:** pick peaks in low-latency mode by default ([#140](https://github.com/LedFx/aubio-ledfx/issues/140)) ([f020836](https://github.com/LedFx/aubio-ledfx/commit/f0208368f7810f850281df2f57035b045c5504f9))
* **sections:** analyse a beat on its own hop when tempo advances its phase ([#147](https://github.com/LedFx/aubio-ledfx/issues/147)) ([dc80f6d](https://github.com/LedFx/aubio-ledfx/commit/dc80f6d50381ff9c007249672182172fb3491356))
* **tempo:** count the top band half in the beat phase's vote ([#139](https://github.com/LedFx/aubio-ledfx/issues/139)) ([b2c3f67](https://github.com/LedFx/aubio-ledfx/commit/b2c3f67cd5401c4eec0a2c239b2eff619629b197))
* **tempo:** hold the beat phase through drum fills ([#126](https://github.com/LedFx/aubio-ledfx/issues/126)) ([1f60536](https://github.com/LedFx/aubio-ledfx/commit/1f60536b44cae4431d30cf8a6e306a6c1248ad64))
* **tempo:** keep the beat phase on the kick when an off-beat hi-hat is louder ([#130](https://github.com/LedFx/aubio-ledfx/issues/130)) ([3a8d1c6](https://github.com/LedFx/aubio-ledfx/commit/3a8d1c6bd11619400dbd3836d1ccc0a0dab83e35))
* **tempo:** place fast_response beats where the beat phase wraps ([#125](https://github.com/LedFx/aubio-ledfx/issues/125)) ([ecb963e](https://github.com/LedFx/aubio-ledfx/commit/ecb963e4c351f843221780e79c2b307dc3ae9e62))
* **tempo:** put the beat phase on the kick while the low band pulses steadily ([#138](https://github.com/LedFx/aubio-ledfx/issues/138)) ([71ac921](https://github.com/LedFx/aubio-ledfx/commit/71ac921d1b4e3b44011f3be56056570b82cd6ff2))
* **tempo:** put the beat phase on the strongest pulse near it ([#144](https://github.com/LedFx/aubio-ledfx/issues/144)) ([577b83c](https://github.com/LedFx/aubio-ledfx/commit/577b83cf8d649a38952b5a2d9e1bff052a5cc180))
* **tempo:** report beats where the beat phase wraps without fast_response too ([#129](https://github.com/LedFx/aubio-ledfx/issues/129)) ([a3c169c](https://github.com/LedFx/aubio-ledfx/commit/a3c169cde76045d30da6b38723f079a566ee8457))
* **tempo:** take back the kick's lag behind the strongest pulse ([#151](https://github.com/LedFx/aubio-ledfx/issues/151)) ([6f49e8a](https://github.com/LedFx/aubio-ledfx/commit/6f49e8a9d254149bf58582ebeb71d2d688519bbe))
* **tempo:** turn fast_response back on by default ([#131](https://github.com/LedFx/aubio-ledfx/issues/131)) ([dc335a4](https://github.com/LedFx/aubio-ledfx/commit/dc335a48159d9477ac39375c29dcdb8deda2dbe7))
* **tests:** skip FFT sizes under 32 that the build's backend refuses ([#141](https://github.com/LedFx/aubio-ledfx/issues/141)) ([531327a](https://github.com/LedFx/aubio-ledfx/commit/531327a25d5b5c67497fea25069e5badc76aeee6))


### Performance Improvements

* **fft:** bundle pffft for single-precision builds ([#137](https://github.com/LedFx/aubio-ledfx/issues/137)) ([6d7aa00](https://github.com/LedFx/aubio-ledfx/commit/6d7aa00108f783c18e913708e1260a910a1b1e7d))
* **filterbank:** multiply each filter's nonzero span only ([#132](https://github.com/LedFx/aubio-ledfx/issues/132)) ([6da2e90](https://github.com/LedFx/aubio-ledfx/commit/6da2e905be8c54c2fa18f0db18842f099e12ed37))
* **pitch:** pyinfft's forward filter in linear time ([#133](https://github.com/LedFx/aubio-ledfx/issues/133)) ([4247326](https://github.com/LedFx/aubio-ledfx/commit/4247326cfdb83d5d5e45097e72e71653e57bd103))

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
