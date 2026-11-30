# ACNA BREAKS 0.3.0 - performance FX and spectral view

This milestone adds the performance/destruction layer and an analytical view of the break,
without changing the project structure or the ACNA Suite language introduced in 0.2.0.

## New performance FX

The new **06 FX** page drives a tempo-locked master performance stage:

| Mode | Behaviour |
| --- | --- |
| **BEAT REPEAT** | Captures the selected division and repeats it with feedback decay. |
| **STUTTER** | Short capture repeated rapidly for rolls and fills. |
| **MICRO LOOP** | Continuously loops the last division. |
| **GATE** | Tempo-locked amplitude gate with a smoothed duty cycle. |
| **RING MOD** | Sine carrier from 20 Hz to 8 kHz for metallic sidebands. |
| **COMB** | Feedback comb filter tuned by the division with tone damping. |
| **HALF SPEED** | One-second capture replayed at 0.5x for pitched tape-style slowdowns. |
| **DOUBLE SPEED** | One-second capture replayed at 2x for pitched-up stutters. |

Controls: mode, division (1/16 to 1 bar), repeats, mix, feedback, tone, ring rate and gate.
A **DIVISION MAP** visualises the repeat count.

## A/B monitor

`A/B BYPASS` bypasses the complete processing chain - filter, drive, tape, performance FX,
delay, reverb and width - leaving only output gain and the safety ceiling. The monitor card
shows the current output level and the exact signal path.

## Spectral view

The sample laboratory now toggles between waveform and a log-frequency spectrogram:

- 512-point FFT analysis on the message thread.
- Cached low-resolution colour cells for fast repainting.
- Slice regions, markers and playhead remain visible over the spectrogram.
- Recomputed when a new sample is loaded.
- `SPECTRUM` toggle sits beside REVERSE / MUTE / LOOP.

## New parameters

`fxMode`, `fxDivision`, `fxRepeats`, `fxMix`, `fxFeedback`, `fxTone`, `fxRate`, `fxGate`.

## Validation

- `ACNABREAKS_SmokeTest`: PASS (0 failures), 41 checks.
- New checks cover beat repeat stability and audio, ring mod, half speed, gate and A/B bypass.
- VST3 validated with `juce_vst3_helper -validate`: success, version 0.3.0.
- All six pages rendered at 1500 x 960; compact 1200 x 760 layouts checked.
- Spectral view rendered and inspected.

## Notes

The spectral view is an analysis display. A true spectral processing stage (freeze, smear,
frequency shifting) is still on the roadmap, alongside time-stretch and granular stutter.
