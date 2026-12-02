#pragma once

#include "Theme.h"
#include "AcnaBrandTheme.h"

class BreaksLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    BreaksLookAndFeel();
    void setPalette (int index);
    void setBrandMode (acna::brandtheme::Mode mode);
    void setUiScale (float scale) noexcept { uiScale = juce::jlimit (0.40f, 2.0f, scale); }
    const BreaksPalette& getPalette() const noexcept { return palette; }

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool highlighted, bool down) override;
    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                           juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int width, int height, bool buttonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH,
                       juce::ComboBox&) override;
    juce::Font getLabelFont (juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;

private:
    void applyPalette (const BreaksPalette& newPalette);
    BreaksPalette palette;
    float uiScale = 1.0f;
};
