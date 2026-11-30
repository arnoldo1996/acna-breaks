# ACNA BREAKS 0.4.0 - spectral processing and time-stretch

This milestone completes the remaining sound-design pillar: a real STFT spectral stage and
a destructive granular time-stretch workflow, both integrated into the suite-standard
project and UI.

## Spectral engine

A new `Source/dsp/SpectralEngine.*` stage sits after Performance FX and before delay:

- 512-point FFT, 75% overlap, Hann analysis and synthesis windows.
- **FREEZE** holds the spectral envelope while phase continues to advance.
- **SMEAR** smooths magnitudes over time.
- **SHIFT** moves spectral bins for linear frequency shifting in Hz.
- **MIX** blends the spectral path with the dry path.
- Fixed 512-sample latency (about 11.6 ms at 44.1 kHz), reported to the host for PDC.
- The dry path is delayed to match, so wet/dry remain phase aligned.
- Offline export renders the extra latency and trims it, so exported files start at time zero.

The four controls live on the **06 FX** page beside the performance FX and the A/B monitor.

## Granular time-stretch

The sample laboratory now includes **TIME STRETCH**:

- Range 50% to 200%.
- 60 ms Hann grains with 50% overlap.
- Independent of pitch.
- Destructive: renders a new sample, writes it to `%APPDATA%\ACNA Breaks\Stretched`, and
  re-analyses the slice map and Break DNA.
- `APPLY STRETCH` replaces the live sample with the stretched version.

## UI

- Sample page: two-row REVERSE / MUTE / LOOP / SPECTRUM toggles and a time-stretch section.
- FX page: FREEZE / SMEAR / SHIFT / MIX spectral controls and updated signal flow.
- A/B bypass still bypasses the complete chain, including the spectral stage.

## New parameters

`spectralFreeze`, `spectralSmear`, `spectralShift`, `spectralMix`.

## Validation

- `ACNABREAKS_SmokeTest`: PASS (0 failures), **49 checks**.
- New checks: PDC latency, finite spectral freeze/shift, audible spectral output, stretch
  render and stretched length ratio.
- VST3 validated with `juce_vst3_helper -validate`: success, version 0.4.0.
- All six pages and the spectral view rendered for layout QA.

## Notes

Time-stretch is currently an offline/destructive sample-lab operation. Real-time
time-stretch and a full granular cloud remain future work. The spectral stage's latency is
constant and reported for host delay compensation.
