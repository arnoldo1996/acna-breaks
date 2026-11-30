# ACNA BREAKS 0.5.0 - source clarity and sync controls

This update focuses on the two questions that matter most in use: **what am I hearing**
and **is the instrument following my DAW**.

## Source clarity

The transport strip now separates the sample from the sequence:

- **PLAY PATTERN** runs the internal sequencer.
- **AUDITION BREAK** plays the raw imported break once. It stops the pattern and all voices first, so it cannot be confused with the sequence.
- A live source readout shows **SOURCE / SAMPLE**, **SOURCE / PATTERN** or **SOURCE / IDLE**.
- The sample page `AUDITION` control is still a single-slice audition.
- The transport status reads `PATTERN / HOST SYNC`, `PATTERN / INTERNAL`, `SAMPLE AUDITION` or `STOPPED`.

## DAW sync controls

- **TEMPO SYNC** toggles host tempo follow.
- **DAW SYNC** toggles host play/stop and playhead follow.
- **BPM** field sets the internal tempo used when TEMPO SYNC is off.
- The header tempo readout now prefixes **HOST** or **INT** so the tempo source is visible.
- Time signature changes from the host now drive bar length for chain switching, the position readout, the waveform playhead and exported MIDI metadata.

## Less noisy sequences

Each tracker lane is now monophonic: triggering a new hit chokes the previous voice on the
same lane. Dense generated patterns no longer pile multiple slices from the same lane into
a wall of sound, while separate lanes still layer as intended.

## Validation

- `ACNABREAKS_SmokeTest`: PASS (0 failures), **51 checks**.
- New check covers whole-break audition and source reporting.
- VST3 validated with `juce_vst3_helper -validate`: success, version 0.5.0.
- All six pages, the spectral view and compact layouts rendered for QA.

## Notes

The host tempo/transport controls were already present in the engine; this release exposes
them directly and makes their state visible. The raw-break audition is a one-shot and does
not loop; long breaks play to their natural end.
