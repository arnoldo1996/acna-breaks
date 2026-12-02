# ACNA BREAKS - Architecture

## Overview

ACNA BREAKS is a JUCE/C++20 audio plug-in with two targets: a VST3 plug-in and a
standalone application. It is a breakbeat instrument rather than a conventional sampler:
a break is sliced, profiled, sequenced across six tracker lanes, coloured by a tape stage,
and regenerated from its own structural DNA.

```
PluginProcessor
  AudioProcessorValueTreeState (APVTS)     host-automatable global parameters
  std::atomic<shared_ptr<BreakSample>>     lock-free immutable sample publication
  PatternBank                              8 patterns x 6 lanes x 32 steps (atomic cells)
  SamplerEngine                            64-voice sample playback + per-event shaping
  VintageSampler                           classic hardware profiles and destructive print
  SubBassEngine                            four-voice jungle sub-bass instrument
  TapeEngine                               wow/flutter, saturation, generation loss, tape stop
  PerformanceFx                            beat repeat, stutter, micro-loop, gate, ring, comb, speed
  SpectralEngine                           STFT freeze, smear, frequency shift
  SongModel                                16-section arrangement of pattern slots
  Master chain                             filter, drive, tape, FX, spectral, delay, reverb, width, limiter
  State serialisation                      APVTS + sample metadata + tracker + chain + song + slice chain + history

PluginEditor
  WaveformLab                              slice map, DNA strip, ghost waveform, playhead
  TrackerGrid                              six-lane tracker view with command cells
  SamplePage / TrackerPage / TapePage       engine pages
  MutatePage / PerformPage / FxPage         generation, arrangement, performance FX
  SongPage                                   song arranger, slice chain, models, sub bass
  MutatePage / PerformPage                  generation, history, arrangement, export
  BreaksLookAndFeel                         suite palette system and shared drawing
```

The DSP layer has no editor dependency. `Tests/SmokeTest.cpp` instantiates the real
processor and verifies the audio path, generation, state and exports without a DAW.

---

## Thread model

| Thread | Responsibility |
| --- | --- |
| Audio thread | transport, PPQ scheduling, voice rendering, tape and master processing |
| Message thread | editor, file chooser, slice edits, generation, state, export |
| Test / headless | processor lifecycle, offline renders |

Rules:

- No heap allocation, file I/O or GUI access in steady-state `processBlock`.
- Sample data is immutable. A new `BreakSample` is published through an atomic
  `shared_ptr`; voices retain a `shared_ptr` to the audio buffer they are reading.
- Slice edits clone metadata only; the audio buffer is shared.
- The pattern grid uses `std::atomic` cells so the audio thread can read without locks.
- Mutation history and sample metadata are message-thread state.
- Every scheduling decision is deterministic for a given seed.

---

## Engines

### 1. Sampler engine

`Source/dsp/SamplerEngine.*`

- 64-voice pool with oldest-voice stealing.
- Three interpolation modes: nearest neighbour, linear and 4-point cubic.
- Per-slice and per-event pitch, gain, pan, reverse, loop, start offset and filter.
- Bit-depth reduction and sample-rate reduction (sample-and-hold decimation).
- Attack/release envelope, short end-of-slice fade, click-free cut.
- Pitch ratio accounts for source sample rate versus host sample rate.
- Each tracker lane is monophonic: a new hit on a lane chokes the previous voice on that
  lane, which keeps dense generated patterns articulate.

### 2. Tracker engine

`Source/dsp/TrackerModel.*`

- Eight pattern slots, six lanes, up to 32 steps per lane.
- Per-lane cycle length, rate multiplier, level, pan and mute.
- Per-step note, velocity, command, value, probability and microtiming.
- Commands: retrigger, offset, reverse, pitch, volume, cut, delay, probability, roll,
  filter, pan and ratchet.
- Hex note/velocity and three-letter command display for tracker users.
- Parameter edits are atomic; generation and mutation run on the message thread.

### 3. Tape engine

`Source/dsp/TapeEngine.*`

- Wow and flutter as modulated fractional-delay transport.
- Tape stop with a speed ramp down, hold and restart.
- Saturation with drive normalisation, bias asymmetry and DC removal.
- Head bump low-frequency emphasis, tone shaping, hiss and dropouts.
- Stacked generation loss (0-4 copies), each darkening and adding noise.
- Dry/wet amount; tape stop forces the wet path for the duration of the ramp.

### 3b. Performance FX engine

`Source/dsp/PerformanceFx.*`

A tempo-locked master performance stage with a shared capture ring and per-mode state:

- **Beat repeat** - captures the last division and repeats it with feedback decay.
- **Stutter** - shorter capture repeated rapidly for rolls and fills.
- **Micro loop** - continuously loops the last division.
- **Gate** - tempo-locked amplitude gate with a smoothed duty cycle.
- **Ring mod** - sine carrier at 20 Hz to 8 kHz.
- **Comb** - feedback comb tuned by the division, with tone damping.
- **Half / double speed** - one-second capture replayed at 0.5x or 2x for pitched tape-style speed changes.

The engine is allocated in `prepareToPlay`; `process` performs no allocation. The
**A/B BYPASS** control bypasses the complete processing chain and leaves only output gain
and the safety ceiling, so the dry sampler path can be compared directly.

### 3c. Spectral engine and view

`Source/dsp/SpectralEngine.*` is a real-time STFT stage using a 512-point FFT and 75%
overlap. It performs:

- **Freeze** - holds the spectral envelope while phase continues to advance.
- **Smear** - temporal smoothing of magnitudes.
- **Shift** - linear frequency shift by moving bins (Hz).
- **Mix** - wet/dry blend.

The dry path is delayed by the same 512 samples as the STFT output, and the plug-in reports
that latency to the host for PDC. Offline export renders the extra latency and trims it so
exported files start at input time zero.

The sample laboratory can switch the waveform for a log-frequency spectrogram. The
analysis is computed on the message thread from 512-point FFT frames, cached at low
resolution and painted as coloured cells with the slice map, markers and playhead layered
on top.

### 4. Break sequencer
The tracker is the break sequencer: rows are steps and channels are lanes. The audio
scheduler converts PPQ into per-lane ordinals, applies swing, microtiming and probability,
expands retrigger/ratchet/roll commands into a pending-hit queue, and triggers voices with
sample-accurate intra-block offsets.

### 4b. Song arranger and slice workbench

`Source/dsp/SongModel.h` holds sixteen sections. Each section stores a pattern slot,
a bar length of 1, 2, 4 or 8, an optional bass pattern, a bass transpose and independent
break/bass enables. The audio thread reads the section atomically: the scheduler computes
the absolute bar, folds it into the song length, finds the section and publishes its
pattern through the existing `patternOverride`. Song mode therefore uses the same
sample-accurate scheduler as manual pattern playback and wraps without a jump. When a
section's break layer is muted the scheduler stops triggering and pending hits are
discarded, producing a clean drop while the sub-bass layer can continue.

The slice workbench is message-thread state in `PluginProcessor`: an ordered chain of
slice indices. Editing the chain never touches audio. `renderSliceChain` renders the chain
(per-slice gain, pitch, reverse, choke), writes a WAV to the renders folder and publishes
the result as a new immutable `BreakSample`, which resets the chain to the new slice map.
This is the deliberate arrange → render → resample → repeat loop.

### 4c. Vintage sampler models

`Source/dsp/VintageSampler.h` defines conversion profiles for the SP-1200, MPC60, S950,
S1000, SP-12, Emax, Emulator II, EPS, Mirage, SK-1, FZ-1, S-50, DSS-1, Prophet 2000,
Fairlight and generic 8/12-bit machines. Each profile supplies word length, working
sample rate, input and output bandwidth, drive and noise. The sampler voice
applies the profile at playback: an input one-pole, sample-and-hold decimation with a
fractional rate accumulator, quantisation, saturation and an output one-pole. The
`CHARACTER` parameter blends rate, word length, bandwidth and drive continuously. The same
profile can be printed destructively into a buffer for the resample workflow.

### 4d. Sub bass

`Source/dsp/SubBass.*` is a fixed four-voice engine. It reads sixteen-step patterns from a
static table, applies deterministic seed variations and accents, and triggers notes from
the same PPQ clock as the tracker. Voices glide between notes, run through a one-pole
low-pass and tanh drive, and are summed into the buffer before the master chain. All state
is message-thread parameter data; the engine allocates nothing at run time.

### 5. Mutation engine

The mutation engine is split between `PatternBank::generate/mutate/fill` and the
Break DNA profile stored on the sample. It is not a global randomiser: the user locks
kick placement, snare placement, pitch, slice choice or the entire groove, and the
generator preserves those aspects. See `docs/BREAK_DNA.md`.

---

## Signal flow

```
SAMPLE INPUT (WAV / AIFF / FLAC / MP3 / resample)
  |
  v
ANALYSIS & SLICING (transients, DNA, manual markers)
  |
  v
SAMPLER ENGINE (interpolation, pitch, reverse, envelope, crush, vintage model)
  |
  v
TRACKER SCHEDULER (six lanes, probability, microtiming, rolls)
  |
SUB BASS (four voices, tempo-locked 16th grid) ---> SUM
  |
  v
MASTER FILTER -> DRIVE -> TAPE -> PERFORMANCE FX -> SPECTRAL -> DELAY -> REVERB -> WIDTH -> OUTPUT -> CEILING
  |
  v
DAW OUTPUT / WAV / MIDI / PATTERN / SLICES
```

The architecture is hybrid in intent: time-domain processing for slicing, retriggering,
tape transport and sampled playback; spectral analysis for Break DNA; offline resampling
for destructive generation workflows.

---

## Scheduling

`processBlock` reads host BPM, PPQ and play state, or advances the internal clock when
the host is not driving it. Host time signature is read when available; the bar length in
quarter notes drives chain switching, the position readout, the waveform playhead and the
MIDI time-signature meta event.

The transport exposes this directly: TEMPO SYNC follows host BPM, DAW SYNC follows host
play/stop and playhead, and the BPM field sets the internal tempo when tempo sync is off.
PLAY starts the sequencer, STOP halts and mutes local playback, REWIND returns the internal
playhead to zero, and AUDITION BREAK plays the raw sample once and stops the pattern first.
The editor shows SOURCE / SAMPLE, SOURCE / PATTERN or SOURCE / IDLE so the two sources are
never ambiguous. Exports are reachable from the header EXPORT menu and from the full export
station on the PERFORM page.

1. The effective pattern is the pattern-slot parameter unless a MIDI program change or
   the pattern chain has set an override.
2. Each lane has a step length in PPQ: `0.25 / rate`.
3. For every lane the scheduler walks the ordinals that overlap the block, including the
   previous ordinal so delayed/swung events are not lost at block boundaries.
4. Swing delays odd steps; microtiming offsets the event by a fraction of a step.
5. Probability is evaluated with a deterministic hash of seed, pattern, lane and ordinal.
6. Retrigger/ratchet/roll commands expand into evenly spaced pending hits.
7. Pending hits carry an absolute PPQ time. Hits inside the block are triggered with a
   sample offset; later hits wait for the next block.
8. Playhead positions are published as atomics for the editor.

---

## Parameters vs slice state

Global parameters use APVTS, so host automation, undo/redo and state recall work without
extra wiring. Per-slice state is dynamic: it changes when a break is sliced, so it lives
in `BreakSample` and is serialised in the `SAMPLE` tree rather than consuming hundreds of
host-automation slots.

---

## State format

`getStateInformation` writes:

```
ACNA_BREAKS
  ACNA_BREAKS_STATE        APVTS parameters
  SAMPLE                   name, path, source rate, DNA, slice metadata
  TRACKER
    PATTERN index
      LANE index length
        EVENT step note velocity command value probability micro
  CHAIN                    eight pattern-slot assignments
  SONG                     section length, per-section pattern and bars
  SLICECHAIN               ordered slice indices
  HISTORY                  up to 16 mutation snapshots
```

Only populated events are stored. Sample audio is referenced by path; resampled audio is
written to the user application data directory before it becomes the live sample.

Host project state is restored by design. The JUCE standalone wrapper also restores its
last state. `NEW SESSION` clears the sample, patterns, history and parameters without
changing the host project until it is saved.

---

## Export

- **WAV** renders through a private processor instance with restored state, so the live
  audio thread is untouched. The complete master chain is included.
- **MIDI** exports note timing, per-lane rates, swing and microtiming. Probability and
  commands are not destructively applied to the MIDI file.
- **Pattern file** is the full internal state.
- **Slices** writes each chop as a separate WAV, applying reverse and gain.
- **Resample** renders the current pattern without tail, writes it to disk and publishes
  it as the new live sample.

---

## Real-time safety

- No locks or allocations in steady-state `processBlock`.
- Lane parameter pointers are cached in the constructor.
- The sample pointer is published atomically; the audio thread holds its own
  `shared_ptr` for the duration of a block.
- Pattern cells are atomics.
- Voice stealing is branch-light and bounded.
- Delay storage is allocated in `prepareToPlay`.
- Offline export constructs a separate processor instance.

---

## Extension points

- **New tracker command** - add an enumerator, code/name mapping, scheduler transform and
  inspector support.
- **New tape stage** - add a parameter group and insert it in `TapeEngine::process`.
- **New mutation mode** - extend `mutationModeNames` and the mode branch in
  `PatternBank::generate`.
- **New slice analysis** - extend `BreakDNA` and `BreakSample::analyse`.
- **New song section behaviour** - extend `SongModel` and the bar-to-section mapping in
  `processBlock`.
- **New sampler model** - add a `VintageProfile` row and it appears in the model list and
  print pass automatically.
- **New bass pattern** - extend the pattern table and `bassPatternNames`.
- **Shared ACNA module** - `Source/dsp` is plain C++ with no editor dependency and can be
  moved into a shared ACNA DSP library without changing the plug-in wrapper.

---

## Validation

`ACNABREAKS_SmokeTest` is the release gate. It covers:

1. parameter registration;
2. sample loading and transient slicing;
3. Break DNA tempo/role/spectral/accent analysis;
4. DNA generation, event round-trip and lane length editing;
5. mutation history;
6. sustained DSP stability, finite output and safety ceiling;
7. playhead tracking and tape-stop acceptance;
8. full state save/restore (events, lane length, history);
9. WAV, MIDI, pattern and slice export;
10. resampling back into the sampler;
11. performance FX modes stay finite and produce audio;
12. A/B bypass engages;
13. spectral freeze/shift remains finite, produces audio and reports PDC latency;
14. granular time-stretch changes sample length by the requested ratio;
15. default host time signature is exposed as 4/4;
16. whole-break audition reports the sample source and stops the pattern;
17. STOP halts pattern playback;
18. REWIND returns the internal playhead to zero;
19. song arranger builds and wraps a multi-section arrangement;
20. per-section bass pattern, transpose, break mute and bass mute;
21. song mode, vintage model and sub bass stay finite and audible;
22. the sub-bass engine synthesises audio and the vintage print pass writes finite audio;
23. slice chain editing, rendering and reset, plus full-song WAV export;
24. song and slice-chain state round-trip.

The VST3 bundle is validated with `juce_vst3_helper -validate`.
