# ACNA BREAKS 0.7.1 - jungle station, expanded sampler roster and section dynamics

0.7 turned ACNA BREAKS into a self-contained jungle playground. 0.7.1 finishes
the arrangement and sampler side of that idea: seventeen vintage conversion
profiles and per-section break/bass behaviour for real drops and builds.

## 07 JUNGLE station

A seventh page collects the arrangement and sound-design tools that turn a set
of patterns into a track.

- **Song arranger** - 16 sections, each pointing at one of the eight tracker
  patterns and holding for 1, 2, 4 or 8 bars. Song mode follows the host or
  internal clock, publishes the active section and wraps at the end.
- **Auto arrange** - builds a full 16-section jungle arrangement across the
  pattern bank in one click, including drops and bass movement.
- **Render song** - offline-renders the complete arrangement through the master
  chain, sub bass included, to a WAV file.
- **Song length** - 4, 8, 12 or 16 active sections.
- Song data is stored in the plug-in state and restored with the project.

### Per-section arrangement behaviour

Select a section by clicking its column, then edit it in the section row:

- **Section bass pattern** - follow the global pattern or pick any of the eight
  bass cells for that section.
- **Bass transpose** - shift the section bass by -12, -7, -5, 0, +5, +7 or +12
  semitones.
- **BREAKS** and **BASS** toggles - mute either layer for a section. Sections
  with breaks muted produce a clean drop while the sub continues, and vice
  versa.
- The section strip shows a small break/bass status dot pair under every column
  and outlines the selected section.

## Slice workbench

The workbench implements the precise loop-mangling workflow that inspired this
release:

- An ordered **slice chain** independent of waveform order.
- Move, duplicate, delete, shuffle and reverse entries; reset to the source
  order.
- Per-slice operations on the selected chain entry: **REVERSE**, **HALF**,
  **DOUBLE** and **MUTE**.
- **Render chain** prints the chain (respecting per-slice gain, pitch, reverse
  and choke) to a new break, writes the WAV to the renders folder and publishes
  it as the live sample - ready to slice, print and resample again.
- The chain is serialised with the project.

## Vintage sampler models

Seventeen hardware profiles plus clean playback. They run per voice, so pitch
and choke behave like the hardware:

| Model | Character |
| --- | --- |
| AKAI SP-1200 | 12-bit, 26.04 kHz, gritty drum-machine punch |
| AKAI MPC60 | 12-bit, 40 kHz, warm swing-box fidelity |
| AKAI S950 | 12-bit, 32 kHz, the jungle workhorse |
| AKAI S1000 | 16-bit, 44.1 kHz, clean flagship Akai |
| EMU SP-12 | 12-bit, 26.04 kHz, fat and dulled |
| EMU EMAX | 12-bit, 27.7 kHz, warm E-mu grit |
| EMU EMULATOR II | 8-bit, 26 kHz, Peter Gabriel-era bite |
| ENSONIQ EPS | 13-bit, 52 kHz, early digital sheen |
| ENSONIQ MIRAGE | 8-bit, 22 kHz, masked-EPROM grit |
| CASIO SK-1 | 8-bit, 9.6 kHz, toy-sampler lo-fi |
| CASIO FZ-1 | 16-bit, 36 kHz, bright CD-era sampler |
| ROLAND S-50 | 12-bit, 30 kHz, distinctive Roland crunch |
| KORG DSS-1 | 12-bit, 32 kHz, warm hybrid-sampler tone |
| SEQUENTIAL PROPHET 2000 | 12-bit, 23.4 kHz, Sequential warmth |
| FAIRLIGHT CMI | 8-bit, 24 kHz, Page-R grit |
| 8-BIT | 8-bit, 11 kHz generic crush |
| 12-BIT | 12-bit, 22 kHz generic early-digital tone |

Each profile controls word length, working sample rate, input and output
bandwidth, drive and noise. **CHARACTER** blends from clean to full hardware.
**PRINT TO BREAK** bakes the character into a new sample for the resample
workflow.

## Sub bass

A dedicated four-voice jungle sub-bass instrument:

- Eight 16-step patterns (SUB ROLL, REGGAE, 808 SLIDE, AMEN, DREAD, ROLLER,
  WOBBLE, MINIMAL) with deterministic seed variations and accents.
- Root note, sine/triangle/saw/square waves.
- One-pole low-pass, saturation drive, glide and level.
- Tempo-locked 16th-note triggering, sample-accurate against the tracker clock.
- Per-section pattern, transpose and mute in song mode.
- Rendered through the master chain and included in offline song export.

## Workflow and transport

- Keyboard shortcuts: **Space** play/stop, **1-7** switch pages, **R** rewind,
  **P** panic.
- The header source readout reports `SOURCE / SONG SEC nn` in song mode.
- The export menu gains **SONG / FULL ARRANGEMENT WAV**.
- Seven tabs share the tab strip; the 1200x760 compact layout is preserved.

## DSP and architecture

- `SubBass.*` is a fixed-cost, allocation-free engine rendered after the
  sampler and before the master chain.
- `SongModel` uses atomic section data (pattern, bars, bass pattern, transpose,
  break/bass enables) so the audio thread reads the arrangement without locks.
- `VintageSampler` is a header-only profile table plus a destructive print
  pass; the sampler engine applies the profile inside each voice.
- Slice-chain rendering is message-thread only and publishes immutable audio
  through the existing atomic sample pointer.
- State adds `SONG` and `SLICECHAIN` trees; older projects load with clean
  sampler, song mode off, sub bass off and a chain matching the source slices.

## Validation

- `ACNABREAKS_SmokeTest`: **PASS (0 failures)**, **73 checks**, covering the
  full 0.6 surface plus song arrangement, song wrap, per-section behaviour,
  section mutes, song-mode/vintage-model/bass DSP, direct bass synthesis,
  vintage printing, slice-chain editing/rendering/reset, song WAV export, and
  song plus slice-chain state round-trip.
- VST3 validated with `juce_vst3_helper -validate`: success, version `0.7.1`.
- All seven pages rendered at 1500 x 960 and the compact 1200 x 760 layout
  inspected.

## Cleanup

- Removed the obsolete 0.6.0 installer and portable package from `dist`.
- Removed the superseded 0.7.0 portable package and release note.
- Removed the legacy per-version release notes (0.2.0-0.6.0); 0.7.1 is the
  current build and single release note.
