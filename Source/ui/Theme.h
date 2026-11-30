#pragma once

#include <JuceHeader.h>
#include <array>

struct BreaksPalette
{
    juce::Colour background;
    juce::Colour panel;
    juce::Colour raised;
    juce::Colour grid;
    juce::Colour text;
    juce::Colour muted;
    juce::Colour accent;
    juce::Colour secondary;
};

namespace acna::breaks::ui
{
    inline juce::Font labelFont (float size, int style = juce::Font::plain)
    {
        return juce::Font (juce::FontOptions (size, style));
    }

    inline juce::Font monoFont (float size, int style = juce::Font::plain)
    {
        return juce::Font (juce::FontOptions ("Consolas", size, style));
    }

    inline juce::Colour laneColour (const BreaksPalette& palette, int lane)
    {
        constexpr std::array<float, 6> hueOffsets {
            0.00f, 0.10f, 0.40f, 0.58f, 0.76f, 0.90f
        };

        return palette.accent.withRotatedHue (hueOffsets[(size_t) juce::jlimit (0, 5, lane)]);
    }

    inline void drawPanel (juce::Graphics& g, juce::Rectangle<float> area,
                           juce::Colour fill, juce::Colour edge, float corner = 6.0f)
    {
        g.setColour (fill);
        g.fillRoundedRectangle (area, corner);
        g.setColour (edge);
        g.drawRoundedRectangle (area.reduced (0.5f), corner, 1.0f);
    }

    inline void drawSectionLabel (juce::Graphics& g, const juce::String& eyebrow,
                                  const juce::String& title, const juce::String& subtitle,
                                  juce::Rectangle<float> area, const BreaksPalette& palette,
                                  float scale)
    {
        g.setColour (palette.accent);
        g.setFont (monoFont (9.0f * scale, juce::Font::bold));
        g.drawText (eyebrow, area.removeFromTop (12.0f * scale), juce::Justification::centredLeft, false);
        g.setColour (palette.text);
        g.setFont (labelFont (16.0f * scale, juce::Font::bold));
        g.drawText (title, area.removeFromTop (22.0f * scale), juce::Justification::centredLeft, false);
        g.setColour (palette.muted);
        g.setFont (labelFont (10.0f * scale));
        g.drawText (subtitle, area.removeFromTop (16.0f * scale), juce::Justification::centredLeft, false);
    }

    const std::array<BreaksPalette, 5>& palettePresets();
}
