#include "LookAndFeel.h"

#include "AcnaBrandTheme.h"

#include <cmath>

using acna::breaks::ui::labelFont;
using acna::breaks::ui::monoFont;

namespace
{
    const std::array<BreaksPalette, 5> palettes {{
        { juce::Colour (0xff101410), juce::Colour (0xff191f1a), juce::Colour (0xff242c25), juce::Colour (0xff303a31), juce::Colour (0xffe0e9df), juce::Colour (0xff879388), juce::Colour (0xffc8ff00), juce::Colour (0xffffa72e) },
        { juce::Colour (0xff130e1b), juce::Colour (0xff1e1729), juce::Colour (0xff2a2038), juce::Colour (0xff3a2d4b), juce::Colour (0xffeee4f8), juce::Colour (0xffa696b5), juce::Colour (0xffca7cff), juce::Colour (0xff4be3c5) },
        { juce::Colour (0xff171109), juce::Colour (0xff21190e), juce::Colour (0xff302313), juce::Colour (0xff44321b), juce::Colour (0xfff5ebd5), juce::Colour (0xffaa987a), juce::Colour (0xffffb52e), juce::Colour (0xffffe18b) },
        { juce::Colour (0xff0c151c), juce::Colour (0xff13212b), juce::Colour (0xff1c303d), juce::Colour (0xff294352), juce::Colour (0xffe0f0f7), juce::Colour (0xff8ba8b7), juce::Colour (0xff55d9ff), juce::Colour (0xffa1ffd9) },
        { juce::Colour (0xff190e11), juce::Colour (0xff251519), juce::Colour (0xff351f24), juce::Colour (0xff482b32), juce::Colour (0xfff4e2e6), juce::Colour (0xffae8e94), juce::Colour (0xffff536d), juce::Colour (0xffffc857) }
    }};

    BreaksPalette brandPalette (acna::brandtheme::Mode mode)
    {
        const auto p = acna::brandtheme::makePalette (mode, acna::brandtheme::Product::Breaks);
        return { p.background, p.surface, p.surfaceAlt, p.border, p.text, p.textMuted, p.accent, p.secondary };
    }
}

namespace acna::breaks::ui
{
    const std::array<BreaksPalette, 5>& palettePresets()
    {
        return palettes;
    }
}

BreaksLookAndFeel::BreaksLookAndFeel()
{
    setPalette (0);
}

void BreaksLookAndFeel::setPalette (int index)
{
    applyPalette (palettes[(size_t) juce::jlimit (0, (int) palettes.size() - 1, index)]);
}

void BreaksLookAndFeel::setBrandMode (acna::brandtheme::Mode mode)
{
    applyPalette (brandPalette (mode));
}

void BreaksLookAndFeel::applyPalette (const BreaksPalette& newPalette)
{
    palette = newPalette;
    setColour (juce::Label::textColourId, palette.text);
    setColour (juce::TextButton::textColourOffId, palette.text);
    setColour (juce::TextButton::textColourOnId, palette.background);
    setColour (juce::TextButton::buttonColourId, palette.raised);
    setColour (juce::TextButton::buttonOnColourId, palette.accent);
    setColour (juce::ComboBox::backgroundColourId, palette.panel);
    setColour (juce::ComboBox::textColourId, palette.text);
    setColour (juce::ComboBox::outlineColourId, palette.grid);
    setColour (juce::ComboBox::arrowColourId, palette.accent);
    setColour (juce::Slider::thumbColourId, palette.accent);
    setColour (juce::Slider::rotarySliderFillColourId, palette.accent);
    setColour (juce::Slider::rotarySliderOutlineColourId, palette.grid);
    setColour (juce::Slider::textBoxTextColourId, palette.text);
    setColour (juce::Slider::textBoxBackgroundColourId, palette.panel);
    setColour (juce::Slider::textBoxOutlineColourId, palette.grid);
    setColour (juce::PopupMenu::backgroundColourId, palette.panel);
    setColour (juce::PopupMenu::textColourId, palette.text);
    setColour (juce::PopupMenu::headerTextColourId, palette.muted);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, palette.accent);
    setColour (juce::PopupMenu::highlightedTextColourId, palette.background);
    setColour (juce::TooltipWindow::backgroundColourId, palette.raised);
    setColour (juce::TooltipWindow::textColourId, palette.text);
    setColour (juce::TooltipWindow::outlineColourId, palette.accent.withAlpha (0.55f));
}

void BreaksLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                              const juce::Colour&, bool highlighted, bool down)
{
    const auto isPanic = button.getButtonText().containsIgnoreCase ("PANIC");
    const auto on = button.getToggleState();
    auto fill = isPanic ? juce::Colour (0xff6f1d27)
                        : (on ? palette.accent
                              : button.findColour (juce::TextButton::buttonColourId, true));

    if (highlighted)
        fill = fill.brighter (0.08f);
    if (down)
        fill = fill.brighter (0.14f);

    const auto bounds = button.getLocalBounds().toFloat().reduced (0.5f * uiScale);
    const auto corner = 4.0f * uiScale;

    g.setColour (fill);
    g.fillRoundedRectangle (bounds, corner);
    g.setColour (isPanic ? juce::Colour (0xffb84250) : (on ? palette.accent.brighter (0.2f) : palette.grid));
    g.drawRoundedRectangle (bounds, corner, 1.0f * uiScale);

    if (on && ! isPanic)
    {
        g.setColour (palette.background.withAlpha (0.14f));
        g.fillRoundedRectangle (bounds.reduced (2.0f * uiScale), corner);
    }
}

void BreaksLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                          float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                                          juce::Slider& slider)
{
    auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (2.0f * uiScale);
    const auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;

    if (radius <= 3.0f)
        return;

    const auto centreX = bounds.getCentreX();
    const auto centreY = bounds.getCentreY();
    const auto arcRadius = radius - 3.5f * uiScale;
    const auto angle = rotaryStartAngle + juce::jlimit (0.0f, 1.0f, sliderPos)
                                          * (rotaryEndAngle - rotaryStartAngle);
    const auto fill = slider.findColour (juce::Slider::rotarySliderFillColourId);

    juce::Path track;
    track.addCentredArc (centreX, centreY, arcRadius, arcRadius, 0.0f,
                         rotaryStartAngle, rotaryEndAngle, true);
    g.setColour (palette.grid.withAlpha (0.85f));
    g.strokePath (track, juce::PathStrokeType (2.4f * uiScale, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));

    if (sliderPos > 0.001f)
    {
        juce::Path value;
        value.addCentredArc (centreX, centreY, arcRadius, arcRadius, 0.0f,
                             rotaryStartAngle, angle, true);
        g.setColour (fill.withAlpha (0.18f));
        g.strokePath (value, juce::PathStrokeType (7.0f * uiScale, juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));
        g.setColour (fill);
        g.strokePath (value, juce::PathStrokeType (2.4f * uiScale, juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));
    }

    const auto bodyRadius = juce::jmax (3.0f, arcRadius - 5.0f * uiScale);
    g.setColour (palette.panel);
    g.fillEllipse (centreX - bodyRadius, centreY - bodyRadius, bodyRadius * 2.0f, bodyRadius * 2.0f);
    g.setColour (palette.grid);
    g.drawEllipse (centreX - bodyRadius, centreY - bodyRadius, bodyRadius * 2.0f, bodyRadius * 2.0f,
                   1.0f * uiScale);

    juce::Path pointer;
    pointer.startNewSubPath (centreX, centreY - bodyRadius * 0.16f);
    pointer.lineTo (centreX, centreY - bodyRadius * 0.82f);
    pointer.applyTransform (juce::AffineTransform::rotation (angle, centreX, centreY));

    g.setColour (fill.brighter (0.3f));
    g.strokePath (pointer, juce::PathStrokeType (2.0f * uiScale, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
}

void BreaksLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool buttonDown,
                                      int buttonX, int buttonY, int buttonW, int buttonH,
                                      juce::ComboBox& box)
{
    auto fill = palette.panel;

    if (buttonDown)
        fill = fill.brighter (0.08f);

    g.setColour (fill);
    g.fillRoundedRectangle (0.0f, 0.0f, (float) width, (float) height, 5.0f * uiScale);
    g.setColour (palette.grid);
    g.drawRoundedRectangle (0.5f * uiScale, 0.5f * uiScale,
                            (float) width - 1.0f * uiScale, (float) height - 1.0f * uiScale,
                            5.0f * uiScale, 1.0f * uiScale);

    const auto centerX = (float) (buttonX + buttonW / 2);
    const auto centerY = (float) (buttonY + buttonH / 2);
    juce::Path arrow;
    arrow.addTriangle (centerX - 4.0f * uiScale, centerY - 1.0f * uiScale,
                       centerX + 4.0f * uiScale, centerY - 1.0f * uiScale,
                       centerX, centerY + 3.5f * uiScale);
    g.setColour (palette.accent);
    g.fillPath (arrow);
    juce::ignoreUnused (box);
}

juce::Font BreaksLookAndFeel::getLabelFont (juce::Label& label)
{
    juce::ignoreUnused (label);
    return labelFont (14.0f * uiScale);
}

juce::Font BreaksLookAndFeel::getComboBoxFont (juce::ComboBox& box)
{
    juce::ignoreUnused (box);
    return labelFont (14.0f * uiScale);
}

juce::Font BreaksLookAndFeel::getTextButtonFont (juce::TextButton& button, int buttonHeight)
{
    juce::ignoreUnused (button);
    return monoFont (juce::jlimit (8.0f, 13.0f * uiScale, (float) buttonHeight * 0.34f),
                     juce::Font::bold);
}
