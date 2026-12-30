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
  ":meth:`get_note_on`, :meth:`get_velocity` and :meth:`get_note_off` read\n"  \
  "the values of the last call. Each call returns the same array,\n"           \
  "overwritten by the next: copy it to keep it.\n"                             \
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
