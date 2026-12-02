# ACNA BREAKS

**ACNA Audio - jungle break sampler, tracker, tape machine, mutation lab and performance station.**

ACNA BREAKS is a JUCE/C++20 instrument delivered as a Windows x64 VST3 plug-in and
standalone application. It is built around one idea: take a breakbeat, dismantle it,
mutate it, reconstruct it, and make it sound like it has lived through several generations
of sampling.

![ACNA BREAKS - page overview](docs/acna_breaks_gallery.png)

![status](https://img.shields.io/badge/status-v0.6-c8ff3d) ![format](https://img.shields.io/badge/format-VST3%20%2B%20Standalone-3fe0d0) ![suite](https://img.shields.io/badge/suite-ACNA%20Audio-ffb020)

| | |
| --- | --- |
| Product | ACNA BREAKS |
| Developer | ACNA Audio |
| Current version | **0.7.1** |
| Plugin format | VST3 + Standalone |
| Framework | JUCE 8.0.6 (pinned; local checkout supported) |
| Language | C++20 |
| Build | CMake 3.22+ / Visual Studio 2022 |
| Platform | Windows 10/11 x64 |
| Default VST3 install | `C:\Program Files\Common Files\VST3\ACNA BREAKS.vst3` (selectable in the installer) |
| Default app install | `C:\Program Files\ACNA Audio\ACNA BREAKS` |

---

## Quick start

1. **LOAD BREAK** and choose a WAV/AIFF/FLAC/MP3.
2. Press **AUDITION BREAK** to hear the raw sample. It stops the sequencer first.
3. Press **PLAY** to hear the starter sequencer beat. The header shows `SOURCE / PATTERN 01`.
4. Go to **02 TRACKER** for pattern slots, GENERATE / MUTATE / FILL, lane mutes and the note grid.
5. Use **EXPORT** in the header, or the **EXPORT STATION** on **05 PERFORM**, for WAV, MIDI, drag MIDI, pattern and slice exports.
6. Open **07 JUNGLE** to build a 16-section song, re-order slices in the workbench, print a classic sampler model and add sub bass.
7. Use **NEW SESSION** for a clean instrument state.

---

## The engines

| Engine | What it does |
| --- | --- |
| **SAMPLER** | 64-voice playback, nearest/linear/cubic interpolation, pitch, reverse, loop, envelopes, bit and sample-rate reduction, per-slice gain/pan/pitch. |
| **VINTAGE MODELS** | Seventeen hardware conversion profiles (SP-1200, MPC60, S950, S1000, SP-12, Emax, Emulator II, EPS, Mirage, SK-1, FZ-1, S-50, DSS-1, Prophet 2000, Fairlight, 8-bit, 12-bit) applied per voice plus a destructive print pass. |
| **TRACKER** | Eight patterns, six lanes, up to 32 steps per lane, twelve tracker commands, probability, microtiming, retriggers, rolls and ratchets. |
| **TAPE** | Wow, flutter, tape stop/start, saturation, bias, head bump, tone, hiss, dropouts and stacked generation loss. |
| **BREAK SEQUENCER** | Six-lane break scheduling, independent lane cycles and rates, swing, sample-accurate triggers and a live playhead. |
| **SONG ARRANGER** | Sixteen sections with per-section pattern, bar length, bass pattern, bass transpose, break mute and bass mute, host/internal clock follow, active-section readout and full-song WAV render. |
| **SLICE WORKBENCH** | Ordered slice chain with move/duplicate/delete/shuffle/reverse and a render-to-new-break resample loop. |
| **SUB BASS** | Four-voice jungle sub with eight 16-step patterns, glide, drive, low-pass and tempo-locked triggering. |
| **MUTATION** | Break DNA analysis, controlled/structural/rhythmic/destructive generation, full and partial locks, deterministic seeds and a 16-entry history. |

The shared effect and character chain is:

```
SAMPLE -> SLICE -> SAMPLER -> TRACKER -> FILTER -> DRIVE -> TAPE
       -> PERFORMANCE FX -> SPECTRAL -> DELAY -> REVERB -> WIDTH -> OUTPUT -> SAFETY CEILING -> DAW / EXPORT
```

---

## Interface

Seven pages sit below a persistent waveform and transport, so the break and the playhead
never disappear. The seventh page, **07 JUNGLE**, is the song and sound-design station.

| Page | Contents |
| --- | --- |
| **01 SAMPLE** | Waveform or spectrogram, slice inspector, Break DNA, slice roles and reverse/trim controls. |
| **02 TRACKER** | Six-lane tracker grid, lane cycles and rates, event inspector, pattern slots. |
| **03 TAPE** | Transport, character, degradation, resample, space and master cards. |
| **04 MUTATE** | DNA profile, mutation mode, intensity, seed, locks and history. |
| **05 PERFORM** | Eight patterns, chain, macros, fills and the export station. |
| **06 FX** | Beat repeat, stutter, micro-loop, gate, ring mod, comb, half/double speed, spectral stage and A/B bypass. |
| **07 JUNGLE** | Song arranger with per-section break/bass dynamics, slice workbench, vintage sampler models, sub bass and full-song render. |

### Screenshot gallery

| 01 SAMPLE LABORATORY | 02 TRACKER SEQUENCER |
| --- | --- |
| [![Sample laboratory](docs/acna_breaks_sample.png)](docs/acna_breaks_sample.png) | [![Tracker](docs/acna_breaks_tracker.png)](docs/acna_breaks_tracker.png) |
| **03 TAPE ENGINE** | **04 MUTATION LABORATORY** |
| [![Tape](docs/acna_breaks_tape.png)](docs/acna_breaks_tape.png) | [![Mutate](docs/acna_breaks_mutate.png)](docs/acna_breaks_mutate.png) |
| **05 PERFORMANCE & EXPORT** | **06 PERFORMANCE FX & SPECTRAL** |
| [![Perform](docs/acna_breaks_perform.png)](docs/acna_breaks_perform.png) | [![FX](docs/acna_breaks_fx.png)](docs/acna_breaks_fx.png) |
| **07 JUNGLE STATION** | |
| [![Jungle station](docs/acna_breaks_jungle.png)](docs/acna_breaks_jungle.png) | |

Spectral view in the sample laboratory:

[![Spectrum](docs/acna_breaks_spectrum.png)](docs/acna_breaks_spectrum.png)

Compact 1200 x 760 layout:

[![Compact](docs/acna_breaks_compact.png)](docs/acna_breaks_compact.png)

### Transport and source clarity

The transport strip now distinguishes the two playback sources explicitly:

- **REWIND** returns the internal playhead to the start of the pattern.
- **PLAY** starts the internal sequencer (`play` parameter).
- **STOP** halts playback, stops active voices and mutes local pattern output until PLAY is pressed again.
- **AUDITION BREAK** plays the raw imported sample once and stops the pattern first, so it is never mistaken for the sequence.
- **SOURCE / SAMPLE**, **SOURCE / PATTERN 02** and **SOURCE / IDLE** show what is currently sounding.
- **TEMPO SYNC** follows host BPM; **DAW SYNC** follows host play/stop and playhead.
- The **BPM** field sets the internal tempo used when TEMPO SYNC is off.
- **TAPE STOP** and **PANIC** remain performance controls.
- **EXPORT** opens the export menu from any page.
- **NEW SESSION** clears the sample, patterns, history and returns parameters to defaults.

Each tracker lane is monophonic: a new hit chokes the previous voice on that lane, so dense
generated patterns stay rhythmic instead of stacking into noise.

A freshly loaded break seeds a short starter breakbeat in **PATTERN 01** (kick/snare/hats and ghost snares) so PLAY immediately demonstrates the sequencer. AUDITION BREAK is the only control that plays the raw imported break straight through.

### Where the sequencer and exports live

- Sequencer controls: **02 TRACKER** (pattern slots, generate/mutate/fill, lane controls, event inspector) and **05 PERFORM** (pattern bank, chain, fills, macros).
- Audio and MIDI exports: the **EXPORT** menu in the header, or the full **EXPORT STATION** at the bottom of **05 PERFORM**.
- Song arrangement: **07 JUNGLE** (16 sections, per-section pattern/bars, bass pattern, transpose, break/bass mutes, auto arrange, song mode, render song).
- On **07 JUNGLE**, the slice workbench orders chops into a chain; **RENDER CHAIN** prints the result back into the sampler so the render/resample loop can continue.

---

## What is implemented

| Area | Status | Notes |
| --- | --- | --- |
| **SAMPLE LOAD** | Working | WAV, AIFF, FLAC, MP3, OGG through JUCE's audio format manager. |
| **SLICING** | Working | Automatic transient detection and manual markers; zero-crossing snap, draggable boundaries, zoom and pan. |
| **BREAK DNA** | Working | Tempo, onset masks, roles, accents, swing, centroid, dynamics, signature. |
| **SAMPLER** | Working | 64 voices, three interpolation modes, reverse, loop, envelopes, crush, per-slice shaping. |
| **TRACKER** | Working | 8 patterns x 6 lanes x 32 steps; notes, velocity, chance, micro, 12 commands. |
| **TAPE** | Working | Wow/flutter, stop, saturation, bias, head bump, hiss, dropouts, generation loss. |
| **MUTATION** | Working | Four modes, five locks, deterministic seeds, history and favourites. |
| **PERFORMANCE** | Working | Pattern slots, chain playback, fills and four working macros. |
| **SONG ARRANGER** | Working | 16 sections, per-section pattern/bars, bass pattern, transpose, break/bass mutes, song mode, active section and full-song WAV export. |
| **SLICE WORKBENCH** | Working | Ordered slice chain, move/duplicate/delete/shuffle/reverse, per-slice reverse/half/double/mute and render-to-new-break resampling. |
| **VINTAGE MODELS** | Working | Seventeen hardware profiles, per-voice conversion and destructive print-to-break. |
| **SUB BASS** | Working | Four voices, eight 16-step patterns, root, wave, glide, drive, low-pass and tempo-locked triggering. |
| **TRANSPORT** | Working | Pattern play/stop/rewind, raw-break audition, source readout, tempo/DAW sync and internal BPM. |
| **SESSION** | Working | NEW SESSION clears sample, patterns, history and parameters to defaults. |
| **PERFORMANCE FX** | Working | Beat repeat, stutter, micro-loop, gate, ring mod, comb and half/double speed. |
| **SPECTRAL STAGE** | Working | STFT freeze, smear and frequency shift with PDC-compensated latency. |
| **SPECTRAL VIEW** | Working | Log-frequency spectrogram of the loaded break with slice and playhead overlay. |
| **TIME STRETCH** | Working | Destructive granular time-stretch from 50% to 200% in the sample lab. |
| **A/B MONITOR** | Working | Bypass the complete processing chain against the dry sampler path. |
| **EXPORT** | Working | WAV, arrangement WAV, drag-and-drop MIDI, full pattern file, individual slices, resample. |
| **STATE** | Working | APVTS, sample metadata, tracker, chain and history round-trip. |
| **UI** | Working | Suite header, seven pages, five palettes, resizable 1200x760 to 3000x1800 vector editor. |
| **INSTALLER** | Working | Inno Setup with selectable VST3 folder and portable ZIP script. |
| **TESTS** | Working | 73-check headless smoke test plus editor PNG renderer. |

### Break DNA

Every imported break gets a structural profile: kick and snare distribution, transient
density, rhythmic signature, slice lengths, spectral centroid, accents and swing. Mutation
can preserve selected aspects of that profile, so generated variations still belong to the
source break.

See [docs/BREAK_DNA.md](docs/BREAK_DNA.md).

---

## Build

### Requirements

- Windows 10/11 x64
- Visual Studio 2022 with **Desktop development with C++** (MSVC)
- CMake 3.22 or newer
- Git (only when CMake fetches JUCE)
- Internet access on the first configure unless a local JUCE checkout is supplied

### One-command build

```powershell
.\scripts\build.ps1
```

This configures the project, builds the VST3 and standalone, then runs the headless smoke
test. Useful switches:

```powershell
.\scripts\build.ps1 -SkipTests                 # plugin binaries only
.\scripts\build.ps1 -Clean                     # wipe build\ first
.\scripts\build.ps1 -JuceDir C:\SDK\JUCE-8.0.6 # use a local JUCE checkout
```

### Manual CMake

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target ACNABreaks_VST3 ACNABreaks_Standalone
```

Using a local JUCE checkout (faster and offline):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DJUCE_DIR="C:/SDK/JUCE-8.0.6"
```

Artefacts:

```
build/ACNABreaks_artefacts/Release/VST3/ACNA BREAKS.vst3
build/ACNABreaks_artefacts/Release/Standalone/ACNA BREAKS.exe
```

`COPY_PLUGIN_AFTER_BUILD` is off by default so the build never needs admin rights. Copy
the bundle into a VST3 folder manually, or use the explicit target:

```powershell
cmake --build build --config Release --target install_vst3
```

### Tests

```powershell
.\scripts\build.ps1
build\ACNABREAKS_SmokeTest_artefacts\Release\ACNABREAKS_SmokeTest.exe
```

Expected output ends with `PASS (0 failures)`.

Render the editor at its 1500 x 960 design size for visual QA:

```powershell
build\ACNABREAKS_EDITOR_PREVIEW_artefacts\Release\ACNABREAKS_EDITOR_PREVIEW.exe acna-breaks-preview.png
```

This writes `acna-breaks-preview-p1.png` through `p6`, plus the spectral and compact
layout snapshots. The README gallery is composed from the files in `docs/`.

### Installer and portable package

```powershell
.\scripts\package.ps1                  # build Release, then dist\ACNA-BREAKS-Setup-0.7.1.exe
.\scripts\package.ps1 -SkipBuild       # package the existing Release build
.\scripts\package.ps1 -InstallInnoSetup
.\scripts\package.ps1 -ZipOnly         # portable zip only
```

### Latest packaged build

```
dist\ACNA-BREAKS-Setup-0.7.1.exe          (8.6 MB)
dist\ACNA-BREAKS-0.7.1-portable.zip       (8.8 MB)
```

Installer SHA256:

```
97FA3B754BEF60AC501BC0F4CE36EEF516A4BCF41D3705D605A5B1E1766F3B19
```

### Quick local VST3 copy (elevated shell)

```powershell
.\scripts\install-vst3.ps1
.\scripts\install-vst3.ps1 -Vst3Root "D:\VST3"
```

---

## Project layout

```
CMakeLists.txt              plugin, standalone, smoke test, editor preview, install target
README.md                   this file
Source/
  PluginProcessor.*         APVTS, transport, scheduler, audio path, state, export
  PluginEditor.*            suite shell, waveform, seven pages, export actions
  Parameters.*              stable parameter IDs and layout
  dsp/
    BreakSample.*           audio, slices, transient detection, Break DNA
    PerformanceFx.*         beat repeat, stutter, micro-loop, gate, ring, comb, speed
    SamplerEngine.*         64-voice sampler with three interpolation modes
    SongModel.h             16-section song arrangement with per-section bass and mutes
    SpectralEngine.*        STFT freeze, smear and frequency shift
    SubBass.*               four-voice jungle sub-bass instrument
    TapeEngine.*            transport, saturation, degradation, tape stop
    TrackerModel.*          pattern bank, generation, mutation, state
    VintageSampler.h        classic hardware sampler profiles and print pass
  ui/
    Theme.h                 palette struct, lane colours, shared drawing
    LookAndFeel.*           suite look and feel
    WaveformLab.*           waveform, DNA strip, markers, slice map
    TrackerGrid.*           six-lane tracker view
Tests/
  SmokeTest.cpp             headless DSP / DNA / state / export gate
  EditorPreview.cpp         renders all seven pages and the spectrum view to PNG
docs/
  ARCHITECTURE.md           thread model, scheduling, state, extension points
  BREAK_DNA.md              analysis, generation and locks
  SUITE_CONSISTENCY.md      shared ACNA design and engineering language
  RELEASE_NOTES_0.7.1.md
scripts/
  build.ps1                 configure + build + test
  package.ps1               Inno Setup installer + portable zip
  install-vst3.ps1          copy the built bundle into a VST3 folder
installer/
  ACNA_BREAKS.iss           Inno Setup script (selectable VST3 folder)
```

---

## Keyboard and mouse

**Waveform**

- Click to select a slice; alt-click to add a marker at that point.
- Drag a marker to retime; right-click or double-click it to remove.
- Double-click empty space to auto-slice.
- Mouse wheel zooms; shift-drag pans.
- `SPECTRUM` switches the waveform for a log-frequency spectrogram.
- `TIME STRETCH` applies a destructive granular stretch from 50% to 200%.

**Performance FX**

- Choose a mode and raise `MIX`; the division sets the tempo relationship.
- `A/B BYPASS` compares the dry sampler path against the full chain.

**Tracker**

- Click a cell to select; double-click to toggle a note.
- Right-click for the command menu.
- Arrow keys move the selection; Delete clears; Return toggles.
- Shift-wheel nudges the selected velocity; wheel scrolls rows.

**Global**

- `SPACE` starts and stops the sequencer.
- `1` to `7` jump to a page.
- `R` rewinds, `P` panics.
- `PLAY` starts the internal pattern transport.
- `STOP` halts the pattern and mutes local playback until PLAY.
- `REWIND` returns the internal playhead to the start.
- `AUDITION BREAK` plays the raw sample once and stops the pattern first.
- `TEMPO SYNC` / `DAW SYNC` choose host tempo and host transport follow.
- `EXPORT` opens audio/MIDI/pattern export from any page.
- `TAPE STOP` performs the transport ramp.
- `PANIC` stops the internal clock, all voices and chain playback.

---

## Validation

- `ACNABREAKS_SmokeTest`: **PASS (0 failures)**, 73 checks covering parameters, slicing,
  DNA, generation, starter pattern seeding, tracker events, mutation history, DSP stability,
  performance FX, spectral freeze/shift, time-stretch, whole-break audition, PLAY after
  audition, STOP/REWIND, A/B bypass, state recall, WAV, MIDI, pattern, slice export,
  resampling, song arrangement and wrap, per-section break/bass dynamics and mutes,
  song-mode DSP, sub-bass synthesis, vintage model printing, slice-chain
  editing/rendering and song/slice-chain state.
- VST3 bundle validated with JUCE's `juce_vst3_helper -validate`: **success**, version
  `0.7.1`, vendor `ACNA Audio`, sub-categories `Instrument` / `Synth`.
- Release build with MSVC 19.44 / Visual Studio 2022 Build Tools against JUCE 8.0.6.
- All seven pages rendered at 1500 x 960, the tracker at 1200 x 760, and the spectral view inspected.

---

## Known limitations

- **Windows only** in this milestone. The code is portable, but only the Windows VST3,
  standalone and installer are produced.
- The VST3 has not yet been scanned in a third-party DAW and the binaries are not signed
  with a code-signing certificate.
- The sample audio is referenced by path; it is not embedded in the plug-in state. Resampled
  audio is written to `Documents\ACNA Audio\BREAKS\Renders` before it becomes live.
- Reopening a host project restores the plug-in state by design, and the JUCE standalone
  wrapper restores its last state. Use **NEW SESSION** for a clean start.
- MIDI export preserves timing but not the audible result of probability or destructive
  tracker commands. Use audio export for the processed sound.
- Time-stretch is currently a destructive granular operation in the sample lab. Real-time
  time-stretch and a full granular cloud are not yet implemented; the current destruction
  vocabulary is reverse, retrigger, ratchet, roll, offset, pitch, filter, cut, beat repeat,
  stutter, micro-loop, gate, ring modulation, comb filtering, half/double speed, spectral
  freeze/smear/frequency shift and generation loss.
- The spectral stage adds a fixed 512-sample (about 11.6 ms at 44.1 kHz) latency and reports
  it to the host for PDC. Offline export compensates for it.
- The browser prototype and sample library are not part of this repository.

---

## Credits

ACNA BREAKS is developed by **ACNA Audio**. Built with [JUCE](https://juce.com).

The product direction acknowledges the lineage of the Akai sampler, the Amiga tracker, the
reel-to-reel tape machine and the hardware drum machine. The break is the instrument.


