# Real-time features for new LedFx effects (aubio-ledfx, 2026-12-18)

Branch `feat/realtime-features`, from main at dc335a48. No PR yet.

## Why

The owner asked what new audio visualisations LedFx could have. LedFx is being
reworked in another session, so the work turned to the features in aubio-ledfx
that new effects would need. LedFx was only read, never changed.

## What LedFx uses today, and the gaps

LedFx's effects (ledfx/effects, as read on 2026-12-18) read these through
`AudioAnalysisSource`:

- the mel filterbank, optionally PCEN-normalised: most effects;
- `lows/mids/high_power`: the "Atmospheric" effects;
- the bar and beat oscillators from aubio's beat phase: BPM effects;
- onsets: five effects;
- pitch: only Pitch Spectrum;
- volume.

The gaps:

- **No downbeat.** `bar_oscillator` counts four from an arbitrary beat.
- **No drum classes.** `volume_beat_now` is a low-band level jump.
- **No harmony.** There is no chroma or key.
- **No timbre descriptor.** LedFx does not use aubio's centroid or rolloff,
  and aubio has no flatness.
- **No sense of structure.** Nothing marks a build-up, drop or breakdown.

## Approaches considered

1. Effects-only in LedFx: dropped on the owner's direction.
2. A Python feature layer in LedFx: also LedFx, and slower.
3. Small C objects in aubio-ledfx with generated Python bindings, chosen. This
   follows the pcen pattern (cf0f7779). Each object is its own file. Bar
   tracking goes inside `tempo`, because tempo already has the beats and the
   spectrum, and the generated bindings take one input per `do`.

## What was built

All are causal: none looks ahead. CPU per 500-sample hop at 30 kHz, one core,
median of 5 runs over 60 s of music, called through the Python bindings:

| feature | API | CPU per hop |
|---|---|---|
| spectral flatness | `specdesc("flatness", n)` | 1.6 us (1024) |
| chroma | `chroma(buf_size, samplerate)`: 12 values, max = 1 | 0.3 us + pvoc(4096) 26 us |
| kick/snare/hat onsets | `drums(buf_size, hop, sr)`: 3 hit strengths + 3 onset functions | 4.1 us + pvoc(1024) 6 us |
| bar position | `tempo.get_bar_beat()`, `get_bar_position()`, `get_bar_confidence()`, `set_bar_length()` | about 0.4 us on tempo's 26 us |

A hop lasts 16.7 ms, so all of these together cost under 0.3 % of one core.

## Evaluation on real annotated data

The scripts are in `scripts/features-eval/`. Raveform audio stays local.

To run them, set:

- `LEDFX_RIG_DIR`: a ledfx-rig checkout;
- `FEATURES_EVAL_DATA`: an output folder;
- `LEDFX_RIG_CORPUS` and `LEDFX_RIG_EDM` only where the corpora are not in
  their default places.

Run `extract.py` and `chroma2.py` first, then the evaluation scripts.

### drums

E-GMD, 6 solo-kit excerpts of 30 s, onset F at +-50 ms. Each clip's MIDI-audio
offset is removed using the union of all classes.

| class | F |
|---|---|
| kick | 0.77 |
| snare | 0.48 (P is low: it fires on toms, rims and loud kicks) |
| hi-hat and cymbals | 0.82 |

Hits are reported 11-15 ms after the annotated time.

Raveform, 77 four-to-the-floor tracks:

- 84 % of the beats in the drops get a kick hit.
- 43 % of all kick hits fall between the beats. That is the bassline.

Seven alternatives to the kick band were tried on both datasets: a lag of 2, a
click band, a punch band and stronger compression. None separated the kick
from the bass without losing E-GMD F.

### chroma

12 one-minute excerpts of RWC Popular, with the RWC chord annotations. The
matcher smooths over about 0.5 s and picks the nearest major or minor triad;
the score is mir_eval majmin.

| chroma | score |
|---|---|
| this one, 80 Hz-1 kHz | 0.43 |
| this one, after log1p(100x) | 0.45 |
| librosa chroma_stft | 0.40 |
| librosa chroma_cqt | 0.45 |

The default range (80 Hz-1 kHz) was picked on these same 12 excerpts, so it is
tuned, not held out.

### bar

Raveform, 99 tracks, downbeat F at +-70 ms:

| beats used | downbeat F |
|---|---|
| aubio's own beats (beat F 0.755) | 0.41 |
| counting from aubio's first beat | 0.09 |
| human beats, start shifted 0-3 beats (Python prototype, same decay) | 0.66-0.74 |

Published offline results: madmom 0.669, All-In-One 0.965. Aubio's missed and
extra beats are what limit the end-to-end figure. Of the per-beat cues, the
change of 9 band levels was the best single one. Chroma change, crash, kick and
loudness added nothing.

### flatness

Flatness matches librosa's formula to 5 decimals.

### Sections

Python prototype only, not ported: `scripts/features-eval/sections_proto.py`.
It is a per-beat classifier with track-wise 3-fold CV on Raveform: 21 causal
features, then logistic regression or gradient-boosted trees.

| model | accuracy | drop F1 | breakdown F1 | buildup F1 | other F1 |
|---|---|---|---|---|---|
| GBT | 0.61 | 0.68 | 0.71 | 0.33 | 0.56 |
| logistic | 0.52 | 0.60 | 0.64 | 0.30 | 0.42 |

Drop starts have recall 0.80 at precision 0.23, about 2 s late. A drop rule
("the kick comes back") has precision 0.12, because the kick band also hears
the bass. This is not good enough to ship as section labels. A continuous
"energy relative to the track so far" plus a breakdown flag is the likely next
step.

## Not done

- **Harmonic/percussive separation (median filtering).** A causal time-median
  on 2049 bins costs about 70k operations per hop. SuperFlux already gives a
  percussive flux. Worth it only if a chroma or onset gain shows on real data.
- **Key.** It can be built from chroma with a long average and profiles. No
  local key annotations exist to test it against.
- **A trained kick/bass classifier.** A tiny logistic model on band-flux
  vectors would need labelled mixtures. E-GMD (444 h) is solo kits; on-beat
  versus off-beat in four-to-the-floor drops could serve as weak labels.

## Effect ideas each feature enables

- **bar position:** the bar oscillator on real downbeats. Bar-aware strobe and
  chases that change on the one. Palette steps every 4 or 8 bars.
- **drums:** separate kick, snare and hat layers: kick pulses the centre, hats
  sparkle the ends, snare flashes the whole strip.
- **chroma:** hue from the circle of fifths (a tonal-centre colour). Chord-change
  wipes. A 12-segment "piano" ring.
- **flatness:** a noise/tone switch. Risers and cymbal washes turn to white
  glitter, held chords to smooth gradients.
- **sections (later):** a dimmed palette in breakdowns, intensity ramps in
  build-ups, a full hit on the drop.
