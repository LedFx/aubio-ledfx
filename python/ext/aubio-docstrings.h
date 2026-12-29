#define PYAUBIO_notefinder_doc                                                 \
  "notefinder(buf_size=1024, samplerate=44100)\n"                              \
  "\n"                                                                         \
  "Find the pitch classes being played, as up to 12 notes held from hop\n"     \
  "to hop (after ColorChord's note finder).\n"                                 \
  "\n"                                                                         \
  "`notefinder` creates a callable which takes a :class:`cvec` of\n"           \
  "`buf_size` // 2 + 1 bins and returns 12 values, C first: the\n"             \
  "strength (0 to 1) of the strongest note in each pitch class, 0 for\n"       \
  "none. :meth:`get_positions`, :meth:`get_amplitudes`,\n"                     \
  ":meth:`get_slow_amplitudes` and :meth:`get_ids` give the notes\n"           \
  "themselves. Use a window of 4096 or more.\n"                                \
  "\n"                                                                         \
  "The default front end, \"nn\", is a small causal network (two GRU\n"        \
  "layers) that gives the 12 strengths from the spectrum up to\n"              \
  "4.2 kHz and its level; \"dsp\" folds the bands\n"                           \
  "between :meth:`get_fmin` and :meth:`get_fmax` onto one octave and\n"        \
  "picks its peaks. :meth:`set_frontend` also sets that front end's\n"         \
  "threshold, attack, release, jump and silence: set those after it.\n"        \
  "Nothing looks ahead.\n"                                                     \
  "\n"                                                                         \
  "Examples\n"                                                                 \
  "--------\n"                                                                 \
  ">>> n = aubio.notefinder(4096, 30000)\n"                                    \
  ">>> n(aubio.cvec(4096)).shape\n"                                            \
  "(12,)\n"

#define PYAUBIO_drums_doc                                                      \
  "drums(buf_size=1024, hop_size=512, samplerate=44100)\n"                     \
  "\n"                                                                         \
  "Kick, snare and hi-hat onsets from the flux of three bands.\n"              \
  "\n"                                                                         \
  "`drums` creates a callable which takes a :class:`cvec` of\n"                \
  "`buf_size` // 2 + 1 bins and returns 6 values: for the kick (30-120\n"      \
  "Hz), the snare (150-400 Hz with 2-6 kHz) and the hi-hat (8-15 kHz),\n"      \
  "the strength of a hit on this frame (at least 1) or 0, then the three\n"    \
  "onset functions over their recent means (about 1 when nothing\n"            \
  "changes). Nothing looks ahead. These are band onsets, not a drum\n"         \
  "transcription: a bassline moves the kick band too. Tuned with a\n"          \
  "1024-point window at 30 kHz. :meth:`set_threshold` scales the three\n"      \
  "thresholds (0.25 to 4, default 1).\n"                                       \
  "\n"                                                                         \
  "A snare also needs its upper band to vary more than steady noise\n"         \
  "does, which :meth:`set_threshold` does not scale. Hiss has almost no\n"     \
  "snares, nor has a hum with weak harmonics; a mains buzz with strong\n"      \
  "ones still has many, and hiss a few in the 0.8 s after a louder sound.\n"   \
  "\n"                                                                         \
  ":meth:`do_kick` takes the hop's samples as well as its spectrum and\n"      \
  "returns 8 values: the 6 above, then the probability that the kick\n"        \
  "hit of :meth:`get_kick_delay` hops ago was a kick drum and not a bass\n"    \
  "note (0 if that hop had none), and the filtered kick: that hit's\n"         \
  "strength if its probability reached :meth:`get_kick_threshold`\n"           \
  "(0.3 by default), else 0. Both arrive 2 hops after the hit: 33 ms at\n"     \
  "a hop of 500 at 30 kHz, 23 ms at a hop of 512 at 44.1 kHz, on top of\n"     \
  "the 11 to 15 ms the hit itself is late. The immediate kick hit is\n"        \
  "unchanged; use the filtered kick where a bassline must not fire. The\n"     \
  "classifier learns the stream's own kick as it plays: :meth:`reset`\n"       \
  "forgets it, for a new song. Trained at 30 kHz with a 1024-point\n"          \
  "window; at 44.1 kHz with a hop of 512, use a 2048-point window.\n"          \
  "\n"                                                                         \
  "Each value has a getter that reads it from the last call or\n"              \
  ":meth:`do_kick` (:meth:`get_kick`, :meth:`get_snare`,\n"                    \
  ":meth:`get_hat`, :meth:`get_kick_flux`, :meth:`get_snare_flux`,\n"          \
  ":meth:`get_hat_flux`, :meth:`get_kick_probability`,\n"                      \
  ":meth:`get_filtered_kick`), and the constants `drums.KICK` to\n"            \
  "`drums.FILTERED_KICK` index the arrays.\n"                                  \
  "\n"                                                                         \
  "Examples\n"                                                                 \
  "--------\n"                                                                 \
  ">>> d = aubio.drums(1024, 500, 30000)\n"                                    \
  ">>> d(aubio.cvec(1024)).shape\n"                                            \
  "(6,)\n"                                                                     \
  ">>> d.do_kick(aubio.cvec(1024), aubio.fvec(500)).shape\n"                   \
  "(8,)\n"

#define PYAUBIO_sections_doc                                                   \
  "sections(buf_size=1024, hop_size=512, samplerate=44100)\n"                  \
  "\n"                                                                         \
  "Song sections from aubio's live beats: other, buildup, drop or\n"           \
  "breakdown.\n"                                                               \
  "\n"                                                                         \
  "`sections` creates a callable which takes a hop of `hop_size`\n"            \
  "samples and the :class:`tempo` that has just processed it, and\n"           \
  "returns 8 values: the probabilities of other, buildup, drop and\n"          \
  "breakdown (they sum to 1), the intensity (the probabilities weighted\n"     \
  "0.4, 0.6, 1 and 0), the breakdown flag (0 or 1), the drop start (1 on\n"    \
  "the hop where a drop starts) and the riser (0 to 1, see\n"                  \
  ":meth:`get_riser`). They change on the tempo's beats and hold between\n"    \
  "them. The tempo object is only read, so its beats are\n"                    \
  "the same with or without `sections`. :meth:`get_probability`,\n"            \
  ":meth:`get_intensity`, :meth:`get_breakdown`, :meth:`get_drop_start`\n"     \
  "and :meth:`get_riser` read them by name, and the constants\n"               \
  "`sections.OTHER` to `sections.RISER` index the array.\n"                    \
  "\n"                                                                         \
  "Nothing looks ahead: a section change is reported a beat or more\n"         \
  "after it happens, a drop start a median of 1.1 s after it on\n"             \
  "held-out EDM. Trained on EDM at 30 kHz with a 1024-point window and\n"      \
  "a hop of 500; at 44.1 kHz use a hop of 512 and a window of 1024 or\n"       \
  "2048.\n"                                                                    \
  "\n"                                                                         \
  "Examples\n"                                                                 \
  "--------\n"                                                                 \
  ">>> t = aubio.tempo('default', 4096, 500, 30000)\n"                         \
  ">>> s = aubio.sections(1024, 500, 30000)\n"                                 \
  ">>> x = aubio.fvec(500)\n"                                                  \
  ">>> beat = t(x)\n"                                                          \
  ">>> s(x, t).shape\n"                                                        \
  "(8,)\n"

#define PYAUBIO_chroma_doc                                                     \
  "chroma(buf_size=1024, samplerate=44100)\n"                                  \
  "\n"                                                                         \
  "Fold a magnitude spectrum onto the 12 pitch classes.\n"                     \
  "\n"                                                                         \
  "`chroma` creates a callable which takes a :class:`cvec` of\n"               \
  "`buf_size` // 2 + 1 bins and returns 12 values, C first, divided by\n"      \
  "the largest so the strongest pitch class reads 1 (0 in silence).\n"         \
  "Each bin between `fmin` and `fmax` (80 Hz to 1 kHz by default, see\n"       \
  ":meth:`set_range`) adds its power to its two nearest pitch classes,\n"      \
  "with A4 at 440 Hz (:meth:`set_tuning`). Use a window of 4096 or more.\n"    \
  "\n"                                                                         \
  "Examples\n"                                                                 \
  "--------\n"                                                                 \
  ">>> c = aubio.chroma(4096, 30000)\n"                                        \
  ">>> c(aubio.cvec(4096)).shape\n"                                            \
  "(12,)\n"

#define PYAUBIO_dct_doc                                                        \
  "dct(size=1024)\n"                                                           \
  "\n"                                                                         \
  "Compute Discrete Cosine Transforms of type II.\n"                           \
  "\n"                                                                         \
  "Parameters\n"                                                               \
  "----------\n"                                                               \
  "size : int\n"                                                               \
  "    size of the DCT to compute\n"                                           \
  "\n"                                                                         \
  "Example\n"                                                                  \
  "-------\n"                                                                  \
  ">>> d = aubio.dct(16)\n"                                                    \
  ">>> d.size\n"                                                               \
  "16\n"                                                                       \
  ">>> x = aubio.fvec(np.ones(d.size))\n"                                      \
  ">>> d(x)\n"                                                                 \
  "array([4., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0., 0.],\n"  \
  "      dtype=float32)\n"                                                     \
  ">>> d.rdo(d(x))\n"                                                          \
  "array([1., 1., 1., 1., 1., 1., 1., 1., 1., 1., 1., 1., 1., 1., 1., 1.],\n"  \
  "      dtype=float32)\n"                                                     \
  "\n"                                                                         \
  "References\n"                                                               \
  "----------\n"                                                               \
  "`DCT-II in Discrete Cosine Transform\n"                                     \
  "<https://en.wikipedia.org/wiki/Discrete_cosine_transform#DCT-II>`_\n"       \
  "on Wikipedia.\n"

#define PYAUBIO_mfcc_doc                                                       \
  "mfcc(buf_size=1024, n_filters=40, n_coeffs=13, samplerate=44100)\n"         \
  "\n"                                                                         \
  "Compute Mel Frequency Cepstrum Coefficients (MFCC).\n"                      \
  "\n"                                                                         \
  "`mfcc` creates a callable which takes a `cvec` as input.\n"                 \
  "\n"                                                                         \
  "If `n_filters = 40`, the filterbank will be initialized with\n"             \
  ":meth:`filterbank.set_mel_coeffs_slaney`. Otherwise, if `n_filters`\n"      \
  "is greater than `0`, it will be initialized with\n"                         \
  ":meth:`filterbank.set_mel_coeffs` using `fmin = 0`,\n"                      \
  "`fmax = samplerate / 2`.\n"                                                 \
  "\n"                                                                         \
  "Example\n"                                                                  \
  "-------\n"                                                                  \
  ">>> buf_size = 2048; n_filters = 128; n_coeffs = 13; samplerate = 44100\n"  \
  ">>> mf = aubio.mfcc(buf_size, n_filters, n_coeffs, samplerate)\n"           \
  ">>> fftgrain = aubio.cvec(buf_size)\n"                                      \
  ">>> mf(fftgrain).shape\n"                                                   \
  "(13,)\n"                                                                    \
  ""

#define PYAUBIO_notes_doc                                                      \
  "notes(method=\"default\", buf_size=1024, hop_size=512, samplerate=44100)\n" \
  "\n"                                                                         \
  "Find the notes of one melody, one at a time (:class:`notefinder` is for\n"  \
  "chords).\n"                                                                 \
  "\n"                                                                         \
  "`notes` creates a callable which takes `hop_size` samples and returns 3\n"  \
  "values:\n"                                                                  \
  "\n"                                                                         \
  "- the MIDI number of the note that starts, or 0 for none,\n"                \
  "- its velocity, 1 to 127, or 0,\n"                                          \
  "- the MIDI number of the note that ends, or 0 for none.\n"                  \
  "\n"                                                                         \
  "The first result that isn't all 0 has -1 as the third value, even when\n"   \
  "no note starts, because no note was on before. :meth:`get_note_on`,\n"      \
  ":meth:`get_velocity` and :meth:`get_note_off` read the values of the\n"     \
  "last call. Each call returns the same array, overwritten by the next:\n"    \
  "copy it to keep it.\n"                                                      \
  "\n"                                                                         \
  "`method` is an onset method as for :class:`onset`.\n"                       \
  "\n"                                                                         \
  "Examples\n"                                                                 \
  "--------\n"                                                                 \
  ">>> o = aubio.notes(hop_size=512, samplerate=44100)\n"                      \
  ">>> time = np.arange(40 * o.hop_size) / o.samplerate\n"                     \
  ">>> sine = aubio.fvec(0.5 * np.sin(2 * np.pi * 440 * time))\n"              \
  ">>> for hop in sine.reshape(-1, o.hop_size):\n"                             \
  "...     note_on, velocity, note_off = o(hop)\n"                             \
  "...     if note_on:\n"                                                      \
  "...         print(float(note_on))\n"                                        \
  "69.0\n"

#define PYAUBIO_onset_doc                                                      \
  "onset(method=\"default\", buf_size=1024, hop_size=512, samplerate=44100)\n" \
  "\n"                                                                         \
  "Onset detection object. `method` is one of the onset novelty functions\n"   \
  "of :class:`specdesc`, or `default`, which is `hfc`.\n"                      \
  "\n"                                                                         \
  "`set_low_latency(1)` makes the peak picker report each onset on the\n"      \
  "hop of its peak instead of two hops later, after librosa's peak_pick\n"     \
  "with no frame after the current one. It also sets the threshold and\n"      \
  "the delay to the method's defaults for that mode and window, so call\n"     \
  "it before `set_threshold`. It is on by default for every method but\n"      \
  "`energy` and `wphase`; `set_low_latency(0)` goes back to the default\n"     \
  "picker.\n"

#define PYAUBIO_pcen_doc                                                       \
  "pcen(n_channels=40, hop_size=512, samplerate=44100)\n"                      \
  "\n"                                                                         \
  "Per-channel energy normalization (PCEN) of filterbank outputs.\n"           \
  "\n"                                                                         \
  "`pcen` creates a callable which takes an `fvec` of `n_channels`\n"          \
  "non-negative values, typically the output of a :class:`filterbank`,\n"      \
  "and returns the normalized frame. Each channel is divided by its own\n"     \
  "smoothed level raised to `gain`, then compressed::\n"                       \
  "\n"                                                                         \
  "    M = (1 - b) * M + b * E\n"                                              \
  "    P = (E / (eps + M) ** gain + bias) ** power - bias ** power\n"          \
  "\n"                                                                         \
  "This is ``librosa.pcen`` run one frame at a time, with no added\n"          \
  "latency. The smoother starts from the first frame (`M = E`), so a\n"        \
  "steady input gives a steady output from the start; librosa matches\n"       \
  "with `zi=(1 - b) * S[:, :1]`. :meth:`reset` is not exposed: create a\n"     \
  "new object to start again.\n"                                               \
  "\n"                                                                         \
  "The defaults (gain 0.98, bias 2, power 0.5, time constant 0.4 s,\n"         \
  "eps 1e-6) are librosa's, which expect raw audio values in\n"                \
  "[-2**31, 2**31[: scale a filterbank of samples in [-1, 1[ by 2**31.\n"      \
  "\n"                                                                         \
  "Parameters\n"                                                               \
  "----------\n"                                                               \
  "n_channels : int\n"                                                         \
  "    number of values in each frame\n"                                       \
  "hop_size : int\n"                                                           \
  "    samples between two frames\n"                                           \
  "samplerate : int\n"                                                         \
  "    sampling rate of the audio\n"                                           \
  "\n"                                                                         \
  "Notes\n"                                                                    \
  "-----\n"                                                                    \
  "Methods `set_time_constant`, `set_smoothing` (librosa's `b`),\n"            \
  "`set_gain`, `set_bias`, `set_power`, `set_eps` and the matching\n"          \
  "`get_*` methods change and read each parameter.\n"                          \
  "\n"                                                                         \
  "Example\n"                                                                  \
  "-------\n"                                                                  \
  ">>> fb = aubio.filterbank(24, 2048)\n"                                      \
  ">>> fb.set_mel_coeffs(44100, 20, 16000)\n"                                  \
  ">>> p = aubio.pcen(24, 512, 44100)\n"                                       \
  ">>> p(fb(aubio.cvec(2048))).shape\n"                                        \
  "(24,)\n"                                                                    \
  "\n"                                                                         \
  "References\n"                                                               \
  "----------\n"                                                               \
  "V. Lostanlen et al., `Per-channel energy normalization: why and how\n"      \
  "<https://doi.org/10.1109/LSP.2018.2878620>`_, IEEE Signal Processing\n"     \
  "Letters, 26(1), 2019.\n"

#define PYAUBIO_pitch_doc                                                      \
  "pitch(method=\"default\", buf_size=1024, hop_size=512, samplerate=44100)\n" \
  "\n"                                                                         \
  "Pitch detection.\n"                                                         \
  "\n"                                                                         \
  "Supported methods: `yinfft`, `yin`, `yinfast`, `fcomb`, `mcomb`,\n"         \
  "`schmitt`, `specacf`, `pyinfft`, `default` (`yinfft`).\n"                   \
  "\n"                                                                         \
  "`pyinfft` runs probabilistic YIN (pYIN) on the yin function of\n"           \
  "`yinfft`, and smooths the track with a hidden Markov model. It returns\n"   \
  "the pitch of the most likely state, rounded to a tenth of a semitone\n"     \
  "between C1 and C8, or 0 when that state is unvoiced, and\n"                 \
  ":meth:`get_confidence` returns the probability that it is voiced. It\n"     \
  "ignores the tolerance.\n"

#define PYAUBIO_specdesc_doc                                                   \
  "specdesc(method=\"default\", buf_size=1024)\n"                              \
  "\n"                                                                         \
  "Spectral description functions. Creates a callable that takes a\n"          \
  ":class:`cvec` as input, typically created by :class:`pvoc` for\n"           \
  "overlap and windowing, and returns an array of one value.\n"                \
  "\n"                                                                         \
  "`method` can be any of the values listed below. If `default` is used\n"     \
  "the `hfc` function will be selected.\n"                                     \
  "\n"                                                                         \
  "Onset novelty functions:\n"                                                 \
  "\n"                                                                         \
  "- `energy`: local energy,\n"                                                \
  "- `hfc`: high frequency content,\n"                                         \
  "- `complex`: complex domain,\n"                                             \
  "- `phase`: phase-based method,\n"                                           \
  "- `wphase`: weighted phase deviation,\n"                                    \
  "- `specdiff`: spectral difference,\n"                                       \
  "- `kl`: Kullback-Leibler,\n"                                                \
  "- `mkl`: modified Kullback-Leibler,\n"                                      \
  "- `specflux`: spectral flux,\n"                                             \
  "- `superflux`: log-mel flux with a maximum filter (SuperFlux); its\n"       \
  "  mel bands need the sampling rate, set with `set_samplerate`\n"            \
  "  (44100 by default).\n"                                                    \
  "\n"                                                                         \
  "Spectral shape functions:\n"                                                \
  "\n"                                                                         \
  "- `centroid`: spectral centroid (barycenter of the norm vector),\n"         \
  "- `spread`: variance around centroid,\n"                                    \
  "- `skewness`: third order moment,\n"                                        \
  "- `kurtosis`: a measure of the flatness of the spectrum,\n"                 \
  "- `slope`: decreasing rate of the amplitude,\n"                             \
  "- `decrease`: perceptual based measurement of the decreasing rate,\n"       \
  "- `rolloff`: 95th energy percentile,\n"                                     \
  "- `flatness`: geometric over arithmetic mean of the power spectrum,\n"      \
  "  0 for a single tone, 1 for a flat spectrum (about 0.56 for one frame\n"   \
  "  of white noise).\n"                                                       \
  "\n"                                                                         \
  "Parameters\n"                                                               \
  "----------\n"                                                               \
  "method : str\n"                                                             \
  "    Onset novelty or spectral shape function.\n"                            \
  "buf_size : int\n"                                                           \
  "    Length of the input frame.\n"                                           \
  "\n"                                                                         \
  "Example\n"                                                                  \
  "-------\n"                                                                  \
  ">>> win_s = 1024; hop_s = win_s // 2\n"                                     \
  ">>> pv = aubio.pvoc(win_s, hop_s)\n"                                        \
  ">>> sd = aubio.specdesc(\"mkl\", win_s)\n"                                  \
  ">>> sd(pv(aubio.fvec(hop_s))).shape\n"                                      \
  "(1,)\n"                                                                     \
  "\n"                                                                         \
  "References\n"                                                               \
  "----------\n"                                                               \
  "`Detailed description "                                                     \
  "<https://ledfx.github.io/aubio-ledfx/api/specdesc_8h.html#details>`_ in\n"  \
  "`aubio API documentation <https://ledfx.github.io/aubio-ledfx/api/>`_.\n"   \
  ""

#define PYAUBIO_tempo_doc                                                      \
  "tempo(method=\"default\", buf_size=1024, hop_size=512, samplerate=44100)\n" \
  "\n"                                                                         \
  "Tempo detection and beat tracking.\n"                                       \
  "\n"                                                                         \
  "`method` is the onset detection function the beats are tracked on:\n"       \
  "`default` (spectral flux), any method of :class:`specdesc`, or\n"           \
  "`beatnn`, a small causal network that outputs the probability of a\n"       \
  "beat at every hop (:meth:`get_activation`), mixed with the spectral\n"      \
  "flux. `beatnn` was trained at 30000 Hz with a hop of 500.\n"

#define PYAUBIO_tss_doc                                                        \
  "tss(buf_size=1024, hop_size=512)\n"                                         \
  "\n"                                                                         \
  "Transient/Steady-state separation.\n"                                       \
  "\n"                                                                         \
  "`tss` creates a callable which takes a :class:`cvec` of\n"                  \
  "`buf_size` // 2 + 1 bins and returns a tuple of two cvecs of the same\n"    \
  "length: the transient part and the steady-state part, in that order.\n"     \
  "Where a bin goes depends on how far its phase strays from an even\n"        \
  "advance, and on where the bin went on the frame before. It can be copied\n" \
  "into both parts or into neither (then it is 0), so the two don't add up\n"  \
  "to the input. Each call returns the same two cvecs, overwritten by the\n"   \
  "next: copy their `norm` and `phas` to keep them.\n"                         \
  "\n"                                                                         \
  "Examples\n"                                                                 \
  "--------\n"                                                                 \
  ">>> pv = aubio.pvoc(1024, 512)\n"                                           \
  ">>> t = aubio.tss(1024, 512)\n"                                             \
  ">>> transient, steady = t(pv(aubio.fvec(512)))\n"                           \
  ">>> transient.length, steady.length\n"                                      \
  "(513, 513)\n"
