# ACNA Suite consistency

ACNA BREAKS is a first-class member of the ACNA Audio suite. The visual and engineering
language is shared with FRACTURE and DISLOCATE rather than invented per product.

## Shared visual language

| Token | Rule |
| --- | --- |
| Background | Deep, slightly tinted near-black. |
| Panel / raised / grid | Three-step dark surface hierarchy. |
| Text / muted | Warm off-white and low-saturation grey. |
| Accent | One high-energy primary colour per palette. |
| Secondary | One cool or complementary counter-colour. |

The five palettes are identical across the suite:

1. LAB LIME
2. VIOLET
3. SIGNAL AMBER
4. ICE BLUE
5. CRIMSON

Each product selects a default palette but exposes all five. Lane colours are derived from
the active accent with fixed hue offsets, so switching palette recolours the instrument
without breaking the lane order.

## Shared header

- 72 px flat panel at 1500 x 960 design size.
- Rounded logo tile at the left.
- `ACNA AUDIO` eyebrow in mono caps.
- Large product wordmark.
- Accent rule under the wordmark.
- Mono subtitle describing the instrument.
- Tempo readout, transport sync readout, palette selector and version at the right.
- Numbered page tabs below the persistent waveform / transport area.

## Shared typography

- UI: Segoe UI (via `juce::FontOptions`).
- Data, labels and tracker cells: Consolas.
- Eyebrows and button labels: mono, bold, uppercase.
- Numeric readouts: mono, bold, right-aligned.

## Shared interaction language

- Buttons use the suite's raised surface, accent toggle fill and 4 px corner.
- Rotary controls use the same track, value arc, pointer and body drawing.
- Combo boxes use the same panel fill, grid outline and accent arrow.
- Panels use 6-7 px corners and a 1 px grid outline.
- Footer carries the product line, engine summary and resize grip.

## Shared engineering standard

```
CMakeLists.txt       JUCE 8.0.6 pin, VST3 + Standalone, tests, install_vst3 target
Source/              processor, editor, parameters
Source/dsp/          engine code with no editor dependency
Source/ui/           Theme.h, LookAndFeel.*, custom views
Tests/               headless SmokeTest, EditorPreview PNG renderer
docs/                ARCHITECTURE, BREAK_DNA, RELEASE_NOTES, SUITE_CONSISTENCY
scripts/             build.ps1, package.ps1, install-vst3.ps1
installer/           Inno Setup script with selectable VST3 folder
```

The same conventions apply:

- stable APVTS parameter IDs owned by `Parameters.*`;
- atomic playhead publishing for the editor;
- no locks or allocations in steady-state `processBlock`;
- offline render through a private processor instance;
- deterministic seeds for reproducible generation;
- `ACNABREAKS_SmokeTest` as the release gate;
- VST3 validation with `juce_vst3_helper -validate`.

## Product-specific identity

BREAKS keeps its own voice inside the shared language:

- tracker rows and hex note/velocity cells;
- a DNA strip above the waveform;
- tape-machine and generation-loss language;
- mutation history and lock vocabulary;
- break-centric signal flow and naming.

The result is recognisably ACNA while remaining distinct from FRACTURE's polymetric drum
grid and DISLOCATE's spectral destruction workflow.
