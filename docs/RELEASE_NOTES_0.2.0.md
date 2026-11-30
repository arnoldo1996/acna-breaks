# ACNA BREAKS 0.2.0 - engine milestone

This milestone replaces the original 16-step prototype with a suite-standard ACNA Audio
instrument. The project now follows the same layout, palette system, header treatment,
build scripts, tests and documentation structure as FRACTURE and DISLOCATE.

## New in 0.2.0

### Sample laboratory

- Break DNA analysis: transient density, tempo estimate, kick/snare/hat masks, accent
  profile, swing, spectral centroid and dynamic range.
- Slice roles, per-slice gain, pitch, pan, reverse, mute and loop.
- Draggable slice markers, click-to-add, right-click-to-remove, double-click auto-slice,
  wheel zoom and shift-drag pan.
- Ghost waveform, slice colouring, reverse chevrons and a live playhead.

### Tracker sequencer

- Six lanes (ORIGINAL, CHOPS, GHOST, AMEN, PERC, GLITCH).
- Eight pattern slots with per-lane cycle lengths and rate multipliers.
- Notes, velocity, probability and microtiming.
- Twelve tracker commands: retrigger, offset, reverse, pitch, volume, cut, delay,
  probability, roll, filter, pan and ratchet.
- Hex note/velocity display and six-lane grid with playhead.
- Event inspector with note, velocity, chance, micro, command and value.

### Tape engine

- Wow, flutter, tape stop/start and transport instability.
- Saturation, bias, head bump, tone and hiss.
- Dropouts and stacked generation loss (0-4 copies).
- Print-to-sampler resampling workflow.

### Mutation laboratory

- Four modes: controlled, structural, rhythmic, destructive.
- DNA-aware generation and mutation with kick, snare, pitch, slice and groove locks.
- Seeded, deterministic results.
- Sixteen-entry mutation history with recall and favourites.

### Performance and export

- Eight pattern slots, chain playback, fill generation and four macros.
- WAV, arrangement, MIDI, proprietary pattern and slice export.
- Full state persistence: parameters, sample metadata, tracker, chain and history.

### Suite consistency

- Shared five-palette system: LAB LIME, VIOLET, SIGNAL AMBER, ICE BLUE, CRIMSON.
- Flat suite header with ACNA AUDIO eyebrow, wordmark, accent rule, tempo/sync readout and
  palette selector.
- Numbered page tabs, footer, resize grip and consistent panel/typography language.
- Same CMake, JUCE pin, build/test/package scripts and installer pattern as FRACTURE.

## Validation

- `ACNABREAKS_SmokeTest`: PASS (0 failures), 35 checks.
- VST3 validated with `juce_vst3_helper -validate`: success, version 0.2.0.
- Editor rendered at 1500x960 through `ACNABREAKS_EDITOR_PREVIEW`.
- Release build with MSVC 19.44 against JUCE 8.0.6.

## Compatibility

- New plug-in identity: `Acna` / `Abrk`, bundle `audio.acna.breaks`.
- The 0.2.0 state format is the first public ACNA BREAKS state format. State from the
  original prototype is not migrated.


