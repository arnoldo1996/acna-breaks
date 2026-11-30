# BREAK DNA

Break DNA is the structural profile computed when a break is loaded or re-sliced. It is
what lets ACNA BREAKS generate variations that still sound related to the source instead
of producing unrelated random patterns.

## Analysis

`BreakSample::analyse` performs the following on the message thread:

1. **Transient detection** - RMS envelope at roughly 5 ms hops, peak picking with a
   sensitivity-scaled threshold and a minimum spacing (45 ms by default).
2. **Slicing** - onsets become slice boundaries; the sample is capped at 64 chops.
3. **Role classification** - each slice is analysed for low-frequency energy ratio,
   zero-crossing rate, duration and spectral centroid (1024-point FFT):
   - **kick** - low-frequency dominant and/or very dark;
   - **hat** - very bright and short;
   - **snare** - bright or noisy but longer than a hat;
   - **percussion** - everything else.
4. **Tempo estimate** - median inter-onset interval folded into 120-200 BPM.
5. **Rhythm masks** - slices are quantised to a 16-step bar at the estimated tempo; kick,
   snare and hat masks and an accent profile are stored.
6. **Swing** - average fractional placement of off-grid (odd) onsets, expressed as a
   percentage around straight time.
7. **Spectral and dynamics** - average spectral centroid, low-energy ratio, mean slice
   length, slice-length variance and dynamic range.

The result is summarised in the header and drawn in the waveform DNA strip and the
mutation page.

```
KICK 9 / SNARE 3 / HAT 0
TEMPO ESTIMATE      158.3 BPM
TRANSIENT DENSITY   9.10 / step
AVERAGE SLICE       166.7 ms
SPECTRAL CENTROID   2815.89 Hz
SWING PROFILE       44 %
DYNAMIC RANGE       5.59 x
```

The signature string (`K...S...H...`) is a compact 16-step representation of the source
rhythm. It is stored in the sample state and shown in the mutation page.

## Generation

`PatternBank::generate` builds six lanes from the DNA:

| Lane | Behaviour |
| --- | --- |
| CH01 ORIGINAL | Plays the break's slices in order with DNA accents; locked kick/snare positions are forced. |
| CH02 CHOPS | Re-seats kicks, snares and hats at DNA anchor positions, with controlled gaps. |
| CH03 GHOST | Low-velocity snare/hat ghosts with reduced probability and microtiming. |
| CH04 AMEN | Dense snare/hat variations with retrigger, ratchet and roll commands. |
| CH05 PERC | Hat and percussion motion on even and off steps. |
| CH06 GLITCH | Sparse reverse, pitch, offset, filter, ratchet and cut commands. |

The four modes change the density and the command palette:

- **CONTROLLED** - small rhythmic and velocity variations.
- **STRUCTURAL** - re-seats slices and alters the chop distribution.
- **RHYTHMIC** - emphasises rolls, ratchets, gaps and syncopation.
- **DESTRUCTIVE** - extreme pitch, reverse, filter and offset commands, higher density.

## Locks

Locks are evaluated before each generation or mutation edit:

| Lock | Preserves |
| --- | --- |
| KICK | Kick placements in the original lane. |
| SNARE | Snare placements in the original lane. |
| PITCH | No pitch commands are introduced or changed. |
| SLICES | Slice choice is not randomised. |
| GROOVE | The original lane is not regenerated at all. |

Locked kick/snare events are also protected during mutation: an edit that would change a
locked role is skipped.

## Determinism

Generation, mutation, fills and probability checks use a deterministic hash of the seed,
pattern, lane and step/ordinal. The same seed and pattern always produce the same result,
which makes A/B comparison and reproducible exports possible.

## History

Every GENERATE, MUTATE, FILL and manual recall can add an entry to the mutation history.
Up to 16 entries are stored in the plug-in state, including the captured pattern data,
seed, mode and favourite flag. Double-click an entry to recall it into the active pattern.
