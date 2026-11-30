# ACNA BREAKS 0.6.0 - transport completion and export access

This release completes the transport controls and makes exports reachable from anywhere in
the instrument.

## Transport controls

- **REWIND** returns the internal playhead to the start of the pattern.
- **PLAY** toggles the internal pattern transport.
- **STOP** halts the pattern, stops active voices and mutes local playback until PLAY is pressed again.
- **AUDITION BREAK** plays the raw break once and stops the pattern first.
- **TEMPO SYNC** and **DAW SYNC** expose host tempo and host transport follow.
- **BPM** sets the internal tempo when tempo sync is off.
- **SOURCE / SAMPLE**, **SOURCE / PATTERN 02** and **SOURCE / IDLE** show the active source.

STOP works while the host transport is running: it mutes local playback until PLAY is
pressed. REWIND is internal; when DAW SYNC is following a running host, the host controls
the playhead.

## Export access

A new **EXPORT** button in the header opens the export menu from any page:

- WAV / 4 bars
- Arrangement / 2 bars per pattern
- MIDI file
- Drag MIDI to the DAW
- ACNA pattern file
- Export slices
- Resample into the sampler
- Open the 05 PERFORM / EXPORT station

The full export station remains on **05 PERFORM**, with separate buttons for WAV,
arrangement, MIDI, drag MIDI, pattern, slices and resample.

## Sequencer locations

- **02 TRACKER** â€” pattern slots, generate/mutate/fill, lane length/rate/level/pan/mute, note grid and event inspector.
- **05 PERFORM** â€” pattern bank, chain, fills, macros and the export station.

## New session / state confusion

- **NEW SESSION** in the header (also in the EXPORT menu) clears the loaded sample, all patterns, mutation history and returns parameters to defaults.
- A fresh sample now seeds a starter breakbeat pattern, so PLAY is a sequence rather than a linear replay of the raw break.
- The raw break is always available from **AUDITION BREAK**.
- Host/project recall is intentional: reopening a DAW project restores the saved plug-in state. The JUCE standalone wrapper also restores its last state; use NEW SESSION for a clean start.

## Validation

- `ACNABREAKS_SmokeTest`: PASS (0 failures), **53 checks**.
- New checks cover starter-pattern seeding, PLAY after a sample audition, STOP and REWIND.
- VST3 validated with `juce_vst3_helper -validate`: success, version 0.6.0.
- All pages rendered for layout QA.
