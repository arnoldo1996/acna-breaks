#include "PluginEditor.h"
#include "ui/Theme.h"
#include "AcnaUserPaths.h"
#include "AcnaBrand.h"

#include <cmath>
#include <vector>

using namespace acna::breaks;
using namespace acna::breaks::ui;

namespace
{
    constexpr int designWidth = 1500;
    constexpr int designHeight = 960;
    constexpr int headerHeight = 72;
    constexpr int transportHeight = 58;
    constexpr int waveformHeight = 196;
    constexpr int tabHeight = 38;
    constexpr int footerHeight = 30;

    BreaksPalette paletteFor (juce::Component& component)
    {
        if (auto* look = dynamic_cast<BreaksLookAndFeel*> (&component.getLookAndFeel()))
            return look->getPalette();

        return palettePresets()[0];
    }

    void styleCaption (juce::Label& label, const juce::String& text, float size, int style = juce::Font::bold)
    {
        label.setText (text, juce::dontSendNotification);
        label.setFont (monoFont (size, style));
        label.setJustificationType (juce::Justification::centredLeft);
    }

    void styleKnob (juce::Slider& slider)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 16);
        slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f,
                                    juce::MathConstants<float>::pi * 2.8f, true);
    }

    void styleMiniSlider (juce::Slider& slider)
    {
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setColour (juce::Slider::trackColourId, juce::Colours::transparentBlack);
    }

    void styleTab (juce::TextButton& button)
    {
        button.setClickingTogglesState (false);
    }

    juce::String msLabel (double milliseconds)
    {
        return juce::String (milliseconds, milliseconds < 100.0 ? 1 : 0) + " ms";
    }

    const char* roleShort (SliceRole role)
    {
        switch (role)
        {
            case SliceRole::kick:       return "KICK";
            case SliceRole::snare:      return "SNARE";
            case SliceRole::hat:        return "HAT";
            case SliceRole::percussion: return "PERC";
            case SliceRole::texture:    return "TEXTURE";
        }

        return "PERC";
    }

    juce::Image makeSpectrogram (const BreakSample& sample, int width, int height,
                                 const BreaksPalette& palette)
    {
        juce::Image image (juce::Image::RGB, juce::jmax (64, width), juce::jmax (32, height), true);
        image.clear (image.getBounds(), palette.background);

        const auto total = sample.length();

        if (total < 1024)
            return image;

        constexpr int fftOrder = 9;
        constexpr int fftSize = 1 << fftOrder;
        juce::dsp::FFT fft (fftOrder);
        std::vector<float> data ((size_t) fftSize * 2, 0.0f);

        for (int x = 0; x < image.getWidth(); ++x)
        {
            const auto centre = (double) x / (double) juce::jmax (1, image.getWidth() - 1) * (double) (total - 1);
            const auto start = (int) centre - fftSize / 2;
            std::fill (data.begin(), data.end(), 0.0f);

            for (int i = 0; i < fftSize; ++i)
            {
                const auto index = juce::jlimit (0, total - 1, start + i);
                const auto window = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi
                                                             * (float) i / (float) (fftSize - 1));
                data[(size_t) i] = sample.sample (0, index) * window;
            }

            fft.performFrequencyOnlyForwardTransform (data.data());

            float maximum = 1.0e-9f;

            for (int bin = 1; bin < fftSize / 2; ++bin)
                maximum = juce::jmax (maximum, data[(size_t) bin]);

            for (int y = 0; y < image.getHeight(); ++y)
            {
                const auto fraction = 1.0f - (float) y / (float) juce::jmax (1, image.getHeight() - 1);
                const auto bin = (int) std::pow ((float) (fftSize / 2 - 1), fraction);
                const auto magnitude = data[(size_t) juce::jlimit (1, fftSize / 2 - 1, bin)];
                const auto amount = std::pow (juce::jlimit (0.0f, 1.0f, magnitude / maximum), 0.35f);
                auto colour = palette.background.interpolatedWith (palette.secondary, amount);
                colour = colour.interpolatedWith (palette.accent, amount * amount * 0.9f);
                image.setPixelAt (x, y, colour);
            }
        }
        return image;
    }
}

//==============================================================================
class ACNABreaksAudioProcessorEditor::SamplePage final : public juce::Component
{
public:
    explicit SamplePage (ACNABreaksAudioProcessorEditor& e)
        : editor (e), processor (e.processor)
    {
        for (auto* slider : { &gain, &pitch, &pan, &start, &end, &sensitivity })
        {
            styleKnob (*slider);
            addAndMakeVisible (*slider);
        }

        gain.setRange (0.0, 2.0, 0.01);
        pitch.setRange (-24.0, 24.0, 0.01);
        pan.setRange (-1.0, 1.0, 0.01);
        start.setRange (0.0, 1.0, 0.001);
        end.setRange (0.0, 1.0, 0.001);
        sensitivity.setRange (0.0, 100.0, 1.0);
        sensitivity.setValue (processor.getSliceSensitivity(), juce::dontSendNotification);

        gain.setTextValueSuffix (" x");
        pitch.setTextValueSuffix (" st");
        sensitivity.setTextValueSuffix (" %");

        for (auto* label : { &gainLabel, &pitchLabel, &panLabel, &startLabel, &endLabel, &sensitivityLabel })
        {
            styleCaption (*label, "", 9.0f);
            addAndMakeVisible (*label);
        }

        gainLabel.setText ("GAIN", juce::dontSendNotification);
        pitchLabel.setText ("PITCH", juce::dontSendNotification);
        panLabel.setText ("PAN", juce::dontSendNotification);
        startLabel.setText ("START", juce::dontSendNotification);
        endLabel.setText ("END", juce::dontSendNotification);
        sensitivityLabel.setText ("SENSITIVITY", juce::dontSendNotification);

        for (auto* button : { &reverse, &mute, &loop, &audition })
        {
            button->setClickingTogglesState (button == &reverse || button == &mute || button == &loop);
            addAndMakeVisible (*button);
        }

        reverse.setButtonText ("REVERSE");
        mute.setButtonText ("MUTE");
        loop.setButtonText ("LOOP");
        audition.setButtonText ("AUDITION");
        spectrumButton.setButtonText ("SPECTRUM");
        spectrumButton.setClickingTogglesState (true);
        spectrumButton.onClick = [this] { toggleSpectrum(); };
        addAndMakeVisible (spectrumButton);

        styleKnob (stretch);
        stretch.setRange (50.0, 200.0, 1.0);
        stretch.setValue (100.0, juce::dontSendNotification);
        stretch.setTextValueSuffix (" %");
        stretch.setNumDecimalPlacesToDisplay (0);
        addAndMakeVisible (stretch);
        styleCaption (stretchLabel, "TIME STRETCH", 8.6f);
        addAndMakeVisible (stretchLabel);
        stretchButton.setButtonText ("APPLY STRETCH");
        stretchButton.onClick = [this]
        {
            if (processor.stretchCurrentSample ((float) stretch.getValue() / 100.0f))
            {
                editor.selectedSlice = 0;
                editor.waveform.setSelectedSlice (0);
                editor.refreshAll();
                editor.setStatus ("SAMPLE STRETCHED x" + juce::String (stretch.getValue() / 100.0, 2));
            }
            else
            {
                editor.setStatus ("STRETCH FAILED");
            }
        };
        addAndMakeVisible (stretchButton);

        previous.setButtonText ("<");
        next.setButtonText (">");
        addAndMakeVisible (previous);
        addAndMakeVisible (next);

        sliceSelect.setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff161b1f));
        addAndMakeVisible (sliceSelect);
        sliceSelect.onChange = [this]
        {
            if (updating)
                return;

            editor.selectedSlice = juce::jmax (0, sliceSelect.getSelectedId() - 1);
            editor.waveform.setSelectedSlice (editor.selectedSlice);
            refresh();
        };

        previous.onClick = [this]
        {
            editor.selectedSlice = juce::jmax (0, editor.selectedSlice - 1);
            editor.waveform.setSelectedSlice (editor.selectedSlice);
            refresh();
        };

        next.onClick = [this]
        {
            editor.selectedSlice = juce::jmin (juce::jmax (0, processor.getSliceCount() - 1), editor.selectedSlice + 1);
            editor.waveform.setSelectedSlice (editor.selectedSlice);
            refresh();
        };

        audition.onClick = [this] { processor.auditionSlice (editor.selectedSlice); };

        gain.onValueChange = [this] { applySlice(); };
        pitch.onValueChange = [this] { applySlice(); };
        pan.onValueChange = [this] { applySlice(); };
        start.onValueChange = [this] { applySlice(); };
        end.onValueChange = [this] { applySlice(); };
        reverse.onClick = [this] { applySlice(); };
        mute.onClick = [this] { applySlice(); };
        loop.onClick = [this] { applySlice(); };
        sensitivity.onValueChange = [this]
        {
            processor.setSliceSensitivity ((int) sensitivity.getValue());
        };
    }

    void setSelectedSlice (int index)
    {
        editor.selectedSlice = juce::jmax (0, index);
        refresh();
    }

    void toggleSpectrumForPreview()
    {
        spectrumButton.setToggleState (! spectralActive, juce::dontSendNotification);
        toggleSpectrum();
    }

    void refresh()
    {
        const auto sample = processor.getSample();
        const auto count = sample != nullptr ? sample->numSlices() : 0;
        const auto enabled = sample != nullptr && count > 0;

        gain.setEnabled (enabled);
        pitch.setEnabled (enabled);
        pan.setEnabled (enabled);
        start.setEnabled (enabled);
        end.setEnabled (enabled);
        sensitivity.setEnabled (enabled);
        reverse.setEnabled (enabled);
        mute.setEnabled (enabled);
        loop.setEnabled (enabled);
        audition.setEnabled (enabled);
        sliceSelect.setEnabled (enabled);
        previous.setEnabled (enabled);
        next.setEnabled (enabled);

        if (! enabled)
        {
            updating = true;
            sliceSelect.clear (juce::dontSendNotification);
            updating = false;
            spectrumButton.setEnabled (false);

            if (spectralActive)
            {
                spectralActive = false;
                spectrumButton.setToggleState (false, juce::dontSendNotification);
                editor.waveform.setSpectralView (false, { });
            }

            repaint();
            return;
        }

        editor.selectedSlice = juce::jlimit (0, count - 1, editor.selectedSlice);

        updating = true;

        if (sliceSelect.getNumItems() != count)
        {
            sliceSelect.clear (juce::dontSendNotification);

            for (int index = 0; index < count; ++index)
                sliceSelect.addItem ("SLICE " + juce::String (index + 1).paddedLeft ('0', 2)
                                     + "  /  " + juce::String (sample->slices[(size_t) index].role == SliceRole::kick ? "KICK"
                                                              : sample->slices[(size_t) index].role == SliceRole::snare ? "SNARE"
                                                              : sample->slices[(size_t) index].role == SliceRole::hat ? "HAT"
                                                              : "PERC"), index + 1);
        }

        sliceSelect.setSelectedId (editor.selectedSlice + 1, juce::dontSendNotification);

        const auto& slice = sample->slices[(size_t) editor.selectedSlice];
        const auto total = (double) juce::jmax (1, sample->length());

        gain.setValue (slice.gain, juce::dontSendNotification);
        pitch.setValue (slice.pitch, juce::dontSendNotification);
        pan.setValue (slice.pan, juce::dontSendNotification);
        start.setValue ((double) slice.start / total, juce::dontSendNotification);
        end.setValue ((double) slice.end / total, juce::dontSendNotification);
        reverse.setToggleState (slice.reverse, juce::dontSendNotification);
        mute.setToggleState (slice.mute, juce::dontSendNotification);
        loop.setToggleState (slice.loop, juce::dontSendNotification);
        sensitivity.setValue (processor.getSliceSensitivity(), juce::dontSendNotification);
        spectrumButton.setEnabled (enabled);
        stretch.setEnabled (enabled);
        stretchButton.setEnabled (enabled);

        updating = false;

        if (enabled && spectralActive && cachedGeneration != sample->generation)
            updateSpectrogram();

        repaint();
    }

    void toggleSpectrum()
    {
        spectralActive = spectrumButton.getToggleState();

        if (! spectralActive)
        {
            editor.waveform.setSpectralView (false, { });
            editor.setStatus ("WAVEFORM VIEW");
            return;
        }

        updateSpectrogram();
        editor.setStatus ("SPECTRAL VIEW");
    }

    void updateSpectrogram()
    {
        const auto sample = processor.getSample();

        if (sample == nullptr)
            return;

        cachedGeneration = sample->generation;
        editor.waveform.setSpectralView (true, makeSpectrogram (*sample, 900, 220, paletteFor (*this)));
    }

    void mouseDown (const juce::MouseEvent& event) override
    {
        for (int index = 0; index < chipCount; ++index)
        {
            if (chipBounds[(size_t) index].contains (event.position))
            {
                editor.selectedSlice = index;
                editor.waveform.setSelectedSlice (index);
                refresh();
                return;
            }
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto palette = paletteFor (*this);
        chipCount = 0;
        drawPanel (g, getLocalBounds().toFloat(), palette.panel.withAlpha (0.55f), palette.grid, 6.0f);

        drawSectionLabel (g, "01 / SAMPLE LABORATORY", "SLICE INSPECTOR",
                          "Every edit is drawn back onto the waveform: reverse, trim, gain and pitch.",
                          getLocalBounds().toFloat().reduced (16.0f).removeFromTop (50.0f),
                          palette, editor.uiScale);

        auto dnaArea = getLocalBounds().toFloat().reduced (16.0f);
        dnaArea.removeFromTop (58.0f);
        dnaArea.removeFromLeft (402.0f * editor.uiScale);

        drawPanel (g, dnaArea, palette.panel, palette.grid, 6.0f);

        const auto sample = processor.getSample();

        if (sample == nullptr)
        {
            g.setColour (palette.muted);
            g.setFont (monoFont (11.0f * editor.uiScale));
            g.drawText ("LOAD A BREAK TO PROFILE ITS DNA", dnaArea.toNearestInt(),
                        juce::Justification::centred, false);
            return;
        }

        const auto& dna = sample->dna;
        auto inner = dnaArea.reduced (16.0f, 10.0f);

        g.setColour (palette.muted);
        g.setFont (monoFont (9.0f * editor.uiScale, juce::Font::bold));
        g.drawText ("BREAK DNA", inner.removeFromTop (14.0f).toNearestInt(),
                    juce::Justification::centredLeft, false);

        g.setColour (palette.text);
        g.setFont (monoFont (10.0f * editor.uiScale, juce::Font::bold));
        g.drawText (dna.summary(), inner.removeFromTop (18.0f).toNearestInt(),
                    juce::Justification::centredLeft, false);

        const auto lineHeight = 15.0f * editor.uiScale;
        const auto drawMetric = [&] (const juce::String& name, const juce::String& value)
        {
            auto line = inner.removeFromTop (lineHeight);
            g.setColour (palette.muted);
            g.setFont (monoFont (8.6f * editor.uiScale, juce::Font::bold));
            g.drawText (name, line.toNearestInt(), juce::Justification::centredLeft, false);
            g.setColour (palette.text);
            g.setFont (monoFont (8.6f * editor.uiScale));
            g.drawText (value, line.toNearestInt(), juce::Justification::centredRight, false);
        };

        drawMetric ("TEMPO ESTIMATE", juce::String (dna.tempo, 1) + " BPM");
        drawMetric ("TRANSIENT DENSITY", juce::String (dna.transientDensity, 2) + " / step");
        drawMetric ("AVERAGE SLICE", juce::String (dna.averageSliceMs, 1) + " ms");
        drawMetric ("SPECTRAL CENTROID", juce::String (dna.spectralCentroidHz, 0) + " Hz");
        drawMetric ("SWING PROFILE", juce::String (juce::roundToInt ((dna.swing - 0.5f) * 200.0f)) + " %");
        drawMetric ("DYNAMIC RANGE", juce::String (dna.dynamicRange, 2) + " x");

        inner.removeFromTop (6.0f * editor.uiScale);

        // Rhythm masks.
        const auto maskWidth = inner.getWidth() / 16.0f;
        const auto rowHeight = 14.0f * editor.uiScale;
        const std::array<const char*, 3> rowNames { "KICK", "SNARE", "HAT" };

        for (int row = 0; row < 3; ++row)
        {
            auto rowArea = inner.removeFromTop (rowHeight);
            g.setColour (palette.muted);
            g.setFont (monoFont (7.6f * editor.uiScale, juce::Font::bold));
            g.drawText (rowNames[(size_t) row], rowArea.removeFromLeft (42.0f * editor.uiScale).toNearestInt(),
                        juce::Justification::centredLeft, false);

            for (int step = 0; step < 16; ++step)
            {
                const auto cell = juce::Rectangle<float> (rowArea.getX() + maskWidth * (float) step,
                                                          rowArea.getY(), maskWidth - 1.5f, rowHeight - 2.0f)
                                      .reduced (1.0f, 1.0f);
                const auto on = row == 0 ? dna.kickMask[(size_t) step]
                                        : (row == 1 ? dna.snareMask[(size_t) step] : dna.hatMask[(size_t) step]);
                g.setColour (on ? laneColour (palette, row) : palette.grid.withAlpha (0.45f));
                g.fillRoundedRectangle (cell, 1.5f);
            }
        }

        inner.removeFromTop (8.0f * editor.uiScale);

        // Accent profile.
        g.setColour (palette.muted);
        g.setFont (monoFont (7.6f * editor.uiScale, juce::Font::bold));
        g.drawText ("ACCENT", inner.removeFromTop (12.0f).toNearestInt(),
                    juce::Justification::centredLeft, false);

        auto accentArea = inner.removeFromTop (34.0f * editor.uiScale);
        const auto accentWidth = accentArea.getWidth() / 16.0f;

        for (int step = 0; step < 16; ++step)
        {
            const auto value = juce::jlimit (0.0f, 1.0f, dna.accent[(size_t) step]);
            auto bar = juce::Rectangle<float> (accentArea.getX() + accentWidth * (float) step,
                                               accentArea.getBottom() - value * accentArea.getHeight(),
                                               accentWidth - 2.0f, value * accentArea.getHeight());
            g.setColour (palette.secondary.withAlpha (0.35f + value * 0.55f));
            g.fillRect (bar);
        }

        auto sourceArea = inner.reduced (0.0f, 6.0f * editor.uiScale);
        g.setColour (palette.muted);
        g.setFont (monoFont (7.4f * editor.uiScale, juce::Font::bold));
        g.drawText ("SOURCE", sourceArea.removeFromTop (12.0f * editor.uiScale).toNearestInt(),
                    juce::Justification::centredLeft, false);

        g.setColour (palette.text);
        g.setFont (monoFont (8.0f * editor.uiScale));
        g.drawFittedText (sample->name, sourceArea.removeFromTop (14.0f * editor.uiScale).toNearestInt(),
                          juce::Justification::centredLeft, 1);

        g.setColour (palette.muted);
        g.setFont (monoFont (7.8f * editor.uiScale));
        const auto seconds = (double) sample->length() / sample->sourceSampleRate;
        g.drawText ("DURATION  " + juce::String (seconds, 2) + " s   /   "
                        + juce::String (sample->sourceSampleRate, 0) + " Hz   /   STEREO   /   "
                        + juce::String (sample->numSlices()) + " SLICES",
                    sourceArea.removeFromTop (14.0f * editor.uiScale).toNearestInt(),
                    juce::Justification::centredLeft, false);
        g.drawText ("SIGNATURE  " + dna.signature(),
                    sourceArea.removeFromTop (14.0f * editor.uiScale).toNearestInt(),
                    juce::Justification::centredLeft, true);

        // Tappable slice map.
        sourceArea.removeFromTop (6.0f * editor.uiScale);
        g.setColour (palette.muted);
        g.setFont (monoFont (7.4f * editor.uiScale, juce::Font::bold));
        g.drawText ("SLICE MAP", sourceArea.removeFromTop (12.0f * editor.uiScale).toNearestInt(),
                    juce::Justification::centredLeft, false);

        chipCount = 0;
        constexpr int columns = 8;
        const auto chipHeight = 22.0f * editor.uiScale;
        const auto chipWidth = sourceArea.getWidth() / (float) columns;
        const auto maxRows = juce::jmax (1, (int) (sourceArea.getHeight() / chipHeight));

        for (int index = 0; index < sample->numSlices() && index < columns * maxRows
                            && index < maxSlices; ++index)
        {
            const auto& slice = sample->slices[(size_t) index];
            const auto row = index / columns;
            const auto column = index % columns;
            auto chip = juce::Rectangle<float> (sourceArea.getX() + chipWidth * (float) column,
                                                 sourceArea.getY() + chipHeight * (float) row,
                                                 chipWidth - 3.0f, chipHeight - 3.0f);
            chipBounds[(size_t) index] = chip;
            ++chipCount;

            const auto colour = laneColour (palette, (int) slice.role);
            const auto selected = index == editor.selectedSlice;
            g.setColour (selected ? colour.withAlpha (0.35f) : colour.withAlpha (0.10f));
            g.fillRoundedRectangle (chip, 3.0f);
            g.setColour (selected ? colour : colour.withAlpha (0.45f));
            g.drawRoundedRectangle (chip, 3.0f, selected ? 1.6f : 1.0f);
            g.setColour (selected ? palette.text : palette.muted);
            g.setFont (monoFont (7.2f * editor.uiScale, juce::Font::bold));
            g.drawText (juce::String (index + 1).paddedLeft ('0', 2) + " "
                            + roleShort (slice.role) + (slice.reverse ? " R" : ""),
                        chip.reduced (4.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, false);
        }
    }

    void resized() override
    {
        const auto scale = editor.uiScale;
        auto area = getLocalBounds().reduced (juce::roundToInt (16.0f * scale));
        area.removeFromTop (juce::roundToInt (58.0f * scale));
        auto left = area.removeFromLeft (juce::roundToInt (378.0f * scale));

        auto top = left.removeFromTop (juce::roundToInt (28.0f * scale));
        previous.setBounds (top.removeFromLeft (juce::roundToInt (30.0f * scale)).reduced (2));
        next.setBounds (top.removeFromLeft (juce::roundToInt (30.0f * scale)).reduced (2));
        sliceSelect.setBounds (top.removeFromLeft (juce::roundToInt (200.0f * scale)).reduced (2));
        audition.setBounds (top.removeFromRight (juce::roundToInt (96.0f * scale)).reduced (2));

        left.removeFromTop (juce::roundToInt (10.0f * scale));

        const auto knobWidth = juce::roundToInt (108.0f * scale);
        const auto knobHeight = juce::roundToInt (104.0f * scale);

        juce::Slider* sliders[] { &gain, &pitch, &pan, &start, &end, &sensitivity };
        juce::Label* labels[] { &gainLabel, &pitchLabel, &panLabel, &startLabel, &endLabel, &sensitivityLabel };

        for (int index = 0; index < 6; ++index)
        {
            const auto column = index % 3;
            const auto row = index / 3;
            const auto x = left.getX() + column * knobWidth;
            const auto y = left.getY() + row * (knobHeight + juce::roundToInt (6.0f * scale));
            labels[index]->setBounds (x, y, knobWidth, juce::roundToInt (14.0f * scale));
            sliders[index]->setBounds (x, y + juce::roundToInt (14.0f * scale), knobWidth,
                                       knobHeight - juce::roundToInt (14.0f * scale));
        }

        left.removeFromTop (juce::roundToInt (224.0f * scale));
        auto toggleRow = left.removeFromTop (juce::roundToInt (58.0f * scale));
        const auto toggleWidth = (toggleRow.getWidth() - juce::roundToInt (8.0f * scale)) / 2;
        auto toggleTop = toggleRow.removeFromTop (juce::roundToInt (28.0f * scale));
        reverse.setBounds (toggleTop.removeFromLeft (toggleWidth).reduced (2));
        mute.setBounds (toggleTop.reduced (2));
        auto toggleBottom = toggleRow.removeFromTop (juce::roundToInt (28.0f * scale));
        loop.setBounds (toggleBottom.removeFromLeft (toggleWidth).reduced (2));
        spectrumButton.setBounds (toggleBottom.reduced (2));

        left.removeFromTop (juce::roundToInt (8.0f * scale));
        auto stretchRow = left.removeFromTop (juce::roundToInt (108.0f * scale));
        stretchLabel.setBounds (stretchRow.removeFromTop (juce::roundToInt (13.0f * scale)));
        auto stretchKnobCell = stretchRow.removeFromLeft (juce::roundToInt (96.0f * scale));
        stretch.setBounds (stretchKnobCell);
        stretchButton.setBounds (stretchRow.withSizeKeepingCentre (juce::roundToInt (116.0f * scale),
                                                                   juce::roundToInt (28.0f * scale)));
    }

private:
    void applySlice()
    {
        if (updating)
            return;

        const auto sample = processor.getSample();

        if (sample == nullptr)
            return;

        const auto count = sample->numSlices();

        if (! juce::isPositiveAndBelow (editor.selectedSlice, count))
            return;

        auto slice = sample->slices[(size_t) editor.selectedSlice];
        const auto total = sample->length();
        slice.gain = (float) gain.getValue();
        slice.pitch = (float) pitch.getValue();
        slice.pan = (float) pan.getValue();
        slice.start = juce::jlimit (0, juce::jmax (0, total - 2), (int) (start.getValue() * (double) total));
        slice.end = juce::jlimit (slice.start + 1, total, (int) (end.getValue() * (double) total));
        slice.reverse = reverse.getToggleState();
        slice.mute = mute.getToggleState();
        slice.loop = loop.getToggleState();
        processor.updateSlice (editor.selectedSlice, slice);
        editor.waveform.refresh();
        editor.setStatus ("SLICE " + juce::String (editor.selectedSlice + 1) + " UPDATED");
    }

    ACNABreaksAudioProcessorEditor& editor;
    ACNABreaksAudioProcessor& processor;

    juce::Slider gain, pitch, pan, start, end, sensitivity;
    juce::Label gainLabel, pitchLabel, panLabel, startLabel, endLabel, sensitivityLabel;
    juce::TextButton reverse { "REVERSE" }, mute { "MUTE" }, loop { "LOOP" }, audition { "AUDITION" };
    juce::TextButton spectrumButton { "SPECTRUM" };
    juce::TextButton previous { "<" }, next { ">" };
    juce::Slider stretch;
    juce::Label stretchLabel;
    juce::TextButton stretchButton { "APPLY STRETCH" };
    juce::ComboBox sliceSelect;
    bool updating = false;
    bool spectralActive = false;
    int cachedGeneration = -1;
    std::array<juce::Rectangle<float>, maxSlices> chipBounds;
    int chipCount = 0;
};

//==============================================================================
class ACNABreaksAudioProcessorEditor::TrackerPage final : public juce::Component
{
public:
    explicit TrackerPage (ACNABreaksAudioProcessorEditor& e)
        : editor (e), processor (e.processor), grid (e.processor)
    {
        addAndMakeVisible (grid);
        grid.onSelectionChanged = [this] (int lane, int step)
        {
            selectedLane = lane;
            selectedStep = step;
            updateInspector();
        };
        grid.onEventChanged = [this] { updateInspector(); refresh(); };

        for (int lane = 0; lane < numLanes; ++lane)
        {
            laneLabels[(size_t) lane].setText (laneNames[(size_t) lane], juce::dontSendNotification);
            laneLabels[(size_t) lane].setFont (monoFont (8.6f, juce::Font::bold));
            addAndMakeVisible (laneLabels[(size_t) lane]);

            styleMiniSlider (laneLength[(size_t) lane]);
            laneLength[(size_t) lane].setRange (1.0, 32.0, 1.0);
            addAndMakeVisible (laneLength[(size_t) lane]);

            styleMiniSlider (laneLevel[(size_t) lane]);
            laneLevel[(size_t) lane].setRange (0.0, 1.0, 0.001);
            addAndMakeVisible (laneLevel[(size_t) lane]);

            styleMiniSlider (lanePan[(size_t) lane]);
            lanePan[(size_t) lane].setRange (-1.0, 1.0, 0.001);
            addAndMakeVisible (lanePan[(size_t) lane]);

            laneRate[(size_t) lane].addItemList (laneRateNames(), 1);
            laneRate[(size_t) lane].setSelectedId (2, juce::dontSendNotification);
            addAndMakeVisible (laneRate[(size_t) lane]);

            laneMute[(size_t) lane].setButtonText ("M");
            laneMute[(size_t) lane].setClickingTogglesState (true);
            addAndMakeVisible (laneMute[(size_t) lane]);

            laneLengthAttachment[(size_t) lane] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
                processor.parameters, laneParamId (lane, "length"), laneLength[(size_t) lane]);
            laneLevelAttachment[(size_t) lane] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
                processor.parameters, laneParamId (lane, "level"), laneLevel[(size_t) lane]);
            lanePanAttachment[(size_t) lane] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
                processor.parameters, laneParamId (lane, "pan"), lanePan[(size_t) lane]);
            laneRateAttachment[(size_t) lane] = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
                processor.parameters, laneParamId (lane, "rate"), laneRate[(size_t) lane]);
            laneMuteAttachment[(size_t) lane] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
                processor.parameters, laneParamId (lane, "mute"), laneMute[(size_t) lane]);
        }

        for (int slot = 0; slot < numPatterns; ++slot)
        {
            slotButtons[(size_t) slot].setButtonText (juce::String (slot + 1).paddedLeft ('0', 2));
            slotButtons[(size_t) slot].onClick = [this, slot] { processor.setPatternSlot (slot); refresh(); };
            addAndMakeVisible (slotButtons[(size_t) slot]);
        }

        for (auto* button : { &seqRewind, &seqPlay, &seqStop })
            addAndMakeVisible (*button);

        seqPlay.setClickingTogglesState (true);
        seqRewind.onClick = [this] { processor.rewindTransport(); refresh(); };
        seqPlay.onClick = [this]
        {
            if (seqPlay.getToggleState())
                processor.startSequencer();
            else
                processor.stopTransport();

            refresh();
        };
        seqStop.onClick = [this] { processor.stopTransport(); refresh(); };

        for (auto* slider : { &note, &velocity, &probability, &micro, &commandValue })
        {
            styleKnob (*slider);
            addAndMakeVisible (*slider);
        }

        note.setRange (0.0, 63.0, 1.0);
        velocity.setRange (1.0, 127.0, 1.0);
        probability.setRange (0.0, 100.0, 1.0);
        micro.setRange (-100.0, 100.0, 1.0);
        commandValue.setRange (0.0, 255.0, 1.0);

        note.setTextValueSuffix ("");
        velocity.setTextValueSuffix ("");
        probability.setTextValueSuffix (" %");
        micro.setTextValueSuffix (" %");
        commandValue.setTextValueSuffix (" H");

        for (auto* label : { &noteLabel, &velocityLabel, &probabilityLabel, &microLabel, &commandLabel, &valueLabel })
        {
            styleCaption (*label, "", 8.5f);
            addAndMakeVisible (*label);
        }

        noteLabel.setText ("NOTE", juce::dontSendNotification);
        velocityLabel.setText ("VELOCITY", juce::dontSendNotification);
        probabilityLabel.setText ("CHANCE", juce::dontSendNotification);
        microLabel.setText ("MICRO", juce::dontSendNotification);
        commandLabel.setText ("COMMAND", juce::dontSendNotification);
        valueLabel.setText ("VALUE", juce::dontSendNotification);

        for (int command = 0; command <= (int) TrackerCommand::ratchet; ++command)
            commandBox.addItem (trackerCommandName ((TrackerCommand) command), command + 1);

        addAndMakeVisible (commandBox);

        clearButton.setButtonText ("CLEAR");
        clearButton.onClick = [this]
        {
            processor.setEvent (processor.getActivePattern(), selectedLane, selectedStep, { });
            updateInspector();
            refresh();
        };
        addAndMakeVisible (clearButton);

        for (auto* button : { &generateButton, &mutateButton, &fillButton })
            addAndMakeVisible (*button);

        generateButton.setButtonText ("GENERATE");
        mutateButton.setButtonText ("MUTATE");
        fillButton.setButtonText ("FILL");
        generateButton.onClick = [this] { editor.generatePattern(); };
        mutateButton.onClick = [this] { editor.mutatePattern(); };
        fillButton.onClick = [this] { editor.generateFill(); };

        note.onValueChange = [this] { applyInspector(); };
        velocity.onValueChange = [this] { applyInspector(); };
        probability.onValueChange = [this] { applyInspector(); };
        micro.onValueChange = [this] { applyInspector(); };
        commandValue.onValueChange = [this] { applyInspector(); };
        commandBox.onChange = [this] { applyInspector(); };

        updateInspector();
    }

    void refresh()
    {
        const auto active = processor.getActivePattern();

        for (int slot = 0; slot < numPatterns; ++slot)
        {
            auto& button = slotButtons[(size_t) slot];
            button.setToggleState (slot == active, juce::dontSendNotification);
            button.setColour (juce::TextButton::buttonColourId,
                              slot == active ? paletteFor (*this).accent : paletteFor (*this).raised);
            button.setColour (juce::TextButton::textColourOffId,
                              slot == active ? paletteFor (*this).background : paletteFor (*this).text);
        }

        grid.refresh();
        seqPlay.setToggleState (processor.isTransportRunning(), juce::dontSendNotification);
        const auto maximumNote = juce::jmax (0, processor.getSliceCount() - 1);
        updating = true;
        note.setRange (0.0, (double) maximumNote, 1.0);
        updating = false;
        updateInspector();
        repaint();
    }

    void refreshPlayhead()
    {
        grid.refresh();
    }

    void updateInspector()
    {
        if (updating)
            return;

        updating = true;
        const auto event = processor.getEvent (processor.getActivePattern(), selectedLane, selectedStep);
        note.setValue (juce::jmax (0, event.note), juce::dontSendNotification);
        velocity.setValue (juce::jmax (1, event.velocity), juce::dontSendNotification);
        probability.setValue (event.probability, juce::dontSendNotification);
        micro.setValue (event.micro, juce::dontSendNotification);
        commandBox.setSelectedId ((int) event.command + 1, juce::dontSendNotification);
        commandValue.setValue (event.value, juce::dontSendNotification);
        updating = false;
    }

    void paint (juce::Graphics& g) override
    {
        const auto palette = paletteFor (*this);
        drawPanel (g, getLocalBounds().toFloat(), palette.panel.withAlpha (0.55f), palette.grid, 6.0f);

        drawSectionLabel (g, "02 / TRACKER SEQUENCER", "SIX-LANE PATTERN EDITOR",
                          "Row = step, channel = lane. Click to select, double-click to toggle, right-click for commands.",
                          getLocalBounds().toFloat().reduced (16.0f).removeFromTop (50.0f),
                          palette, editor.uiScale);

        // Instrument strip.
        auto strip = getLocalBounds().toFloat().reduced (16.0f);
        strip.removeFromTop (56.0f);
        strip = strip.removeFromTop (juce::roundToInt (86.0f * editor.uiScale));
        drawPanel (g, strip, palette.panel, palette.grid, 6.0f);

        const auto width = strip.getWidth() / (float) numLanes;

        for (int lane = 0; lane < numLanes; ++lane)
        {
            const auto x = strip.getX() + width * (float) lane;
            g.setColour (laneColour (palette, lane).withAlpha (0.8f));
            g.fillRoundedRectangle (x + 6.0f, strip.getY() + 7.0f, 2.5f, strip.getHeight() - 14.0f, 1.25f);
            g.setColour (laneColour (palette, lane).withAlpha (0.08f));
            g.fillRect (juce::Rectangle<float> (x + 10.0f, strip.getY() + 4.0f,
                                                width - 14.0f, strip.getHeight() - 8.0f));
        }

        // Inspector.
        auto inspector = getLocalBounds().toFloat().reduced (16.0f);
        inspector = inspector.removeFromBottom (juce::roundToInt (104.0f * editor.uiScale));
        drawPanel (g, inspector, palette.raised.withAlpha (0.8f), palette.grid, 6.0f);

        g.setColour (palette.muted);
        g.setFont (monoFont (8.0f * editor.uiScale, juce::Font::bold));
        g.drawText ("EVENT  CH" + juce::String (selectedLane + 1).paddedLeft ('0', 2)
                        + " / STEP " + juce::String::toHexString (selectedStep).paddedLeft ('0', 2).toUpperCase(),
                    inspector.reduced (12.0f, 6.0f).removeFromTop (14.0f).toNearestInt(),
                    juce::Justification::centredLeft, false);
    }

    void resized() override
    {
        const auto scale = editor.uiScale;
        auto area = getLocalBounds().reduced (juce::roundToInt (16.0f * scale));
        area.removeFromTop (juce::roundToInt (56.0f * scale));

        auto slotRow = area.removeFromTop (juce::roundToInt (30.0f * scale));
        const auto slotWidth = juce::roundToInt (40.0f * scale);

        seqRewind.setBounds (slotRow.removeFromLeft (juce::roundToInt (58.0f * scale)).reduced (2));
        seqPlay.setBounds (slotRow.removeFromLeft (juce::roundToInt (48.0f * scale)).reduced (2));
        seqStop.setBounds (slotRow.removeFromLeft (juce::roundToInt (48.0f * scale)).reduced (2));
        slotRow.removeFromLeft (juce::roundToInt (8.0f * scale));

        for (int slot = 0; slot < numPatterns; ++slot)
            slotButtons[(size_t) slot].setBounds (slotRow.removeFromLeft (slotWidth).reduced (2));

        slotRow.removeFromLeft (juce::roundToInt (10.0f * scale));
        generateButton.setBounds (slotRow.removeFromLeft (juce::roundToInt (92.0f * scale)).reduced (2));
        mutateButton.setBounds (slotRow.removeFromLeft (juce::roundToInt (84.0f * scale)).reduced (2));
        fillButton.setBounds (slotRow.removeFromLeft (juce::roundToInt (64.0f * scale)).reduced (2));

        area.removeFromTop (juce::roundToInt (4.0f * scale));

        auto strip = area.removeFromTop (juce::roundToInt (86.0f * scale));
        auto laneControls = strip;
        const auto laneWidth = laneControls.getWidth() / numLanes;

        for (int lane = 0; lane < numLanes; ++lane)
        {
            auto column = laneControls.removeFromLeft (laneWidth).reduced (4, 2);
            laneLabels[(size_t) lane].setBounds (column.removeFromTop (juce::roundToInt (14.0f * scale)));

            auto muteArea = column.removeFromRight (juce::roundToInt (22.0f * scale));
            laneMute[(size_t) lane].setBounds (muteArea.reduced (1));

            auto rateArea = column.removeFromTop (juce::roundToInt (18.0f * scale));
            laneRate[(size_t) lane].setBounds (rateArea.removeFromRight (juce::roundToInt (68.0f * scale)).reduced (1));

            auto lengthArea = rateArea;
            laneLength[(size_t) lane].setBounds (lengthArea.reduced (1));

            auto second = column.removeFromTop (juce::roundToInt (18.0f * scale));
            laneLevel[(size_t) lane].setBounds (second.reduced (1));
            lanePan[(size_t) lane].setBounds (column.reduced (1));
        }

        auto inspector = area.removeFromBottom (juce::roundToInt (104.0f * scale));
        auto inspectorInner = inspector.reduced (juce::roundToInt (10.0f * scale), juce::roundToInt (16.0f * scale));
        const auto knobWidth = juce::roundToInt (96.0f * scale);

        juce::Slider* sliders[] { &note, &velocity, &probability, &micro };
        juce::Label* labels[] { &noteLabel, &velocityLabel, &probabilityLabel, &microLabel };

        for (int index = 0; index < 4; ++index)
        {
            auto cell = inspectorInner.removeFromLeft (knobWidth);
            labels[index]->setBounds (cell.removeFromTop (juce::roundToInt (12.0f * scale)));
            sliders[index]->setBounds (cell);
        }

        auto commandArea = inspectorInner.removeFromLeft (juce::roundToInt (150.0f * scale));
        commandLabel.setBounds (commandArea.removeFromTop (juce::roundToInt (12.0f * scale)));
        commandBox.setBounds (commandArea.removeFromTop (juce::roundToInt (24.0f * scale)).reduced (2));

        auto valueArea = inspectorInner.removeFromLeft (juce::roundToInt (100.0f * scale));
        valueLabel.setBounds (valueArea.removeFromTop (juce::roundToInt (12.0f * scale)));
        commandValue.setBounds (valueArea);

        clearButton.setBounds (inspectorInner.removeFromRight (juce::roundToInt (74.0f * scale))
                                  .withSizeKeepingCentre (juce::roundToInt (68.0f * scale),
                                                          juce::roundToInt (28.0f * scale)));

        grid.setBounds (area);
    }

private:
    void applyInspector()
    {
        if (updating)
            return;

        auto event = processor.getEvent (processor.getActivePattern(), selectedLane, selectedStep);
        event.note = (int) note.getValue();
        event.velocity = (int) velocity.getValue();
        event.probability = (int) probability.getValue();
        event.micro = (int) micro.getValue();
        event.command = (TrackerCommand) juce::jmax (0, commandBox.getSelectedId() - 1);
        event.value = (int) commandValue.getValue();

        if (event.velocity <= 0)
            event.velocity = 1;

        processor.setEvent (processor.getActivePattern(), selectedLane, selectedStep, event);
        grid.refresh();
    }

    ACNABreaksAudioProcessorEditor& editor;
    ACNABreaksAudioProcessor& processor;
    TrackerGrid grid;

    std::array<juce::Label, numLanes> laneLabels;
    std::array<juce::Slider, numLanes> laneLength, laneLevel, lanePan;
    std::array<juce::ComboBox, numLanes> laneRate;
    std::array<juce::TextButton, numLanes> laneMute;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, numLanes> laneLengthAttachment,
        laneLevelAttachment, lanePanAttachment;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>, numLanes> laneRateAttachment;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, numLanes> laneMuteAttachment;

    std::array<juce::TextButton, numPatterns> slotButtons;
    juce::TextButton seqRewind { "REWIND" }, seqPlay { "PLAY" }, seqStop { "STOP" };
    juce::TextButton generateButton { "GENERATE" }, mutateButton { "MUTATE" }, fillButton { "FILL" };

    juce::Slider note, velocity, probability, micro, commandValue;
    juce::Label noteLabel, velocityLabel, probabilityLabel, microLabel, commandLabel, valueLabel;
    juce::ComboBox commandBox;
    juce::TextButton clearButton { "CLEAR" };

    int selectedLane = 0;
    int selectedStep = 0;
    bool updating = false;

    inline static const std::array<const char*, numLanes> laneNames {
        "CH01 ORIGINAL", "CH02 CHOPS", "CH03 GHOST", "CH04 AMEN", "CH05 PERC", "CH06 GLITCH"
    };
};

//==============================================================================
class ACNABreaksAudioProcessorEditor::TapePage final : public juce::Component
{
public:
    explicit TapePage (ACNABreaksAudioProcessorEditor& e)
        : editor (e), processor (e.processor)
    {
        static const std::array<const char*, 21> ids {
            "tapeWow", "tapeFlutter", "tapeAmount", "tapeDrive", "tapeBias", "tapeHeadBump", "tapeTone",
            "tapeHiss", "tapeDropout", "tapeGenerations", "delayMix", "delayFeedback", "reverbMix",
            "reverbSize", "reverbDamping", "cutoff", "resonance", "drive", "width", "output", "ceiling"
        };
        static const std::array<const char*, 21> captions {
            "WOW", "FLUTTER", "AMOUNT", "DRIVE", "BIAS", "HEAD BUMP", "TONE",
            "HISS", "DROPOUT", "GENERATIONS", "DELAY", "FEEDBACK", "REVERB",
            "SIZE", "DAMPING", "CUTOFF", "RESONANCE", "DRIVE", "WIDTH", "OUTPUT", "CEILING"
        };
        static const std::array<const char*, 21> suffixes {
            "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", " Hz", "", "", "", " dB", " dB"
        };

        for (int index = 0; index < 21; ++index)
        {
            knobs[(size_t) index] = std::make_unique<juce::Slider>();
            labels[(size_t) index] = std::make_unique<juce::Label>();
            styleKnob (*knobs[(size_t) index]);
            knobs[(size_t) index]->setNumDecimalPlacesToDisplay (index == 15 ? 0 : 0);
            knobs[(size_t) index]->setTextValueSuffix (suffixes[(size_t) index]);
            addAndMakeVisible (*knobs[(size_t) index]);

            if (auto* parameter = processor.parameters.getParameter (ids[(size_t) index]))
            {
                const auto& range = parameter->getNormalisableRange();
                knobs[(size_t) index]->setRange ((double) range.start,
                                                 (double) range.end,
                                                 (double) juce::jmax (0.0001f, range.interval));
            }

            attachments[(size_t) index] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
                processor.parameters, ids[(size_t) index], *knobs[(size_t) index]);

            styleCaption (*labels[(size_t) index], captions[(size_t) index], 8.2f);
            labels[(size_t) index]->setJustificationType (juce::Justification::centred);
            addAndMakeVisible (*labels[(size_t) index]);
        }

        tapeStop.setButtonText ("TAPE STOP");
        tapeStop.onClick = [this]
        {
            processor.triggerTapeStop();
            editor.setStatus ("TAPE STOP ENGAGED");
        };
        addAndMakeVisible (tapeStop);

        printButton.setButtonText ("PRINT TO SAMPLER");
        printButton.onClick = [this] { editor.resampleCurrentPattern(); };
        addAndMakeVisible (printButton);

        barsBox.addItemList ({ "1 BAR", "2 BARS", "4 BARS" }, 1);
        barsBox.setSelectedId (2);
        addAndMakeVisible (barsBox);

        delayDivision.addItemList (delayDivisionNames(), 1);
        addAndMakeVisible (delayDivision);
        delayDivisionAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
            processor.parameters, "delayDivision", delayDivision);

        status.setFont (monoFont (8.0f));
        status.setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (status);
    }

    void refresh()
    {
        const auto stopping = processor.isTapeStopping();
        tapeStop.setButtonText (stopping ? "STOPPING..." : "TAPE STOP");
        status.setText (stopping ? "TRANSPORT RAMP IN PROGRESS"
                                 : "PRINT RENDERS THE CURRENT PATTERN THROUGH THE FULL CHAIN.",
                        juce::dontSendNotification);
    }

    void paint (juce::Graphics& g) override
    {
        const auto palette = paletteFor (*this);
        drawPanel (g, getLocalBounds().toFloat(), palette.panel.withAlpha (0.55f), palette.grid, 6.0f);

        drawSectionLabel (g, "03 / TAPE ENGINE", "ANALOGUE CHARACTER & GENERATION LOSS",
                          "Transport instability, saturation, head bump, dropouts and destructive resampling.",
                          getLocalBounds().toFloat().reduced (16.0f).removeFromTop (50.0f),
                          palette, editor.uiScale);

        static const std::array<const char*, 6> titles {
            "TRANSPORT", "CHARACTER", "DEGRADATION", "RESAMPLE", "SPACE", "MASTER"
        };
        static const std::array<const char*, 6> descriptions {
            "Speed instability, wow and flutter, and a performance tape stop.",
            "Saturation, bias, head bump and tone shaping.",
            "Hiss, dropouts and stacked generation loss.",
            "Print the processed pattern back into the sampler.",
            "Tempo-synced delay and stereo reverb.",
            "Filter, drive, stereo width, output and safety ceiling."
        };

        for (int card = 0; card < 6; ++card)
        {
            const auto bounds = cardArea (card).toFloat();
            drawPanel (g, bounds, palette.panel, palette.grid, 7.0f);
            g.setColour (palette.accent);
            g.fillRoundedRectangle (bounds.getX() + 12.0f, bounds.getY() + 14.0f, 3.0f, 22.0f, 1.5f);
            g.setColour (palette.text);
            g.setFont (labelFont (12.0f * editor.uiScale, juce::Font::bold));
            g.drawText (titles[(size_t) card], bounds.reduced (22.0f, 10.0f).removeFromTop (22.0f).toNearestInt(),
                        juce::Justification::centredLeft, false);
            g.setColour (palette.muted);
            g.setFont (labelFont (8.4f * editor.uiScale));
            g.drawFittedText (descriptions[(size_t) card], bounds.reduced (14.0f, 8.0f)
                                  .removeFromTop (48.0f).withTrimmedTop (26.0f).toNearestInt(),
                              juce::Justification::topLeft, 2);
        }

        // Resample card marker.
        g.setColour (palette.secondary.withAlpha (0.25f));
        g.drawRoundedRectangle (cardArea (3).toFloat().reduced (1.0f), 7.0f, 1.0f);
    }

    void resized() override
    {
        static const std::array<int, 6> cardCounts { 2, 5, 3, 0, 5, 6 };
        static const std::array<int, 21> cardIndex {
            0, 0, 1, 1, 1, 1, 1, 2, 2, 2, 4, 4, 4, 4, 4, 5, 5, 5, 5, 5, 5
        };
        static const std::array<int, 21> slotIndex {
            0, 1, 0, 1, 2, 3, 4, 0, 1, 2, 0, 1, 2, 3, 4, 0, 1, 2, 3, 4, 5
        };

        const auto scale = editor.uiScale;

        for (int index = 0; index < 21; ++index)
        {
            const auto card = cardIndex[(size_t) index];
            const auto slot = slotIndex[(size_t) index];
            const auto count = cardCounts[(size_t) card];
            const auto columns = count <= 5 ? juce::jmax (1, count) : 3;
            const auto bounds = cardArea (card);
            const auto interior = bounds.reduced (juce::roundToInt (12.0f * scale));
            const auto cellWidth = interior.getWidth() / columns;
            const auto cellHeight = juce::roundToInt (76.0f * scale);
            const auto column = slot % columns;
            const auto row = slot / columns;
            auto cell = juce::Rectangle<int> (interior.getX() + column * cellWidth,
                                              interior.getY() + juce::roundToInt (44.0f * scale) + row * (cellHeight + 2),
                                              cellWidth, cellHeight);
            labels[(size_t) index]->setBounds (cell.removeFromTop (juce::roundToInt (12.0f * scale)));
            knobs[(size_t) index]->setBounds (cell);
        }

        auto transport = cardArea (0).reduced (juce::roundToInt (14.0f * scale));
        transport.removeFromTop (juce::roundToInt (130.0f * scale));
        tapeStop.setBounds (transport.removeFromTop (juce::roundToInt (30.0f * scale)));

        auto resample = cardArea (3).reduced (juce::roundToInt (16.0f * scale));
        resample.removeFromTop (juce::roundToInt (64.0f * scale));
        printButton.setBounds (resample.removeFromTop (juce::roundToInt (34.0f * scale)));
        resample.removeFromTop (juce::roundToInt (8.0f * scale));
        barsBox.setBounds (resample.removeFromTop (juce::roundToInt (26.0f * scale)));
        resample.removeFromTop (juce::roundToInt (10.0f * scale));
        status.setBounds (resample.removeFromTop (juce::roundToInt (36.0f * scale)));

        auto space = cardArea (4).reduced (juce::roundToInt (14.0f * scale));
        delayDivision.setBounds (space.getX(), space.getBottom() - juce::roundToInt (26.0f * scale),
                                 juce::roundToInt (150.0f * scale), juce::roundToInt (24.0f * scale));
    }

private:
    juce::Rectangle<int> cardArea (int index) const
    {
        auto area = getLocalBounds().reduced (juce::roundToInt (16.0f * editor.uiScale));
        area.removeFromTop (juce::roundToInt (58.0f * editor.uiScale));
        const auto gap = juce::roundToInt (10.0f * editor.uiScale);
        const auto width = (area.getWidth() - 2 * gap) / 3;
        const auto height = (area.getHeight() - gap) / 2;
        const auto column = index % 3;
        const auto row = index / 3;
        return { area.getX() + column * (width + gap), area.getY() + row * (height + gap), width, height };
    }

    ACNABreaksAudioProcessorEditor& editor;
    ACNABreaksAudioProcessor& processor;

    std::array<std::unique_ptr<juce::Slider>, 21> knobs;
    std::array<std::unique_ptr<juce::Label>, 21> labels;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 21> attachments;
    juce::TextButton tapeStop { "TAPE STOP" }, printButton { "PRINT TO SAMPLER" };
    juce::ComboBox barsBox, delayDivision;
    juce::Label status;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> delayDivisionAttachment;
};

//==============================================================================
class ACNABreaksAudioProcessorEditor::MutatePage final : public juce::Component,
                                                         private juce::ListBoxModel
{
public:
    explicit MutatePage (ACNABreaksAudioProcessorEditor& e)
        : editor (e), processor (e.processor)
    {
        modeBox.addItemList (mutationModeNames(), 1);
        addAndMakeVisible (modeBox);
        modeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
            processor.parameters, "mutationMode", modeBox);

        for (auto* slider : { &amount, &seed })
        {
            styleKnob (*slider);
            addAndMakeVisible (*slider);
        }

        amount.setRange (0.0, 100.0, 0.1);
        seed.setRange (1.0, 999999.0, 1.0);
        seed.setNumDecimalPlacesToDisplay (0);

        for (auto* label : { &amountLabel, &seedLabel, &modeLabel })
        {
            styleCaption (*label, "", 9.0f);
            addAndMakeVisible (*label);
        }

        amountLabel.setText ("INTENSITY", juce::dontSendNotification);
        seedLabel.setText ("SEED", juce::dontSendNotification);
        modeLabel.setText ("MUTATION MODE", juce::dontSendNotification);

        amountAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            processor.parameters, "mutationAmount", amount);
        seedAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            processor.parameters, "mutationSeed", seed);

        static const std::array<const char*, 5> lockNames { "KICK", "SNARE", "PITCH", "SLICES", "GROOVE" };
        static const std::array<const char*, 5> lockIds { "lockKick", "lockSnare", "lockPitch", "lockSlices", "lockGroove" };

        for (int index = 0; index < 5; ++index)
        {
            locks[(size_t) index].setButtonText (lockNames[(size_t) index]);
            locks[(size_t) index].setClickingTogglesState (true);
            addAndMakeVisible (locks[(size_t) index]);
            lockAttachments[(size_t) index] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
                processor.parameters, lockIds[(size_t) index], locks[(size_t) index]);
        }

        for (auto* button : { &generateButton, &mutateButton, &fillButton })
            addAndMakeVisible (*button);

        generateButton.setButtonText ("GENERATE VARIATION");
        mutateButton.setButtonText ("MUTATE");
        fillButton.setButtonText ("GENERATE FILL");
        generateButton.onClick = [this] { editor.generatePattern(); refreshHistory(); };
        mutateButton.onClick = [this] { editor.mutatePattern(); refreshHistory(); };
        fillButton.onClick = [this] { editor.generateFill(); refreshHistory(); };

        historyBox.setModel (this);
        historyBox.setRowHeight (22);
        historyBox.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        historyBox.setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
        historyBox.setColour (juce::ListBox::textColourId, paletteFor (*this).text);
        addAndMakeVisible (historyBox);

        favouriteButton.setButtonText ("FAVOURITE");
        favouriteButton.onClick = [this]
        {
            const auto row = historyBox.getSelectedRow();
            processor.toggleHistoryFavourite (row);
            refreshHistory();
        };
        addAndMakeVisible (favouriteButton);

        recallButton.setButtonText ("RECALL");
        recallButton.onClick = [this]
        {
            const auto row = historyBox.getSelectedRow();
            processor.recallHistory (row);
            editor.refreshAll();
            editor.setStatus ("MUTATION RECALLED");
        };
        addAndMakeVisible (recallButton);

        refreshHistory();
    }

    void refresh()
    {
        modeBox.setSelectedId ((int) processor.parameters.getRawParameterValue ("mutationMode")->load() + 1,
                               juce::dontSendNotification);
        historyBox.updateContent();
        repaint();
    }

    void refreshHistory()
    {
        historyBox.updateContent();

        if (historyBox.getNumSelectedRows() == 0 && processor.getHistoryCount() > 0)
            historyBox.selectRow (0);

        repaint();
    }

    int getNumRows() override
    {
        return processor.getHistoryCount();
    }

    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected) override
    {
        const auto palette = paletteFor (*this);
        const auto entry = processor.getHistoryEntry (row);

        if (selected)
        {
            g.setColour (palette.accent.withAlpha (0.18f));
            g.fillRect (0, 0, width, height);
        }

        g.setColour (entry.favourite ? palette.accent : palette.muted);
        g.setFont (monoFont (7.8f, juce::Font::bold));
        g.drawText (entry.favourite ? "*" : juce::String (row + 1).paddedLeft ('0', 2),
                    4, 0, 22, height, juce::Justification::centredLeft, false);

        g.setColour (palette.text);
        g.setFont (monoFont (8.2f));
        g.drawText (entry.label, 28, 0, width - 86, height, juce::Justification::centredLeft, true);

        g.setColour (palette.muted);
        g.setFont (monoFont (7.4f, juce::Font::bold));
        g.drawText ("P" + juce::String (entry.pattern + 1).paddedLeft ('0', 2),
                    width - 58, 0, 52, height, juce::Justification::centredRight, false);
    }

    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override
    {
        processor.recallHistory (row);
        editor.refreshAll();
        editor.setStatus ("MUTATION RECALLED");
    }

    void listBoxItemClicked (int row, const juce::MouseEvent& event) override
    {
        if (event.mods.isPopupMenu())
        {
            processor.toggleHistoryFavourite (row);
            refreshHistory();
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto palette = paletteFor (*this);
        drawPanel (g, getLocalBounds().toFloat(), palette.panel.withAlpha (0.55f), palette.grid, 6.0f);

        drawSectionLabel (g, "04 / MUTATION LABORATORY", "BREAK DNA RECONSTRUCTION",
                          "Generate and mutate while locking the parts of the groove that must survive.",
                          getLocalBounds().toFloat().reduced (16.0f).removeFromTop (50.0f),
                          palette, editor.uiScale);

        auto dnaPanel = getLocalBounds().toFloat().reduced (16.0f);
        dnaPanel.removeFromTop (56.0f);
        dnaPanel = dnaPanel.removeFromRight (juce::roundToInt (440.0f * editor.uiScale));
        drawPanel (g, dnaPanel, palette.panel, palette.grid, 6.0f);

        auto historyPanel = getLocalBounds().toFloat().reduced (16.0f);
        historyPanel.removeFromTop (56.0f);
        historyPanel.removeFromRight (juce::roundToInt (440.0f * editor.uiScale));
        historyPanel.removeFromRight (juce::roundToInt (12.0f * editor.uiScale));
        historyPanel.removeFromLeft (juce::roundToInt (430.0f * editor.uiScale));
        drawPanel (g, historyPanel, palette.panel, palette.grid, 6.0f);
        g.setColour (palette.muted);
        g.setFont (monoFont (8.2f * editor.uiScale, juce::Font::bold));
        g.drawText ("MUTATION HISTORY  /  DOUBLE-CLICK TO RECALL",
                    historyPanel.reduced (12.0f, 8.0f).removeFromTop (16.0f * editor.uiScale).toNearestInt(),
                    juce::Justification::centredLeft, false);

        auto notes = getLocalBounds().toFloat().reduced (16.0f);
        notes.removeFromTop (56.0f);
        notes = notes.removeFromLeft (402.0f * editor.uiScale);
        notes.removeFromTop (330.0f * editor.uiScale);
        g.setColour (palette.accent);
        g.setFont (monoFont (8.2f * editor.uiScale, juce::Font::bold));
        g.drawText ("MUTATION NOTES", notes.removeFromTop (16.0f * editor.uiScale).toNearestInt(),
                    juce::Justification::centredLeft, false);
        g.setColour (palette.muted);
        g.setFont (labelFont (8.8f * editor.uiScale));
        g.drawFittedText ("CONTROLLED varies velocity, chance and ornaments while keeping the existing shape. STRUCTURAL re-seats slices across the kit. RHYTHMIC leans on rolls, ratchets and gaps. DESTRUCTIVE allows extreme pitch, reverse and filter commands. Locks are evaluated before every edit, so protected kick and snare placements survive.",
                          notes.toNearestInt(), juce::Justification::topLeft, 6);

        const auto sample = processor.getSample();

        if (sample == nullptr)
        {
            g.setColour (palette.muted);
            g.setFont (monoFont (10.0f * editor.uiScale));
            g.drawText ("LOAD A BREAK TO UNLOCK BREAK DNA", dnaPanel.toNearestInt(),
                        juce::Justification::centred, false);
            return;
        }

        auto inner = dnaPanel.reduced (14.0f, 10.0f);
        g.setColour (palette.muted);
        g.setFont (monoFont (8.4f * editor.uiScale, juce::Font::bold));
        g.drawText ("STRUCTURAL PROFILE", inner.removeFromTop (14.0f).toNearestInt(),
                    juce::Justification::centredLeft, false);
        g.setColour (palette.text);
        g.setFont (monoFont (9.4f * editor.uiScale, juce::Font::bold));
        g.drawText (sample->dna.summary(), inner.removeFromTop (17.0f).toNearestInt(),
                    juce::Justification::centredLeft, false);
        g.setColour (palette.muted);
        g.setFont (monoFont (8.4f * editor.uiScale));
        g.drawText ("SIGNATURE  " + sample->dna.signature().substring (0, 48), inner.removeFromTop (14.0f).toNearestInt(),
                    juce::Justification::centredLeft, true);

        const auto maskWidth = (inner.getWidth() - juce::roundToInt (34.0f * editor.uiScale)) / 16.0f;
        const std::array<const char*, 3> rows { "K", "S", "H" };

        for (int row = 0; row < 3; ++row)
        {
            auto line = inner.removeFromTop (13.0f * editor.uiScale);
            g.setColour (laneColour (palette, row));
            g.setFont (monoFont (7.6f * editor.uiScale, juce::Font::bold));
            g.drawText (rows[(size_t) row], line.removeFromLeft (14.0f * editor.uiScale).toNearestInt(),
                        juce::Justification::centredLeft, false);

            for (int step = 0; step < 16; ++step)
            {
                const auto on = row == 0 ? sample->dna.kickMask[(size_t) step]
                                        : (row == 1 ? sample->dna.snareMask[(size_t) step] : sample->dna.hatMask[(size_t) step]);
                const auto cell = juce::Rectangle<float> (line.getX() + maskWidth * (float) step, line.getY(),
                                                          maskWidth - 1.5f, line.getHeight() - 2.0f);
                g.setColour (on ? laneColour (palette, row) : palette.grid.withAlpha (0.4f));
                g.fillRoundedRectangle (cell, 1.5f);
            }
        }

        g.setColour (palette.secondary);
        g.setFont (monoFont (8.0f * editor.uiScale, juce::Font::bold));
        g.drawText ("LOCKED ASPECTS ARE PRESERVED THROUGH THE GENERATOR",
                    inner.removeFromTop (18.0f * editor.uiScale).toNearestInt(),
                    juce::Justification::centredLeft, true);
    }

    void resized() override
    {
        const auto scale = editor.uiScale;
        auto area = getLocalBounds().reduced (juce::roundToInt (16.0f * scale));
        area.removeFromTop (juce::roundToInt (58.0f * scale));

        auto controls = area.removeFromLeft (juce::roundToInt (402.0f * scale));
        controls.removeFromRight (juce::roundToInt (12.0f * scale));

        modeLabel.setBounds (controls.removeFromTop (juce::roundToInt (14.0f * scale)));
        modeBox.setBounds (controls.removeFromTop (juce::roundToInt (26.0f * scale)));
        controls.removeFromTop (juce::roundToInt (8.0f * scale));

        auto knobsRow = controls.removeFromTop (juce::roundToInt (104.0f * scale));
        const auto knobWidth = knobsRow.getWidth() / 2;
        auto amountCell = knobsRow.removeFromLeft (knobWidth);
        amountLabel.setBounds (amountCell.removeFromTop (juce::roundToInt (13.0f * scale)));
        amount.setBounds (amountCell);
        auto seedCell = knobsRow;
        seedLabel.setBounds (seedCell.removeFromTop (juce::roundToInt (13.0f * scale)));
        seed.setBounds (seedCell);

        controls.removeFromTop (juce::roundToInt (4.0f * scale));
        auto lockRow = controls.removeFromTop (juce::roundToInt (28.0f * scale));
        const auto lockWidth = lockRow.getWidth() / 5;

        for (auto& lock : locks)
            lock.setBounds (lockRow.removeFromLeft (lockWidth).reduced (2));

        controls.removeFromTop (juce::roundToInt (10.0f * scale));
        generateButton.setBounds (controls.removeFromTop (juce::roundToInt (32.0f * scale)));
        controls.removeFromTop (juce::roundToInt (6.0f * scale));

        auto actions = controls.removeFromTop (juce::roundToInt (32.0f * scale));
        mutateButton.setBounds (actions.removeFromLeft (actions.getWidth() / 2).reduced (2));
        fillButton.setBounds (actions.reduced (2));

        auto right = area;
        auto dnaPanel = right.removeFromRight (juce::roundToInt (440.0f * scale));
        right.removeFromRight (juce::roundToInt (12.0f * scale));

        auto historyPanel = right;
        auto historyInner = historyPanel.reduced (juce::roundToInt (8.0f * scale));
        historyInner.removeFromTop (juce::roundToInt (20.0f * scale));
        auto buttons = historyInner.removeFromBottom (juce::roundToInt (28.0f * scale));
        recallButton.setBounds (buttons.removeFromLeft (buttons.getWidth() / 2).reduced (2));
        favouriteButton.setBounds (buttons.reduced (2));
        historyBox.setBounds (historyInner);
    }

private:
    ACNABreaksAudioProcessorEditor& editor;
    ACNABreaksAudioProcessor& processor;
    juce::ComboBox modeBox;
    juce::Slider amount, seed;
    juce::Label amountLabel, seedLabel, modeLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> amountAttachment, seedAttachment;
    std::array<juce::TextButton, 5> locks;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, 5> lockAttachments;
    juce::TextButton generateButton { "GENERATE VARIATION" }, mutateButton { "MUTATE" }, fillButton { "GENERATE FILL" };
    juce::ListBox historyBox;
    juce::TextButton favouriteButton { "FAVOURITE" }, recallButton { "RECALL" };
};

//==============================================================================
class ACNABreaksAudioProcessorEditor::PerformPage final : public juce::Component
{
public:
    explicit PerformPage (ACNABreaksAudioProcessorEditor& e)
        : editor (e), processor (e.processor)
    {
        for (int slot = 0; slot < numPatterns; ++slot)
        {
            slotButtons[(size_t) slot].setButtonText (juce::String (slot + 1).paddedLeft ('0', 2));
            slotButtons[(size_t) slot].onClick = [this, slot] { processor.setPatternSlot (slot); refresh(); };
            addAndMakeVisible (slotButtons[(size_t) slot]);

            chainBoxes[(size_t) slot].addItemList ({ "01", "02", "03", "04", "05", "06", "07", "08" }, 1);
            chainBoxes[(size_t) slot].setSelectedId (slot + 1, juce::dontSendNotification);
            chainBoxes[(size_t) slot].onChange = [this, slot]
            {
                processor.setChainSlot (slot, chainBoxes[(size_t) slot].getSelectedId() - 1);
            };
            addAndMakeVisible (chainBoxes[(size_t) slot]);
        }

        chainButton.setButtonText ("CHAIN");
        chainButton.setClickingTogglesState (true);
        chainAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
            processor.parameters, "chainEnabled", chainButton);
        addAndMakeVisible (chainButton);

        static const std::array<const char*, 4> macroIds { "macro1", "macro2", "macro3", "macro4" };
        static const std::array<const char*, 4> macroNames { "TAPE", "DARK", "DRIVE", "SPACE" };

        for (int index = 0; index < 4; ++index)
        {
            macros[(size_t) index].setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            macros[(size_t) index].setTextBoxStyle (juce::Slider::TextBoxBelow, false, 58, 16);
            macros[(size_t) index].setRange (0.0, 100.0, 0.1);
            addAndMakeVisible (macros[(size_t) index]);
            macroLabels[(size_t) index].setText (macroNames[(size_t) index], juce::dontSendNotification);
            macroLabels[(size_t) index].setFont (monoFont (8.2f, juce::Font::bold));
            macroLabels[(size_t) index].setJustificationType (juce::Justification::centred);
            addAndMakeVisible (macroLabels[(size_t) index]);
            macroAttachments[(size_t) index] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
                processor.parameters, macroIds[(size_t) index], macros[(size_t) index]);
        }

        fillSlider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        fillSlider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 58, 16);
        fillSlider.setRange (0.0, 100.0, 0.1);
        addAndMakeVisible (fillSlider);
        fillLabel.setText ("FILL AMOUNT", juce::dontSendNotification);
        fillLabel.setFont (monoFont (8.2f, juce::Font::bold));
        fillLabel.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (fillLabel);
        fillAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            processor.parameters, "fillAmount", fillSlider);

        fillButton.setButtonText ("FILL");
        fillButton.onClick = [this] { editor.generateFill(); };
        addAndMakeVisible (fillButton);

        static const std::array<const char*, 7> exportNames {
            "WAV 4 BARS", "ARRANGEMENT", "MIDI", "DRAG MIDI", "PATTERN", "SLICES", "RESAMPLE"
        };

        for (int index = 0; index < 7; ++index)
        {
            exportButtons[(size_t) index].setButtonText (exportNames[(size_t) index]);
            addAndMakeVisible (exportButtons[(size_t) index]);
        }

        exportButtons[0].onClick = [this] { editor.renderWav (4); };
        exportButtons[1].onClick = [this] { editor.beginFileExport (3, 2); };
        exportButtons[2].onClick = [this] { editor.renderMidi(); };
        exportButtons[3].onClick = [this]
        {
            const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                  .getChildFile ("ACNA_BREAKS_Drag_Pattern.mid");

            if (processor.exportPatternMidi (file, 4))
            {
                juce::StringArray files;
                files.add (file.getFullPathName());
                juce::DragAndDropContainer::performExternalDragDropOfFiles (files, false, this);
                editor.setStatus ("DRAG MIDI READY");
            }
            else
            {
                editor.setStatus ("MIDI DRAG FAILED");
            }
        };
        exportButtons[4].onClick = [this] { editor.savePatternFile(); };
        exportButtons[5].onClick = [this] { editor.renderSlices(); };
        exportButtons[6].onClick = [this] { editor.resampleCurrentPattern(); };

        status.setFont (monoFont (8.2f));
        addAndMakeVisible (status);
    }

    void refresh()
    {
        const auto active = processor.getActivePattern();

        for (int slot = 0; slot < numPatterns; ++slot)
        {
            auto& button = slotButtons[(size_t) slot];
            button.setToggleState (slot == active, juce::dontSendNotification);
            button.setColour (juce::TextButton::buttonColourId,
                              slot == active ? paletteFor (*this).accent : paletteFor (*this).raised);
            button.setColour (juce::TextButton::textColourOffId,
                              slot == active ? paletteFor (*this).background : paletteFor (*this).text);

            chainBoxes[(size_t) slot].setSelectedId (processor.getChainSlot (slot) + 1,
                                                     juce::dontSendNotification);
        }

        status.setText ("ACTIVE PATTERN  " + juce::String (active + 1).paddedLeft ('0', 2)
                            + "   /   " + processor.getTransportStatus()
                            + "   /   " + juce::String (processor.getActiveVoiceCount()) + " VOICES",
                        juce::dontSendNotification);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto palette = paletteFor (*this);
        drawPanel (g, getLocalBounds().toFloat(), palette.panel.withAlpha (0.55f), palette.grid, 6.0f);

        drawSectionLabel (g, "05 / PERFORMANCE & EXPORT", "ARRANGEMENT STATION",
                          "Eight patterns, chain playback, performance macros and the export desk.",
                          getLocalBounds().toFloat().reduced (16.0f).removeFromTop (50.0f),
                          palette, editor.uiScale);

        auto patternCard = getLocalBounds().toFloat().reduced (16.0f);
        patternCard.removeFromTop (58.0f);
        patternCard = patternCard.removeFromTop (juce::roundToInt (108.0f * editor.uiScale));
        drawPanel (g, patternCard, palette.panel, palette.grid, 6.0f);

        auto macroCard = getLocalBounds().toFloat().reduced (16.0f);
        macroCard.removeFromTop (58.0f + juce::roundToInt (118.0f * editor.uiScale));
        macroCard = macroCard.removeFromTop (juce::roundToInt (178.0f * editor.uiScale));
        drawPanel (g, macroCard, palette.panel, palette.grid, 6.0f);

        auto exportCard = getLocalBounds().toFloat().reduced (16.0f);
        exportCard.removeFromTop (58.0f + juce::roundToInt (306.0f * editor.uiScale));
        drawPanel (g, exportCard, palette.panel, palette.grid, 6.0f);

        g.setColour (palette.muted);
        g.setFont (monoFont (8.2f * editor.uiScale, juce::Font::bold));
        g.drawText ("PATTERN BANK", patternCard.reduced (14.0f, 8.0f).removeFromTop (12.0f).toNearestInt(),
                    juce::Justification::centredLeft, false);
        g.drawText ("PERFORMANCE MACROS", macroCard.reduced (14.0f, 8.0f).removeFromTop (12.0f).toNearestInt(),
                    juce::Justification::centredLeft, false);
        g.drawText ("EXPORT STATION", exportCard.reduced (14.0f, 8.0f).removeFromTop (12.0f).toNearestInt(),
                    juce::Justification::centredLeft, false);

        g.setColour (palette.muted.withAlpha (0.8f));
        g.setFont (monoFont (7.6f * editor.uiScale));
        g.drawFittedText ("Audio export renders through the complete chain. MIDI preserves note and pattern timing. The proprietary pattern file preserves the full instrument state.",
                          exportCard.reduced (14.0f, 10.0f).removeFromBottom (30.0f).toNearestInt(),
                          juce::Justification::topLeft, 2);
    }

    void resized() override
    {
        const auto scale = editor.uiScale;
        auto area = getLocalBounds().reduced (juce::roundToInt (16.0f * scale));
        area.removeFromTop (juce::roundToInt (58.0f * scale));

        auto patternCard = area.removeFromTop (juce::roundToInt (108.0f * scale));
        patternCard.removeFromTop (juce::roundToInt (18.0f * scale));
        auto slotsRow = patternCard.removeFromTop (juce::roundToInt (34.0f * scale));
        const auto slotWidth = juce::roundToInt (48.0f * scale);
        slotsRow.removeFromLeft (juce::roundToInt (4.0f * scale));

        for (int slot = 0; slot < numPatterns; ++slot)
            slotButtons[(size_t) slot].setBounds (slotsRow.removeFromLeft (slotWidth).reduced (2));

        auto chainRow = patternCard.removeFromTop (juce::roundToInt (28.0f * scale));
        chainButton.setBounds (chainRow.removeFromLeft (juce::roundToInt (64.0f * scale)).reduced (2));
        chainRow.removeFromLeft (juce::roundToInt (8.0f * scale));

        for (int slot = 0; slot < numPatterns; ++slot)
            chainBoxes[(size_t) slot].setBounds (chainRow.removeFromLeft (juce::roundToInt (68.0f * scale)).reduced (2));

        area.removeFromTop (juce::roundToInt (10.0f * scale));

        auto macroCard = area.removeFromTop (juce::roundToInt (178.0f * scale));
        macroCard.removeFromTop (juce::roundToInt (30.0f * scale));
        const auto macroWidth = juce::roundToInt (86.0f * scale);
        const auto macroHeight = juce::roundToInt (100.0f * scale);

        for (int index = 0; index < 4; ++index)
        {
            auto cell = macroCard.removeFromLeft (macroWidth);
            macroLabels[(size_t) index].setBounds (cell.removeFromTop (juce::roundToInt (13.0f * scale)));
            macros[(size_t) index].setBounds (cell.removeFromTop (macroHeight));
            cell.removeFromTop (juce::roundToInt (6.0f * scale));
        }

        auto fillCell = macroCard.removeFromLeft (macroWidth);
        fillLabel.setBounds (fillCell.removeFromTop (juce::roundToInt (13.0f * scale)));
        fillSlider.setBounds (fillCell.removeFromTop (macroHeight));
        fillButton.setBounds (fillCell.removeFromTop (juce::roundToInt (26.0f * scale)).reduced (4, 0));

        area.removeFromTop (juce::roundToInt (10.0f * scale));

        auto exportCard = area;
        exportCard.removeFromTop (juce::roundToInt (18.0f * scale));
        auto buttons = exportCard.removeFromTop (juce::roundToInt (38.0f * scale));
        const auto buttonWidth = buttons.getWidth() / 7;

        for (auto& button : exportButtons)
            button.setBounds (buttons.removeFromLeft (buttonWidth).reduced (3));

        status.setBounds (exportCard.removeFromTop (juce::roundToInt (22.0f * scale)));
    }

private:
    ACNABreaksAudioProcessorEditor& editor;
    ACNABreaksAudioProcessor& processor;
    std::array<juce::TextButton, numPatterns> slotButtons;
    std::array<juce::ComboBox, numPatterns> chainBoxes;
    juce::TextButton chainButton { "CHAIN" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> chainAttachment;
    std::array<juce::Slider, 4> macros;
    std::array<juce::Label, 4> macroLabels;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 4> macroAttachments;
    juce::Slider fillSlider;
    juce::Label fillLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> fillAttachment;
    juce::TextButton fillButton { "FILL" };
    std::array<juce::TextButton, 7> exportButtons;
    juce::Label status;
};

//==============================================================================
class ACNABreaksAudioProcessorEditor::FxPage final : public juce::Component
{
public:
    explicit FxPage (ACNABreaksAudioProcessorEditor& e)
        : editor (e), processor (e.processor)
    {
        modeBox.addItemList (performanceFxModeNames(), 1);
        divisionBox.addItemList (performanceFxDivisionNames(), 1);
        addAndMakeVisible (modeBox);
        addAndMakeVisible (divisionBox);

        modeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
            processor.parameters, "fxMode", modeBox);
        divisionAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
            processor.parameters, "fxDivision", divisionBox);

        static const std::array<const char*, 6> ids {
            "fxRepeats", "fxMix", "fxFeedback", "fxTone", "fxRate", "fxGate"
        };
        static const std::array<const char*, 6> captions {
            "REPEATS", "MIX", "FEEDBACK", "TONE", "RING RATE", "GATE"
        };

        for (int index = 0; index < 6; ++index)
        {
            knobs[(size_t) index] = std::make_unique<juce::Slider>();
            labels[(size_t) index] = std::make_unique<juce::Label>();
            styleKnob (*knobs[(size_t) index]);
            knobs[(size_t) index]->setNumDecimalPlacesToDisplay (index == 0 ? 0 : 0);
            addAndMakeVisible (*knobs[(size_t) index]);

            if (auto* parameter = processor.parameters.getParameter (ids[(size_t) index]))
            {
                const auto& range = parameter->getNormalisableRange();
                knobs[(size_t) index]->setRange ((double) range.start, (double) range.end,
                                                 (double) juce::jmax (0.0001f, range.interval));
            }

            if (index == 0)
                knobs[(size_t) index]->setTextValueSuffix (" x");

            attachments[(size_t) index] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
                processor.parameters, ids[(size_t) index], *knobs[(size_t) index]);

            styleCaption (*labels[(size_t) index], captions[(size_t) index], 8.4f);
            labels[(size_t) index]->setJustificationType (juce::Justification::centred);
            addAndMakeVisible (*labels[(size_t) index]);
        }

        modeLabel.setText ("MODE", juce::dontSendNotification);
        divisionLabel.setText ("DIVISION", juce::dontSendNotification);
        bypassButton.setButtonText ("A/B BYPASS");
        bypassButton.setClickingTogglesState (true);
        bypassButton.onClick = [this]
        {
            processor.setProcessingBypassed (bypassButton.getToggleState());
            editor.setStatus (bypassButton.getToggleState() ? "A/B  /  PROCESSING BYPASSED" : "A/B  /  PROCESSING ACTIVE");
            refresh();
        };

        for (auto* label : { &modeLabel, &divisionLabel })
        {
            styleCaption (*label, label == &modeLabel ? "MODE" : "DIVISION", 8.4f);
            addAndMakeVisible (*label);
        }

        addAndMakeVisible (bypassButton);
        status.setFont (monoFont (8.2f));
        addAndMakeVisible (status);

        static const std::array<const char*, 4> spectralIds {
            "spectralFreeze", "spectralSmear", "spectralShift", "spectralMix"
        };
        static const std::array<const char*, 4> spectralNames {
            "FREEZE", "SMEAR", "SHIFT", "MIX"
        };

        for (int index = 0; index < 4; ++index)
        {
            spectralKnobs[(size_t) index] = std::make_unique<juce::Slider>();
            spectralLabels[(size_t) index] = std::make_unique<juce::Label>();
            styleKnob (*spectralKnobs[(size_t) index]);
            addAndMakeVisible (*spectralKnobs[(size_t) index]);

            if (auto* parameter = processor.parameters.getParameter (spectralIds[(size_t) index]))
            {
                const auto& range = parameter->getNormalisableRange();
                spectralKnobs[(size_t) index]->setRange ((double) range.start, (double) range.end,
                                                         (double) juce::jmax (0.0001f, range.interval));
            }

            if (index == 2)
                spectralKnobs[(size_t) index]->setTextValueSuffix (" Hz");

            spectralAttachments[(size_t) index] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
                processor.parameters, spectralIds[(size_t) index], *spectralKnobs[(size_t) index]);

            styleCaption (*spectralLabels[(size_t) index], spectralNames[(size_t) index], 8.4f);
            spectralLabels[(size_t) index]->setJustificationType (juce::Justification::centred);
            addAndMakeVisible (*spectralLabels[(size_t) index]);
        }

        refresh();
    }

    void refresh()
    {
        bypassButton.setToggleState (processor.isProcessingBypassed(), juce::dontSendNotification);
        status.setText (processor.isProcessingBypassed()
                            ? "A/B MONITOR  /  DRY SAMPLER PATH  /  CEILING ACTIVE"
                            : "A/B MONITOR  /  FULL PROCESSING CHAIN  /  " + processor.getTransportStatus(),
                        juce::dontSendNotification);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto palette = paletteFor (*this);
        drawPanel (g, getLocalBounds().toFloat(), palette.panel.withAlpha (0.55f), palette.grid, 6.0f);
        drawSectionLabel (g, "06 / PERFORMANCE FX", "GLITCH, REPEAT & SPECTRAL",
                          "Tempo-locked destruction, spectral processing and a dry/processed monitor.",
                          getLocalBounds().toFloat().reduced (16.0f).removeFromTop (50.0f),
                          palette, editor.uiScale);

        drawPanel (g, leftCard, palette.panel, palette.grid, 6.0f);
        drawPanel (g, monitorCard, palette.panel, palette.grid, 6.0f);

        g.setColour (palette.accent);
        g.fillRoundedRectangle (leftCard.getX() + 12.0f, leftCard.getY() + 14.0f, 3.0f, 22.0f, 1.5f);
        g.setColour (palette.text);
        g.setFont (labelFont (12.0f * editor.uiScale, juce::Font::bold));
        g.drawText ("PERFORMANCE FX", leftCard.reduced (22.0f, 10.0f).removeFromTop (22.0f).toNearestInt(),
                    juce::Justification::centredLeft, false);

        g.setColour (palette.accent);
        g.fillRoundedRectangle (monitorCard.getX() + 12.0f, monitorCard.getY() + 14.0f, 3.0f, 22.0f, 1.5f);
        g.setColour (palette.text);
        g.setFont (labelFont (12.0f * editor.uiScale, juce::Font::bold));
        g.drawText ("SIGNAL MONITOR", monitorCard.reduced (22.0f, 10.0f).removeFromTop (22.0f).toNearestInt(),
                    juce::Justification::centredLeft, false);

        // Mode description.
        const auto mode = (int) processor.parameters.getRawParameterValue ("fxMode")->load();
        static const std::array<const char*, 9> descriptions {
            "The performance stage is bypassed. The sampler, tape, delay and master chain still run.",
            "Captures the last division and repeats it with feedback decay. The classic jungle beat repeat.",
            "A shorter capture repeated rapidly for stuttered rolls and fills.",
            "Continuously loops the last division. Change the division live to resize the loop.",
            "Tempo-locked amplitude gate with variable duty cycle and smoothing.",
            "Ring modulation at the RING RATE control for metallic percussion and sidebands.",
            "Resonant comb filter tuned by the division, with feedback and tone.",
            "Captures one second and replays it at half speed for a pitched-down tape feel.",
            "Captures one second and replays it at double speed for a pitched-up stutter."
        };

        auto description = juce::Rectangle<float> (monitorCard.getX() + 14.0f,
                                                   monitorCard.getY() + 38.0f,
                                                   monitorCard.getWidth() - 28.0f,
                                                   54.0f);
        g.setColour (palette.muted);
        g.setFont (labelFont (9.0f * editor.uiScale));
        g.drawFittedText (descriptions[(size_t) juce::jlimit (0, 8, mode)], description.toNearestInt(),
                          juce::Justification::topLeft, 3);

        // Output meter.
        const auto level = juce::jlimit (0.0f, 1.0f, processor.getOutputLevel());
        const auto db = juce::Decibels::gainToDecibels (level, -60.0f);
        auto meter = juce::Rectangle<float> (monitorCard.getX() + 14.0f,
                                             monitorCard.getY() + 104.0f,
                                             monitorCard.getWidth() - 28.0f,
                                             14.0f);
        g.setColour (palette.raised);
        g.fillRoundedRectangle (meter, 3.0f);
        auto filled = meter.withWidth (meter.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f));
        g.setColour (level > 0.9f ? juce::Colour (0xffff5b3d) : palette.secondary);
        g.fillRoundedRectangle (filled, 3.0f);
        g.setColour (palette.muted);
        g.setFont (monoFont (7.4f * editor.uiScale, juce::Font::bold));
        g.drawText ("OUTPUT  " + juce::String (db, 1) + " dB",
                    meter.withY (meter.getBottom() + 3.0f).toNearestInt(),
                    juce::Justification::centredLeft, false);

        g.setColour (palette.accent);
        g.setFont (monoFont (8.0f * editor.uiScale, juce::Font::bold));
        g.drawText ("SPECTRAL STAGE  /  STFT 512  /  11.6 ms PDC",
                    juce::Rectangle<float> (monitorCard.getX() + 14.0f,
                                            monitorCard.getY() + 143.0f * editor.uiScale,
                                            monitorCard.getWidth() - 28.0f, 14.0f).toNearestInt(),
                    juce::Justification::centredLeft, false);

        auto flow = juce::Rectangle<float> (monitorCard.getX() + 14.0f,
                                            monitorCard.getBottom() - 112.0f * editor.uiScale,
                                            monitorCard.getWidth() - 28.0f,
                                            86.0f * editor.uiScale);
        g.setColour (palette.muted);
        g.setFont (monoFont (7.8f * editor.uiScale));
        g.drawFittedText ("SIGNAL FLOW\nSAMPLER -> FILTER -> DRIVE -> TAPE -> PERFORMANCE FX -> DELAY -> REVERB -> WIDTH -> CEILING\n\nA/B BYPASS compares the dry sampler path with the complete processed chain.",
                          flow.toNearestInt(), juce::Justification::topLeft, 8);

        // Division map inside the left card.
        auto map = juce::Rectangle<float> (leftCard.getX() + 14.0f,
                                           leftCard.getBottom() - 96.0f,
                                           leftCard.getWidth() - 28.0f,
                                           78.0f);
        g.setColour (palette.muted);
        g.setFont (monoFont (8.0f * editor.uiScale, juce::Font::bold));
        const auto division = (int) processor.parameters.getRawParameterValue ("fxDivision")->load();
        const auto repeats = (int) processor.parameters.getRawParameterValue ("fxRepeats")->load();
        g.drawText ("DIVISION MAP  /  " + performanceFxDivisionNames()[juce::jlimit (0, 4, division)]
                        + "  x " + juce::String (repeats),
                    map.removeFromTop (14.0f * editor.uiScale).toNearestInt(),
                    juce::Justification::centredLeft, false);

        const auto cellWidth = map.getWidth() / 8.0f;

        for (int index = 0; index < 8; ++index)
        {
            auto cell = juce::Rectangle<float> (map.getX() + cellWidth * (float) index,
                                                 map.getY() + 4.0f,
                                                 cellWidth - 3.0f, 24.0f * editor.uiScale);
            const auto active = index < juce::jlimit (1, 8, repeats);
            g.setColour (active ? palette.accent.withAlpha (0.8f) : palette.grid.withAlpha (0.5f));
            g.fillRoundedRectangle (cell, 3.0f);
            g.setColour (active ? palette.background : palette.muted);
            g.setFont (monoFont (7.6f * editor.uiScale, juce::Font::bold));
            g.drawText (juce::String (index + 1), cell.toNearestInt(), juce::Justification::centred, false);
        }
    }

    void resized() override
    {
        const auto scale = editor.uiScale;
        auto area = getLocalBounds().reduced (juce::roundToInt (16.0f * scale));
        area.removeFromTop (juce::roundToInt (58.0f * scale));

        leftCard = area.removeFromLeft (juce::roundToInt ((float) area.getWidth() * 0.62f)).toFloat();
        area.removeFromLeft (juce::roundToInt (10.0f * scale));
        monitorCard = area.toFloat();

        auto controls = leftCard.toNearestInt().reduced (juce::roundToInt (14.0f * scale));
        controls.removeFromTop (juce::roundToInt (30.0f * scale));

        auto headerRow = controls.removeFromTop (juce::roundToInt (44.0f * scale));
        modeLabel.setBounds (headerRow.removeFromLeft (juce::roundToInt (170.0f * scale)).removeFromTop (juce::roundToInt (13.0f * scale)));
        headerRow.removeFromLeft (juce::roundToInt (8.0f * scale));
        divisionLabel.setBounds (headerRow.removeFromLeft (juce::roundToInt (86.0f * scale)).removeFromTop (juce::roundToInt (13.0f * scale)));

        auto comboRow = leftCard.toNearestInt().reduced (juce::roundToInt (14.0f * scale));
        comboRow.removeFromTop (juce::roundToInt (43.0f * scale));
        auto combos = comboRow.removeFromTop (juce::roundToInt (26.0f * scale));
        modeBox.setBounds (combos.removeFromLeft (juce::roundToInt (170.0f * scale)));
        combos.removeFromLeft (juce::roundToInt (8.0f * scale));
        divisionBox.setBounds (combos.removeFromLeft (juce::roundToInt (86.0f * scale)));
        combos.removeFromLeft (juce::roundToInt (10.0f * scale));
        bypassButton.setBounds (combos.removeFromLeft (juce::roundToInt (104.0f * scale)).withHeight (juce::roundToInt (24.0f * scale)));

        controls.removeFromTop (juce::roundToInt (18.0f * scale));

        const auto knobWidth = controls.getWidth() / 3;
        const auto knobHeight = juce::roundToInt (96.0f * scale);

        for (int index = 0; index < 6; ++index)
        {
            const auto column = index % 3;
            const auto row = index / 3;
            auto cell = juce::Rectangle<int> (controls.getX() + column * knobWidth,
                                              controls.getY() + row * (knobHeight + juce::roundToInt (10.0f * scale)),
                                              knobWidth, knobHeight);
            labels[(size_t) index]->setBounds (cell.removeFromTop (juce::roundToInt (13.0f * scale)));
            knobs[(size_t) index]->setBounds (cell);
        }

        status.setBounds (monitorCard.getX() + juce::roundToInt (14.0f * scale),
                          monitorCard.getBottom() - juce::roundToInt (24.0f * scale),
                          monitorCard.getWidth() - juce::roundToInt (28.0f * scale),
                          juce::roundToInt (16.0f * scale));

        auto spectralArea = juce::Rectangle<int> (monitorCard.getX() + juce::roundToInt (14.0f * scale),
                                                   monitorCard.getY() + juce::roundToInt (162.0f * scale),
                                                   monitorCard.getWidth() - juce::roundToInt (28.0f * scale),
                                                   juce::roundToInt (94.0f * scale));
        const auto spectralWidth = spectralArea.getWidth() / 4;

        for (int index = 0; index < 4; ++index)
        {
            auto cell = spectralArea.removeFromLeft (spectralWidth);
            spectralLabels[(size_t) index]->setBounds (cell.removeFromTop (juce::roundToInt (13.0f * scale)));
            spectralKnobs[(size_t) index]->setBounds (cell);
        }
    }

private:
    ACNABreaksAudioProcessorEditor& editor;
    ACNABreaksAudioProcessor& processor;
    juce::ComboBox modeBox, divisionBox;
    juce::Label modeLabel, divisionLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modeAttachment, divisionAttachment;
    std::array<std::unique_ptr<juce::Slider>, 6> knobs;
    std::array<std::unique_ptr<juce::Label>, 6> labels;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 6> attachments;
    std::array<std::unique_ptr<juce::Slider>, 4> spectralKnobs;
    std::array<std::unique_ptr<juce::Label>, 4> spectralLabels;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 4> spectralAttachments;
    juce::TextButton bypassButton { "A/B BYPASS" };
    juce::Label status;
    juce::Rectangle<float> leftCard, monitorCard;
};

//==============================================================================
class ACNABreaksAudioProcessorEditor::SongPage final : public juce::Component
{
public:
    explicit SongPage (ACNABreaksAudioProcessorEditor& e)
        : editor (e), processor (e.processor)
    {
        songModeButton.setButtonText ("SONG MODE");
        songModeButton.setClickingTogglesState (true);
        songModeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
            processor.parameters, "songMode", songModeButton);
        addAndMakeVisible (songModeButton);

        lengthBox.addItemList ({ "4", "8", "12", "16" }, 1);
        lengthBox.setSelectedId (2, juce::dontSendNotification);
        lengthBox.onChange = [this]
        {
            static constexpr std::array<int, 4> lengths { 4, 8, 12, 16 };
            const auto index = juce::jlimit (0, 3, lengthBox.getSelectedId() - 1);
            processor.getSongModel().setLength (lengths[(size_t) index]);
            processor.rewindTransport();
            refresh();
        };
        addAndMakeVisible (lengthBox);

        autoArrangeButton.setButtonText ("AUTO ARRANGE");
        autoArrangeButton.onClick = [this]
        {
            processor.autoArrangeSong();
            editor.setStatus ("SONG  /  AUTO ARRANGEMENT BUILT");
            refresh();
        };
        addAndMakeVisible (autoArrangeButton);

        clearSongButton.setButtonText ("CLEAR");
        clearSongButton.onClick = [this]
        {
            processor.getSongModel().clear();
            refresh();
        };
        addAndMakeVisible (clearSongButton);

        renderSongButton.setButtonText ("RENDER SONG");
        renderSongButton.onClick = [this] { editor.beginFileExport (6, 1); };
        addAndMakeVisible (renderSongButton);

        for (int index = 0; index < SongModel::maxSections; ++index)
        {
            auto& pattern = sectionPatterns[(size_t) index];
            pattern.addItemList ({ "01", "02", "03", "04", "05", "06", "07", "08" }, 1);
            pattern.setSelectedId (1, juce::dontSendNotification);
            pattern.onChange = [this, index]
            {
                if (updating)
                    return;

                selectedSection = index;
                processor.getSongModel().setSectionPattern (index, sectionPatterns[(size_t) index].getSelectedId() - 1);
                refresh();
            };
            addAndMakeVisible (pattern);

            auto& bars = sectionBars[(size_t) index];
            bars.addItemList ({ "1", "2", "4", "8" }, 1);
            bars.setSelectedId (2, juce::dontSendNotification);
            bars.onChange = [this, index]
            {
                if (updating)
                    return;

                static constexpr std::array<int, 4> values { 1, 2, 4, 8 };
                selectedSection = index;
                const auto selection = juce::jlimit (0, 3, sectionBars[(size_t) index].getSelectedId() - 1);
                processor.getSongModel().setSectionBars (index, values[(size_t) selection]);
                refresh();
            };
            addAndMakeVisible (bars);
        }

        // Selected-section editor: break and bass behaviour for the arrangement.
        styleCaption (sectionEditorLabel, "SECTION 01", 8.2f);
        addAndMakeVisible (sectionEditorLabel);

        sectionEditorLabel.setTooltip ("Select a section by clicking its column, then edit its break and bass behaviour.");
        styleCaption (transposeLabel, "TRANS", 7.8f);
        addAndMakeVisible (transposeLabel);

        sectionBassBox.addItem ("BASS FOLLOW", 1);

        for (int pattern = 0; pattern < 8; ++pattern)
            sectionBassBox.addItem ("BASS " + bassPatternNames()[pattern], pattern + 2);

        sectionBassBox.onChange = [this]
        {
            if (updating)
                return;

            processor.getSongModel().setSectionBassPattern (selectedSection,
                                                            sectionBassBox.getSelectedId() - 2);
            repaint();
        };
        sectionBassBox.setTooltip ("Bass pattern for the selected section. FOLLOW uses the global pattern.");
        addAndMakeVisible (sectionBassBox);

        static const std::array<const char*, 7> transposeNames { "-12", "-7", "-5", "0", "+5", "+7", "+12" };
        juce::StringArray transposeItems;

        for (auto* name : transposeNames)
            transposeItems.add (name);

        sectionTransposeBox.addItemList (transposeItems, 1);
        sectionTransposeBox.onChange = [this]
        {
            if (updating)
                return;

            static constexpr std::array<int, 7> transposeValues { -12, -7, -5, 0, 5, 7, 12 };
            const auto index = juce::jlimit (0, 6, sectionTransposeBox.getSelectedId() - 1);
            processor.getSongModel().setSectionBassTranspose (selectedSection, transposeValues[(size_t) index]);
            repaint();
        };
        sectionTransposeBox.setTooltip ("Bass transpose for the selected section, in semitones.");
        addAndMakeVisible (sectionTransposeBox);

        sectionBreakButton.setClickingTogglesState (true);
        sectionBreakButton.setTooltip ("Mute the break scheduler for the selected song section.");
        sectionBreakButton.onClick = [this]
        {
            if (updating)
                return;

            processor.getSongModel().setSectionBreakOn (selectedSection, sectionBreakButton.getToggleState());
            repaint();
        };
        addAndMakeVisible (sectionBreakButton);

        sectionBassOnButton.setClickingTogglesState (true);
        sectionBassOnButton.setTooltip ("Mute the sub bass for the selected song section.");
        sectionBassOnButton.onClick = [this]
        {
            if (updating)
                return;

            processor.getSongModel().setSectionBassOn (selectedSection, sectionBassOnButton.getToggleState());
            repaint();
        };
        addAndMakeVisible (sectionBassOnButton);

        // ------------------------------------------------------------------
        // Slice workbench
        // ------------------------------------------------------------------
        static const std::array<const char*, 8> chainNames {
            "< MOVE", "MOVE >", "DUPLICATE", "DELETE", "SHUFFLE", "REVERSE", "RESET", "RENDER CHAIN"
        };

        for (int index = 0; index < 8; ++index)
        {
            chainButtons[(size_t) index].setButtonText (chainNames[(size_t) index]);
            addAndMakeVisible (chainButtons[(size_t) index]);
        }

        chainButtons[0].onClick = [this]
        {
            if (chainCursor > 0)
            {
                processor.moveSliceChainEntry (chainCursor, chainCursor - 1);
                --chainCursor;
                refresh();
            }
        };
        chainButtons[1].onClick = [this]
        {
            if (chainCursor + 1 < processor.getSliceChainLength())
            {
                processor.moveSliceChainEntry (chainCursor, chainCursor + 1);
                ++chainCursor;
                refresh();
            }
        };
        chainButtons[2].onClick = [this]
        {
            processor.duplicateSliceChainEntry (chainCursor);
            ++chainCursor;
            refresh();
        };
        chainButtons[3].onClick = [this]
        {
            processor.removeSliceChainEntry (chainCursor);
            refresh();
        };
        chainButtons[4].onClick = [this] { processor.shuffleSliceChain(); refresh(); };
        chainButtons[5].onClick = [this] { processor.reverseSliceChain(); refresh(); };
        chainButtons[6].onClick = [this] { processor.resetSliceChain(); chainCursor = 0; refresh(); };
        chainButtons[7].onClick = [this]
        {
            if (processor.renderSliceChain())
            {
                chainCursor = 0;
                editor.selectedSlice = 0;
                editor.waveform.setSelectedSlice (0);
                editor.refreshAll();
                refresh();
                editor.setStatus ("SLICE CHAIN  /  RENDERED TO NEW BREAK");
            }
            else
            {
                editor.setStatus ("SLICE CHAIN  /  NOTHING TO RENDER");
            }
        };

        chainSummary.setFont (monoFont (8.4f));
        chainSummary.setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (chainSummary);
        chainSelected.setFont (monoFont (8.0f));
        chainSelected.setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (chainSelected);

        static const std::array<const char*, 4> sliceOpNames { "REVERSE", "HALF", "DOUBLE", "MUTE" };

        for (int index = 0; index < 4; ++index)
        {
            sliceOpButtons[(size_t) index].setButtonText (sliceOpNames[(size_t) index]);
            addAndMakeVisible (sliceOpButtons[(size_t) index]);
        }

        sliceOpButtons[0].onClick = [this] { applySliceOp (0); };
        sliceOpButtons[1].onClick = [this] { applySliceOp (1); };
        sliceOpButtons[2].onClick = [this] { applySliceOp (2); };
        sliceOpButtons[3].onClick = [this] { applySliceOp (3); };

        // ------------------------------------------------------------------
        // Vintage sampler model
        // ------------------------------------------------------------------
        modelBox.addItemList (vintageModelNames(), 1);
        modelBox.setSelectedId (1, juce::dontSendNotification);
        modelBoxAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
            processor.parameters, "samplerModel", modelBox);
        modelBox.onChange = [this] { refresh(); };
        addAndMakeVisible (modelBox);

        styleKnob (vintageKnob);
        vintageKnob.setRange (0.0, 100.0, 1.0);
        vintageKnob.setNumDecimalPlacesToDisplay (0);
        addAndMakeVisible (vintageKnob);
        vintageAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            processor.parameters, "vintageAmount", vintageKnob);
        styleCaption (vintageLabel, "CHARACTER", 8.2f);
        vintageLabel.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (vintageLabel);

        printModelButton.setButtonText ("PRINT TO BREAK");
        printModelButton.onClick = [this]
        {
            if (processor.printVintageModelToSample())
            {
                editor.selectedSlice = 0;
                editor.waveform.setSelectedSlice (0);
                editor.refreshAll();
                refresh();
                editor.setStatus ("MODEL  /  PRINTED INTO NEW BREAK");
            }
            else
            {
                editor.setStatus ("MODEL  /  SELECT A MODEL AND RAISE CHARACTER");
            }
        };
        addAndMakeVisible (printModelButton);

        modelNote.setFont (monoFont (7.8f));
        modelNote.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (modelNote);

        // ------------------------------------------------------------------
        // Sub bass
        // ------------------------------------------------------------------
        bassEnable.setButtonText ("SUB BASS");
        bassEnable.setClickingTogglesState (true);
        bassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
            processor.parameters, "bassEnabled", bassEnable);
        addAndMakeVisible (bassEnable);

        for (int note = 21; note <= 48; ++note)
            bassRootBox.addItem (juce::MidiMessage::getMidiNoteName (note, true, true, 4), note - 20);

        bassRootBox.onChange = [this]
        {
            if (updating)
                return;

            setParameter ("bassRoot", (float) (bassRootBox.getSelectedId() + 20));
        };
        addAndMakeVisible (bassRootBox);

        bassWaveBox.addItemList (bassWaveNames(), 1);
        bassWaveBox.onChange = [this]
        {
            if (! updating)
                setParameter ("bassWave", (float) (bassWaveBox.getSelectedId() - 1));
        };
        addAndMakeVisible (bassWaveBox);

        bassPatternBox.addItemList (bassPatternNames(), 1);
        bassPatternBox.onChange = [this]
        {
            if (! updating)
                setParameter ("bassPattern", (float) (bassPatternBox.getSelectedId() - 1));
        };
        addAndMakeVisible (bassPatternBox);

        styleCaption (rootLabel, "ROOT", 7.8f);
        styleCaption (waveLabel, "WAVE", 7.8f);
        styleCaption (patternLabel, "PATTERN", 7.8f);
        addAndMakeVisible (rootLabel);
        addAndMakeVisible (waveLabel);
        addAndMakeVisible (patternLabel);

        static const std::array<const char*, 4> bassKnobIds { "bassCutoff", "bassDrive", "bassGlide", "bassLevel" };
        static const std::array<const char*, 4> bassKnobNames { "CUTOFF", "DRIVE", "GLIDE", "LEVEL" };

        for (int index = 0; index < 4; ++index)
        {
            auto& knob = bassKnobs[(size_t) index];
            styleKnob (knob);
            addAndMakeVisible (knob);
            bassKnobAttachments[(size_t) index] =
                std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
                    processor.parameters, bassKnobIds[(size_t) index], knob);
            styleCaption (bassKnobLabels[(size_t) index], bassKnobNames[(size_t) index], 7.8f);
            bassKnobLabels[(size_t) index].setJustificationType (juce::Justification::centred);
            addAndMakeVisible (bassKnobLabels[(size_t) index]);
        }

        newBassButton.setButtonText ("NEW BASS");
        newBassButton.onClick = [this]
        {
            juce::Random random;
            setParameter ("bassSeed", (float) (1 + random.nextInt (9998)));
            refresh();
        };
        addAndMakeVisible (newBassButton);

        bassReadout.setFont (monoFont (7.8f));
        bassReadout.setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (bassReadout);
    }

    void refresh()
    {
        updating = true;
        auto& song = processor.getSongModel();

        static constexpr std::array<int, 4> lengths { 4, 8, 12, 16 };
        auto lengthSelection = 2;

        for (int index = 0; index < 4; ++index)
            if (lengths[(size_t) index] == song.getLength())
                lengthSelection = index + 1;

        lengthBox.setSelectedId (lengthSelection, juce::dontSendNotification);

        for (int index = 0; index < SongModel::maxSections; ++index)
        {
            sectionPatterns[(size_t) index].setSelectedId (song.getSectionPattern (index) + 1,
                                                           juce::dontSendNotification);
            static constexpr std::array<int, 4> barValues { 1, 2, 4, 8 };
            auto barSelection = 2;

            for (int b = 0; b < 4; ++b)
                if (barValues[(size_t) b] == song.getSectionBars (index))
                    barSelection = b + 1;

            sectionBars[(size_t) index].setSelectedId (barSelection, juce::dontSendNotification);
        }

        selectedSection = juce::jlimit (0, SongModel::maxSections - 1, selectedSection);
        sectionEditorLabel.setText ("SECTION " + juce::String (selectedSection + 1).paddedLeft ('0', 2),
                                    juce::dontSendNotification);
        sectionBassBox.setSelectedId (song.getSectionBassPattern (selectedSection) + 2,
                                      juce::dontSendNotification);

        static constexpr std::array<int, 7> transposeValues { -12, -7, -5, 0, 5, 7, 12 };
        const auto transpose = song.getSectionBassTranspose (selectedSection);
        auto transposeSelection = 4;

        for (int index = 0; index < 7; ++index)
            if (transposeValues[(size_t) index] == transpose)
                transposeSelection = index + 1;

        sectionTransposeBox.setSelectedId (transposeSelection, juce::dontSendNotification);
        sectionBreakButton.setToggleState (song.isSectionBreakOn (selectedSection), juce::dontSendNotification);
        sectionBassOnButton.setToggleState (song.isSectionBassOn (selectedSection), juce::dontSendNotification);

        const auto hasSample = processor.getSample() != nullptr;
        const auto chainLength = processor.getSliceChainLength();
        chainCursor = juce::jlimit (0, juce::jmax (0, chainLength - 1), chainCursor);
        chainSummary.setText (hasSample ? "CHAIN  " + juce::String (chainLength) + " STEPS  /  "
                                              + processor.getSliceChainSummary()
                                        : "LOAD A BREAK TO BUILD A SLICE CHAIN",
                              juce::dontSendNotification);
        chainSelected.setText (hasSample ? "CURSOR  " + juce::String (chainCursor + 1).paddedLeft ('0', 2)
                                              + "  /  SLICE  "
                                              + juce::String (juce::jmax (0, processor.getSliceChainEntry (chainCursor)) + 1)
                                                    .paddedLeft ('0', 2)
                                        : "NO SAMPLE",
                              juce::dontSendNotification);

        const auto model = (int) processor.parameters.getRawParameterValue ("samplerModel")->load();
        modelNote.setText (juce::String (vintageProfile (model).note) + "  /  "
                               + juce::String (vintageProfile (model).bits, 0) + "-BIT  /  "
                               + juce::String (vintageProfile (model).sampleRateHz / 1000.0f, 1) + " kHz",
                           juce::dontSendNotification);
        printModelButton.setEnabled (hasSample && model > 0);

        const auto root = (int) processor.parameters.getRawParameterValue ("bassRoot")->load();
        bassRootBox.setSelectedId (juce::jlimit (1, 28, root - 20), juce::dontSendNotification);
        bassWaveBox.setSelectedId ((int) processor.parameters.getRawParameterValue ("bassWave")->load() + 1,
                                   juce::dontSendNotification);
        bassPatternBox.setSelectedId ((int) processor.parameters.getRawParameterValue ("bassPattern")->load() + 1,
                                      juce::dontSendNotification);

        juce::StringArray preview;

        for (int step = 0; step < 16; ++step)
        {
            const auto semitone = processor.getBassPatternSemitone (step);
            preview.add (semitone < 0 ? "--" : juce::String (semitone));
        }

        bassReadout.setText ("ROOT " + juce::MidiMessage::getMidiNoteName (root, true, true, 4)
                                 + "   /   " + preview.joinIntoString (" "),
                             juce::dontSendNotification);

        for (auto& button : chainButtons)
            button.setEnabled (hasSample);

        for (auto& button : sliceOpButtons)
            button.setEnabled (hasSample && chainLength > 0);

        updating = false;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto palette = paletteFor (*this);
        const auto scale = editor.uiScale;
        drawPanel (g, getLocalBounds().toFloat(), palette.panel.withAlpha (0.55f), palette.grid, 6.0f);

        drawSectionLabel (g, "07 / JUNGLE STATION", "SONG, SLICE CHAIN, MODEL & SUB",
                          "Build the arrangement, re-order slices, print a classic sampler and add jungle sub bass.",
                          getLocalBounds().toFloat().reduced (16.0f).removeFromTop (50.0f),
                          palette, scale);

        drawPanel (g, songCardArea, palette.panel, palette.grid, 6.0f);
        drawPanel (g, sliceCardArea, palette.panel, palette.grid, 6.0f);
        drawPanel (g, modelCardArea, palette.panel, palette.grid, 6.0f);
        drawPanel (g, bassCardArea, palette.panel, palette.grid, 6.0f);

        const auto heading = [&] (const juce::String& text, juce::Rectangle<float> area)
        {
            g.setColour (palette.muted);
            g.setFont (monoFont (8.4f * scale, juce::Font::bold));
            g.drawText (text, area.toNearestInt(), juce::Justification::centredLeft, false);
        };

        heading ("SONG ARRANGER  /  16 SECTIONS", songCardArea.reduced (14.0f, 8.0f).removeFromTop (14.0f));
        heading ("SLICE WORKBENCH", sliceCardArea.reduced (14.0f, 8.0f).removeFromTop (14.0f));
        heading ("VINTAGE SAMPLER MODELS", modelCardArea.reduced (14.0f, 8.0f).removeFromTop (14.0f));
        heading ("SUB BASS  /  JUNGLE LOW END", bassCardArea.reduced (14.0f, 8.0f).removeFromTop (14.0f));

        g.setColour (palette.muted.withAlpha (0.7f));
        g.setFont (monoFont (6.4f * scale, juce::Font::bold));

        for (int index = 0; index < SongModel::maxSections; ++index)
        {
            const auto& box = sectionPatterns[(size_t) index];
            g.drawText ("S" + juce::String (index + 1).paddedLeft ('0', 2),
                        box.getX(), box.getY() - juce::roundToInt (10.0f * scale),
                        box.getWidth(), juce::roundToInt (9.0f * scale),
                        juce::Justification::centred, false);
        }

        if (sectionStripArea.getWidth() > 0.0f)
        {
            const auto columnWidth = sectionStripArea.getWidth() / (float) SongModel::maxSections;
            auto selectedColumn = juce::Rectangle<float> (
                sectionStripArea.getX() + columnWidth * (float) selectedSection,
                sectionStripArea.getY(), columnWidth, sectionStripArea.getHeight());
            g.setColour (palette.accent.withAlpha (0.85f));
            g.drawRoundedRectangle (selectedColumn.reduced (1.5f), 3.0f, 1.4f);

            for (int index = 0; index < SongModel::maxSections; ++index)
            {
                const auto centre = sectionStripArea.getX() + columnWidth * ((float) index + 0.5f);
                const auto y = sectionStripArea.getBottom() - 8.0f;
                const auto breakOn = processor.getSongModel().isSectionBreakOn (index);
                const auto bassOn = processor.getSongModel().isSectionBassOn (index);
                g.setColour (breakOn ? palette.accent : palette.grid);
                g.fillRoundedRectangle (centre - 8.0f, y, 6.0f, 5.0f, 1.0f);
                g.setColour (bassOn ? palette.secondary : palette.grid);
                g.fillRoundedRectangle (centre + 2.0f, y, 6.0f, 5.0f, 1.0f);
            }
        }

        // Arrangement bar strip.
        const auto& song = processor.getSongModel();
        const auto totalBars = juce::jmax (1, song.getTotalBars());
        const auto activeSection = processor.getActiveSongSection();
        auto strip = arrangementStripArea;
        g.setColour (palette.grid.withAlpha (0.5f));
        g.drawRoundedRectangle (strip, 3.0f, 1.0f);
        auto x = strip.getX();
        const auto active = processor.isSongMode() && processor.isTransportRunning();

        for (int index = 0; index < song.getLength(); ++index)
        {
            const auto width = strip.getWidth() * (float) song.getSectionBars (index) / (float) totalBars;
            auto block = juce::Rectangle<float> (x, strip.getY(), juce::jmax (2.0f, width - 1.5f), strip.getHeight());
            const auto isActive = active && index == activeSection;
            g.setColour (isActive ? palette.accent.withAlpha (0.75f)
                                  : palette.secondary.withAlpha (index % 2 == 0 ? 0.24f : 0.14f));
            g.fillRoundedRectangle (block.reduced (0.5f), 2.0f);
            g.setColour (palette.text.withAlpha (0.75f));
            g.setFont (monoFont (6.8f * scale, juce::Font::bold));
            g.drawText (juce::String (song.getSectionPattern (index) + 1).paddedLeft ('0', 2),
                        block.toNearestInt(), juce::Justification::centred, false);
            x += width;
        }

        g.setColour (palette.muted);
        g.setFont (monoFont (7.2f * scale, juce::Font::bold));
        g.drawText ("SONG LENGTH", juce::Rectangle<int> (lengthBox.getX() - juce::roundToInt (82.0f * scale),
                                                          lengthBox.getY(), juce::roundToInt (78.0f * scale),
                                                          lengthBox.getHeight()),
                    juce::Justification::centredRight, false);

        // Bass step preview.
        const auto previewArea = bassPreviewArea;
        const auto cellWidth = previewArea.getWidth() / 16.0f;

        for (int step = 0; step < 16; ++step)
        {
            const auto semitone = processor.getBassPatternSemitone (step);
            auto cell = juce::Rectangle<float> (previewArea.getX() + cellWidth * (float) step,
                                                previewArea.getY(), cellWidth - 2.0f, previewArea.getHeight());
            g.setColour (palette.grid.withAlpha (0.5f));
            g.fillRoundedRectangle (cell, 1.5f);

            if (semitone >= 0)
            {
                const auto height = juce::jlimit (0.18f, 1.0f, 0.16f + (float) semitone / 24.0f);
                auto bar = cell.withTrimmedTop (cell.getHeight() * (1.0f - height));
                g.setColour (palette.secondary.withAlpha (0.85f));
                g.fillRoundedRectangle (bar, 1.5f);
            }
        }

        // Song playhead note.
        if (active)
        {
            g.setColour (palette.accent);
            g.setFont (monoFont (7.6f * scale, juce::Font::bold));
            g.drawText ("PLAYING SECTION " + juce::String (activeSection + 1).paddedLeft ('0', 2),
                        songCardArea.reduced (14.0f, 8.0f).removeFromBottom (12.0f).toNearestInt(),
                        juce::Justification::centredRight, false);
        }
    }

    void mouseDown (const juce::MouseEvent& event) override
    {
        if (! sectionStripArea.contains (event.position))
            return;

        const auto columnWidth = sectionStripArea.getWidth() / (float) SongModel::maxSections;
        const auto index = (int) ((event.position.x - sectionStripArea.getX()) / juce::jmax (1.0f, columnWidth));
        selectedSection = juce::jlimit (0, SongModel::maxSections - 1, index);
        refresh();
    }

    void resized() override
    {
        const auto scale = editor.uiScale;
        auto area = getLocalBounds().reduced (juce::roundToInt (16.0f * scale));
        area.removeFromTop (juce::roundToInt (58.0f * scale));

        auto songCard = area.removeFromTop (juce::roundToInt (202.0f * scale));
        songCardArea = songCard.toFloat();
        auto songInner = songCard.reduced (juce::roundToInt (14.0f * scale),
                                           juce::roundToInt (22.0f * scale));

        auto controls = songInner.removeFromTop (juce::roundToInt (26.0f * scale));
        songModeButton.setBounds (controls.removeFromLeft (juce::roundToInt (94.0f * scale)).reduced (2));
        controls.removeFromLeft (juce::roundToInt (82.0f * scale));
        lengthBox.setBounds (controls.removeFromLeft (juce::roundToInt (64.0f * scale)).reduced (2));
        controls.removeFromLeft (juce::roundToInt (10.0f * scale));
        autoArrangeButton.setBounds (controls.removeFromLeft (juce::roundToInt (104.0f * scale)).reduced (2));
        controls.removeFromLeft (juce::roundToInt (6.0f * scale));
        clearSongButton.setBounds (controls.removeFromLeft (juce::roundToInt (72.0f * scale)).reduced (2));
        controls.removeFromLeft (juce::roundToInt (6.0f * scale));
        renderSongButton.setBounds (controls.removeFromLeft (juce::roundToInt (108.0f * scale)).reduced (2));
        controls.removeFromLeft (juce::roundToInt (18.0f * scale));
        sectionEditorLabel.setBounds (controls.removeFromLeft (juce::roundToInt (74.0f * scale)));
        controls.removeFromLeft (juce::roundToInt (4.0f * scale));
        sectionBassBox.setBounds (controls.removeFromLeft (juce::roundToInt (148.0f * scale)).reduced (2));
        controls.removeFromLeft (juce::roundToInt (4.0f * scale));
        transposeLabel.setBounds (controls.removeFromLeft (juce::roundToInt (38.0f * scale)));
        controls.removeFromLeft (juce::roundToInt (2.0f * scale));
        sectionTransposeBox.setBounds (controls.removeFromLeft (juce::roundToInt (64.0f * scale)).reduced (2));
        controls.removeFromLeft (juce::roundToInt (6.0f * scale));
        sectionBreakButton.setBounds (controls.removeFromLeft (juce::roundToInt (72.0f * scale)).reduced (2));
        controls.removeFromLeft (juce::roundToInt (4.0f * scale));
        sectionBassOnButton.setBounds (controls.removeFromLeft (juce::roundToInt (62.0f * scale)).reduced (2));

        songInner.removeFromTop (juce::roundToInt (8.0f * scale));

        auto sections = songInner.removeFromTop (juce::roundToInt (72.0f * scale));
        sectionStripArea = sections.toFloat();
        const auto columnWidth = sections.getWidth() / (float) SongModel::maxSections;

        for (int index = 0; index < SongModel::maxSections; ++index)
        {
            auto column = juce::Rectangle<int> (
                sections.getX() + juce::roundToInt ((float) index * columnWidth),
                sections.getY(), juce::roundToInt (columnWidth), sections.getHeight()).reduced (2, 0);

            auto header = column.removeFromTop (juce::roundToInt (10.0f * scale));
            juce::ignoreUnused (header);
            sectionPatterns[(size_t) index].setBounds (column.removeFromTop (juce::roundToInt (26.0f * scale)));
            column.removeFromTop (juce::roundToInt (3.0f * scale));
            sectionBars[(size_t) index].setBounds (column.removeFromTop (juce::roundToInt (24.0f * scale)));
        }

        songInner.removeFromTop (juce::roundToInt (4.0f * scale));
        arrangementStripArea = songInner.removeFromTop (juce::roundToInt (30.0f * scale)).toFloat();

        area.removeFromTop (juce::roundToInt (10.0f * scale));
        const auto totalWidth = area.getWidth();
        const auto sliceWidth = juce::roundToInt ((float) totalWidth * 0.345f);
        const auto modelWidth = juce::roundToInt ((float) totalWidth * 0.255f);
        const auto bassWidth = totalWidth - sliceWidth - modelWidth - juce::roundToInt (20.0f * scale);

        auto sliceCard = area.removeFromLeft (sliceWidth);
        sliceCardArea = sliceCard.toFloat();
        area.removeFromLeft (juce::roundToInt (10.0f * scale));
        auto modelCard = area.removeFromLeft (modelWidth);
        modelCardArea = modelCard.toFloat();
        area.removeFromLeft (juce::roundToInt (10.0f * scale));
        auto bassCard = area.removeFromLeft (bassWidth);
        bassCardArea = bassCard.toFloat();

        auto sliceInner = sliceCard.reduced (juce::roundToInt (12.0f * scale),
                                             juce::roundToInt (10.0f * scale));
        sliceInner.removeFromTop (juce::roundToInt (22.0f * scale));
        chainSummary.setBounds (sliceInner.removeFromTop (juce::roundToInt (28.0f * scale)));
        sliceInner.removeFromTop (juce::roundToInt (6.0f * scale));
        const auto chainButtonWidth = sliceInner.getWidth() / 4;
        auto chainRow1 = sliceInner.removeFromTop (juce::roundToInt (26.0f * scale));

        for (int index = 0; index < 4; ++index)
            chainButtons[(size_t) index].setBounds (chainRow1.removeFromLeft (chainButtonWidth).reduced (2));

        sliceInner.removeFromTop (juce::roundToInt (5.0f * scale));
        auto chainRow2 = sliceInner.removeFromTop (juce::roundToInt (26.0f * scale));

        for (int index = 0; index < 4; ++index)
            chainButtons[(size_t) (index + 4)].setBounds (chainRow2.removeFromLeft (chainButtonWidth).reduced (2));

        sliceInner.removeFromTop (juce::roundToInt (8.0f * scale));
        chainSelected.setBounds (sliceInner.removeFromTop (juce::roundToInt (16.0f * scale)));
        sliceInner.removeFromTop (juce::roundToInt (10.0f * scale));
        auto sliceOpsRow = sliceInner.removeFromTop (juce::roundToInt (24.0f * scale));
        const auto sliceOpWidth = sliceOpsRow.getWidth() / 4;

        for (int index = 0; index < 4; ++index)
            sliceOpButtons[(size_t) index].setBounds (sliceOpsRow.removeFromLeft (sliceOpWidth).reduced (2));

        auto modelInner = modelCard.reduced (juce::roundToInt (12.0f * scale),
                                             juce::roundToInt (10.0f * scale));
        modelInner.removeFromTop (juce::roundToInt (22.0f * scale));
        modelBox.setBounds (modelInner.removeFromTop (juce::roundToInt (26.0f * scale)));
        modelInner.removeFromTop (juce::roundToInt (4.0f * scale));
        modelNote.setBounds (modelInner.removeFromTop (juce::roundToInt (34.0f * scale)));

        auto modelControls = modelInner.removeFromTop (juce::roundToInt (108.0f * scale));
        auto knobCell = modelControls.removeFromLeft (juce::roundToInt (96.0f * scale));
        vintageLabel.setBounds (knobCell.removeFromTop (juce::roundToInt (13.0f * scale)));
        vintageKnob.setBounds (knobCell);
        modelControls.removeFromLeft (juce::roundToInt (8.0f * scale));
        printModelButton.setBounds (modelControls.withSizeKeepingCentre (
            juce::roundToInt (124.0f * scale), juce::roundToInt (30.0f * scale)));

        auto bassInner = bassCard.reduced (juce::roundToInt (12.0f * scale),
                                           juce::roundToInt (10.0f * scale));
        bassInner.removeFromTop (juce::roundToInt (22.0f * scale));
        auto bassTop = bassInner.removeFromTop (juce::roundToInt (25.0f * scale));
        bassEnable.setBounds (bassTop.removeFromRight (juce::roundToInt (82.0f * scale)).reduced (2));
        bassInner.removeFromTop (juce::roundToInt (2.0f * scale));

        auto selectorRow = bassInner.removeFromTop (juce::roundToInt (42.0f * scale));
        auto selectorTop = selectorRow.removeFromTop (juce::roundToInt (11.0f * scale));
        const auto third = selectorRow.getWidth() / 3;
        rootLabel.setBounds (selectorTop.removeFromLeft (third));
        waveLabel.setBounds (selectorTop.removeFromLeft (third));
        patternLabel.setBounds (selectorTop);
        bassRootBox.setBounds (selectorRow.removeFromLeft (third).reduced (2, 0));
        bassWaveBox.setBounds (selectorRow.removeFromLeft (third).reduced (2, 0));
        bassPatternBox.setBounds (selectorRow.reduced (2, 0));

        bassInner.removeFromTop (juce::roundToInt (4.0f * scale));

        auto knobsArea = bassInner.removeFromTop (juce::roundToInt (82.0f * scale));
        const auto knobWidth = knobsArea.getWidth() / 4;

        for (int index = 0; index < 4; ++index)
        {
            auto cell = knobsArea.removeFromLeft (knobWidth);
            bassKnobLabels[(size_t) index].setBounds (cell.removeFromTop (juce::roundToInt (12.0f * scale)));
            bassKnobs[(size_t) index].setBounds (cell);
        }

        bassInner.removeFromTop (juce::roundToInt (3.0f * scale));
        auto bassFooter = bassInner.removeFromTop (juce::roundToInt (25.0f * scale));
        newBassButton.setBounds (bassFooter.removeFromLeft (juce::roundToInt (86.0f * scale)).reduced (2));
        bassFooter.removeFromLeft (juce::roundToInt (6.0f * scale));
        bassReadout.setBounds (bassFooter);
        bassInner.removeFromTop (juce::roundToInt (2.0f * scale));
        bassPreviewArea = bassInner.removeFromTop (juce::roundToInt (24.0f * scale)).toFloat();
    }

private:
    void setParameter (const char* id, float value)
    {
        if (auto* parameter = processor.parameters.getParameter (id))
            parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
    }

    void applySliceOp (int operation)
    {
        const auto sample = processor.getSample();
        const auto sliceIndex = processor.getSliceChainEntry (chainCursor);

        if (sample == nullptr || ! juce::isPositiveAndBelow (sliceIndex, sample->numSlices()))
            return;

        auto slice = sample->slices[(size_t) sliceIndex];

        switch (operation)
        {
            case 0: slice.reverse = ! slice.reverse; break;
            case 1: slice.pitch = juce::jlimit (-24.0f, 24.0f, slice.pitch - 12.0f); break;
            case 2: slice.pitch = juce::jlimit (-24.0f, 24.0f, slice.pitch + 12.0f); break;
            case 3: slice.mute = ! slice.mute; break;
            default: break;
        }

        processor.updateSlice (sliceIndex, slice);
        editor.refreshAll();
        refresh();
        editor.setStatus ("SLICE " + juce::String (sliceIndex + 1) + "  /  OPERATION APPLIED");
    }

    ACNABreaksAudioProcessorEditor& editor;
    ACNABreaksAudioProcessor& processor;

    juce::TextButton songModeButton { "SONG MODE" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> songModeAttachment;
    juce::ComboBox lengthBox;
    juce::TextButton autoArrangeButton { "AUTO ARRANGE" }, clearSongButton { "CLEAR" },
                     renderSongButton { "RENDER SONG" };
    std::array<juce::ComboBox, SongModel::maxSections> sectionPatterns;
    std::array<juce::ComboBox, SongModel::maxSections> sectionBars;

    juce::Label sectionEditorLabel;
    juce::Label transposeLabel;
    juce::ComboBox sectionBassBox, sectionTransposeBox;
    juce::TextButton sectionBreakButton { "BREAKS" }, sectionBassOnButton { "BASS" };
    int selectedSection = 0;
    juce::Rectangle<float> sectionStripArea;

    std::array<juce::TextButton, 8> chainButtons;
    std::array<juce::TextButton, 4> sliceOpButtons;
    juce::Label chainSummary, chainSelected;
    int chainCursor = 0;

    juce::ComboBox modelBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modelBoxAttachment;
    juce::Slider vintageKnob;
    juce::Label vintageLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> vintageAttachment;
    juce::TextButton printModelButton { "PRINT TO BREAK" };
    juce::Label modelNote;

    juce::TextButton bassEnable { "SUB BASS" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bassAttachment;
    juce::ComboBox bassRootBox, bassWaveBox, bassPatternBox;
    juce::Label rootLabel, waveLabel, patternLabel, bassReadout;
    std::array<juce::Slider, 4> bassKnobs;
    std::array<juce::Label, 4> bassKnobLabels;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 4> bassKnobAttachments;
    juce::TextButton newBassButton { "NEW BASS" };

    juce::Rectangle<float> songCardArea, sliceCardArea, modelCardArea, bassCardArea,
                           arrangementStripArea, bassPreviewArea;
    bool updating = false;
};

//==============================================================================
ACNABreaksAudioProcessorEditor::ACNABreaksAudioProcessorEditor (ACNABreaksAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p), waveform (p)
{
    setLookAndFeel (&lookAndFeel);
    setOpaque (true);
    setResizable (true, true);
    setResizeLimits (1200, 760, 3000, 1800);
    setWantsKeyboardFocus (true);

    samplePage = std::make_unique<SamplePage> (*this);
    trackerPage = std::make_unique<TrackerPage> (*this);
    tapePage = std::make_unique<TapePage> (*this);
    mutatePage = std::make_unique<MutatePage> (*this);
    performPage = std::make_unique<PerformPage> (*this);
    fxPage = std::make_unique<FxPage> (*this);
    songPage = std::make_unique<SongPage> (*this);

    for (auto* page : { static_cast<juce::Component*> (samplePage.get()),
                        static_cast<juce::Component*> (trackerPage.get()),
                        static_cast<juce::Component*> (tapePage.get()),
                        static_cast<juce::Component*> (mutatePage.get()),
                        static_cast<juce::Component*> (performPage.get()),
                        static_cast<juce::Component*> (fxPage.get()),
                        static_cast<juce::Component*> (songPage.get()) })
        addAndMakeVisible (*page);

    waveform.onSliceSelected = [this] (int index)
    {
        selectedSlice = index;
        samplePage->setSelectedSlice (index);
    };

    waveform.onSlicesChanged = [this]
    {
        selectedSlice = juce::jlimit (0, juce::jmax (0, processor.getSliceCount() - 1), selectedSlice);
        waveform.setSelectedSlice (selectedSlice);
        samplePage->refresh();
        setStatus ("SLICE MAP UPDATED");
    };

    addAndMakeVisible (waveform);

    logo.setText ({}, juce::dontSendNotification);
    logo.setVisible (false);
    addAndMakeVisible (logo);

    brand.setText ({}, juce::dontSendNotification);
    brand.setVisible (false);
    addAndMakeVisible (brand);

    wordmark.setText ("ACNA BREAKS", juce::dontSendNotification);
    wordmark.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (wordmark);

    subtitle.setText ("BREAK MANIPULATION WORKSTATION  //  SAMPLER / TRACKER / TAPE / SONG / BASS  /  FX",
                      juce::dontSendNotification);
    subtitle.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (subtitle);

    version.setText ("V0.7.1", juce::dontSendNotification);
    version.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (version);

    sampleName.setText ("NO SAMPLE LOADED", juce::dontSendNotification);
    sampleName.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (sampleName);

    tempoReadout.setText ("174.0 BPM", juce::dontSendNotification);
    tempoReadout.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (tempoReadout);

    syncReadout.setText ("STOPPED", juce::dontSendNotification);
    syncReadout.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (syncReadout);

    positionReadout.setText ("001.01.01", juce::dontSendNotification);
    positionReadout.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (positionReadout);

    sourceReadout.setText ("SOURCE  /  IDLE", juce::dontSendNotification);
    sourceReadout.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (sourceReadout);

    statusReadout.setText ("READY", juce::dontSendNotification);
    statusReadout.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (statusReadout);

    footerLeft.setText ("ACNA BREAKS  /  BREAK DNA ENGINE  /  6 LANES  /  8 PATTERNS  /  SONG ARRANGER",
                        juce::dontSendNotification);
    footerLeft.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (footerLeft);

    footerRight.setText ("SAMPLER / TRACKER / TAPE / MUTATION / PERFORMANCE / SONG / BASS / FX",
                         juce::dontSendNotification);
    footerRight.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (footerRight);

    for (auto* button : { &loadButton, &detectButton, &rewindButton, &runButton, &stopButton,
                          &auditionBreakButton, &tempoSyncButton, &dawSyncButton,
                          &newSessionButton, &exportButton, &tapeStopButton, &panicButton })
    {
        configureHeaderButton (*button, button == &loadButton || button == &exportButton);
        addAndMakeVisible (*button);
    }

    loadButton.onClick = [this] { chooseSample(); };
    detectButton.onClick = [this] { autoSlice(); };
    rewindButton.onClick = [this]
    {
        processor.rewindTransport();

        if (processor.parameters.getRawParameterValue ("dawSync")->load() > 0.5f && processor.isHostPlaying())
            setStatus ("REWIND  /  HOST TRANSPORT CONTROLS PLAYHEAD");
        else
            setStatus ("REWIND  /  START OF PATTERN");
    };
    stopButton.onClick = [this]
    {
        processor.stopTransport();
        setStatus ("STOPPED");
    };
    runButton.setClickingTogglesState (true);
    runButton.onClick = [this]
    {
        if (runButton.getToggleState())
            processor.startSequencer();
        else
            processor.stopTransport();
    };
    exportButton.onClick = [this] { showExportMenu(); };
    newSessionButton.onClick = [this]
    {
        juce::Component::SafePointer<ACNABreaksAudioProcessorEditor> safeThis (this);
        juce::AlertWindow::showAsync (
            juce::MessageBoxOptions()
                .withIconType (juce::MessageBoxIconType::QuestionIcon)
                .withTitle ("Start a new ACNA BREAKS session?")
                .withMessage ("This clears the loaded sample, all patterns, mutation history and returns parameters to their defaults. The current host project state is not changed until you save.")
                .withButton ("CANCEL")
                .withButton ("NEW SESSION"),
            [safeThis] (int result)
            {
                if (result == 2 && safeThis != nullptr)
                {
                    safeThis->processor.initializeSession();
                    safeThis->refreshAll();
                    safeThis->setStatus ("NEW SESSION  /  READY");
                }
            });
    };
    auditionBreakButton.onClick = [this]
    {
        processor.auditionWholeSample();
        setStatus ("SAMPLE AUDITION  /  RAW BREAK, NOT THE SEQUENCER");
    };

    tempoSyncButton.setClickingTogglesState (true);
    dawSyncButton.setClickingTogglesState (true);
    tempoSyncAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processor.parameters, "tempoSync", tempoSyncButton);
    dawSyncAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processor.parameters, "dawSync", dawSyncButton);
    tempoSyncButton.setTooltip ("Follow the host tempo when available. Off uses the internal BPM control.");
    dawSyncButton.setTooltip ("Follow host play/stop and playhead. Off uses the internal pattern transport.");

    internalTempo.setSliderStyle (juce::Slider::LinearBar);
    internalTempo.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 52, 20);
    internalTempo.setRange (60.0, 200.0, 0.1);
    internalTempo.setTextValueSuffix (" BPM");
    internalTempo.setTooltip ("Internal tempo used when TEMPO SYNC is off.");
    addAndMakeVisible (internalTempo);
    tempoAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processor.parameters, "tempo", internalTempo);
    styleCaption (bpmLabel, "BPM", 8.4f);
    addAndMakeVisible (bpmLabel);
    tapeStopButton.onClick = [this]
    {
        processor.triggerTapeStop();
        setStatus ("TAPE STOP ENGAGED");
    };
    panicButton.onClick = [this] { panic(); };

    static const std::array<const char*, 7> tabNames {
        "01 SAMPLE", "02 TRACKER", "03 TAPE", "04 MUTATE", "05 PERFORM", "06 FX", "07 JUNGLE"
    };

    for (int index = 0; index < 7; ++index)
    {
        pageTabs[(size_t) index].setButtonText (tabNames[(size_t) index]);
        styleTab (pageTabs[(size_t) index]);
        pageTabs[(size_t) index].onClick = [this, index] { setPage (index); };
        addAndMakeVisible (pageTabs[(size_t) index]);
    }

    paletteChooser.addItemList (paletteNames(), 1);
    paletteChooser.setSelectedId (1, juce::dontSendNotification);
    addAndMakeVisible (paletteChooser);
    paletteAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        processor.parameters, "palette", paletteChooser);

    setSize (designWidth, designHeight);
    applyFonts();
    updatePalette();
    setPage (0);
    refreshAll();
    startTimerHz (15);
}

ACNABreaksAudioProcessorEditor::~ACNABreaksAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void ACNABreaksAudioProcessorEditor::configureHeaderButton (juce::TextButton& button, bool accent)
{
    const auto palette = lookAndFeel.getPalette();
    button.setColour (juce::TextButton::buttonColourId, accent ? palette.accent : palette.raised);
    button.setColour (juce::TextButton::textColourOffId, accent ? palette.background : palette.text);
    button.setColour (juce::TextButton::textColourOnId, palette.background);
}

void ACNABreaksAudioProcessorEditor::applyFonts()
{
    const auto scale = uiScale;
    lookAndFeel.setUiScale (scale);

    logo.setFont (monoFont (15.0f * scale, juce::Font::bold));
    brand.setFont (monoFont (8.4f * scale, juce::Font::bold));
    wordmark.setFont (labelFont (24.0f * scale, juce::Font::bold));
    subtitle.setFont (monoFont (8.2f * scale, juce::Font::bold));
    version.setFont (monoFont (8.0f * scale, juce::Font::bold));
    sampleName.setFont (monoFont (10.5f * scale, juce::Font::bold));
    tempoReadout.setFont (monoFont (20.0f * scale, juce::Font::bold));
    syncReadout.setFont (monoFont (8.2f * scale, juce::Font::bold));
    positionReadout.setFont (monoFont (10.0f * scale, juce::Font::bold));
    sourceReadout.setFont (monoFont (9.0f * scale, juce::Font::bold));
    statusReadout.setFont (monoFont (8.2f * scale, juce::Font::bold));
    footerLeft.setFont (monoFont (7.8f * scale, juce::Font::bold));
    footerRight.setFont (monoFont (7.8f * scale, juce::Font::bold));
    repaint();
}

void ACNABreaksAudioProcessorEditor::updatePalette()
{
    const auto index = (int) processor.parameters.getRawParameterValue ("palette")->load();

    if (brandModeActive)
    {
        if (paramPaletteSeen < 0)
            paramPaletteSeen = index;
        else if (index != paramPaletteSeen)
        {
            brandModeActive = false;
            paletteIndex = -1;
        }
    }

    if (brandModeActive)
    {
        const auto brandMode = static_cast<int> (acna::brandtheme::currentMode);
        if (appliedBrandMode == brandMode)
            return;
        appliedBrandMode = brandMode;
        lookAndFeel.setBrandMode (acna::brandtheme::currentMode);
    }
    else
    {
        if (index == paletteIndex)
            return;
        paletteIndex = index;
        lookAndFeel.setPalette (index);
    }

    lookAndFeel.setUiScale (uiScale);
    const auto palette = lookAndFeel.getPalette();

    loadButton.setColour (juce::TextButton::buttonColourId, palette.accent);
    loadButton.setColour (juce::TextButton::textColourOffId, palette.background);
    exportButton.setColour (juce::TextButton::buttonColourId, palette.accent);
    exportButton.setColour (juce::TextButton::textColourOffId, palette.background);

    for (auto* button : { &detectButton, &rewindButton, &runButton, &stopButton,
                          &auditionBreakButton, &tempoSyncButton, &dawSyncButton,
                          &newSessionButton, &tapeStopButton, &panicButton })
    {
        button->setColour (juce::TextButton::buttonColourId, palette.raised);
        button->setColour (juce::TextButton::textColourOffId, palette.text);
    }
    detectButton.setColour (juce::TextButton::buttonColourId, palette.raised);
    detectButton.setColour (juce::TextButton::textColourOffId, palette.text);

    for (int tab = 0; tab < 7; ++tab)
    {
        pageTabs[(size_t) tab].setColour (juce::TextButton::buttonColourId,
                                          tab == pageIndex ? palette.accent : palette.raised);
        pageTabs[(size_t) tab].setColour (juce::TextButton::textColourOffId,
                                          tab == pageIndex ? palette.background : palette.text);
    }

    logo.setColour (juce::Label::textColourId, palette.accent);
    sendLookAndFeelChange();

    for (auto* child : getChildren())
        child->repaint();

    repaint();
}

void ACNABreaksAudioProcessorEditor::paint (juce::Graphics& g)
{
    const auto palette = lookAndFeel.getPalette();
    const auto scale = uiScale;
    const auto width = (float) getWidth();
    const auto height = (float) getHeight();

    g.fillAll (palette.background);

    const auto header = (float) headerHeight * scale;
    const auto transport = (float) transportHeight * scale;
    const auto footerTop = height - (float) footerHeight * scale;

    // Suite header.
    g.setColour (palette.panel);
    g.fillRect (0.0f, 0.0f, width, header);
    g.setColour (palette.grid.withAlpha (0.9f));
    g.drawHorizontalLine ((int) header, 0.0f, width);
    g.setColour (palette.accent);
    g.fillRect (70.0f * scale, 51.0f * scale, 64.0f * scale, 2.0f * scale);

    acna::brand::drawMark (g, juce::Rectangle<float> (24.0f * scale, 14.0f * scale,
                                                      28.0f * scale, 28.0f * scale),
                           palette.text, palette.accent);

    // Transport strip.
    g.setColour (palette.panel.withAlpha (0.86f));
    g.fillRect (0.0f, header, width, transport);
    g.setColour (palette.grid.withAlpha (0.7f));
    g.drawHorizontalLine ((int) (header + transport), 0.0f, width);

    // Page backing.
    const auto tabsTop = header + transport + (float) waveformHeight * scale + 16.0f * scale;
    g.setColour (palette.background.brighter (0.02f));
    g.fillRect ((float) 10.0f * scale, tabsTop + (float) tabHeight * scale + 4.0f * scale,
                width - 20.0f * scale, footerTop - tabsTop - (float) tabHeight * scale - 12.0f * scale);

    // Tabs separator.
    g.setColour (palette.grid);
    g.drawHorizontalLine ((int) (tabsTop + (float) tabHeight * scale), 10.0f * scale, width - 10.0f * scale);

    // Footer.
    g.setColour (palette.panel);
    g.fillRect (0.0f, footerTop, width, (float) footerHeight * scale);
    g.setColour (palette.grid);
    g.drawHorizontalLine ((int) footerTop, 0.0f, width);
    g.setColour (palette.accent);
    g.fillRect (16.0f * scale, footerTop + 13.0f * scale, 3.0f * scale, 3.0f * scale);

    // Resize grip.
    g.setColour (palette.muted.withAlpha (0.7f));

    for (int line = 0; line < 3; ++line)
    {
        const auto inset = (7.0f + (float) line * 5.0f) * scale;
        g.drawLine (width - inset, height - 7.0f * scale, width - 7.0f * scale, height - inset, 1.2f * scale);
    }
}

void ACNABreaksAudioProcessorEditor::resized()
{
    if (samplePage == nullptr || trackerPage == nullptr || tapePage == nullptr
        || mutatePage == nullptr || performPage == nullptr || fxPage == nullptr
        || songPage == nullptr)
        return;

    const auto width = (float) getWidth();
    const auto height = (float) getHeight();
    const auto previousScale = uiScale;
    uiScale = juce::jlimit (0.70f, 1.80f, juce::jmin (width / (float) designWidth, height / (float) designHeight));

    if (std::abs (previousScale - uiScale) > 0.0001f)
        applyFonts();

    const auto scale = uiScale;
    const auto header = (float) headerHeight * scale;
    const auto transport = (float) transportHeight * scale;

    logo.setBounds (juce::roundToInt (24.0f * scale), juce::roundToInt (14.0f * scale),
                    juce::roundToInt (28.0f * scale), juce::roundToInt (28.0f * scale));
    brand.setBounds (juce::roundToInt (60.0f * scale), juce::roundToInt (10.0f * scale),
                     juce::roundToInt (220.0f * scale), juce::roundToInt (12.0f * scale));
    wordmark.setBounds (juce::roundToInt (58.0f * scale), juce::roundToInt (22.0f * scale),
                        juce::roundToInt (420.0f * scale), juce::roundToInt (32.0f * scale));
    subtitle.setBounds (juce::roundToInt (61.0f * scale), juce::roundToInt (55.0f * scale),
                        juce::roundToInt (700.0f * scale), juce::roundToInt (14.0f * scale));

    paletteChooser.setBounds (juce::roundToInt (width - 158.0f * scale), juce::roundToInt (12.0f * scale),
                              juce::roundToInt (142.0f * scale), juce::roundToInt (24.0f * scale));
    tempoReadout.setBounds (juce::roundToInt (width - 760.0f * scale), juce::roundToInt (6.0f * scale),
                            juce::roundToInt (220.0f * scale), juce::roundToInt (34.0f * scale));
    newSessionButton.setBounds (juce::roundToInt (width - 530.0f * scale), juce::roundToInt (10.0f * scale),
                                juce::roundToInt (120.0f * scale), juce::roundToInt (24.0f * scale));
    exportButton.setBounds (juce::roundToInt (width - 400.0f * scale), juce::roundToInt (10.0f * scale),
                            juce::roundToInt (190.0f * scale), juce::roundToInt (24.0f * scale));
    syncReadout.setBounds (juce::roundToInt (width - 900.0f * scale), juce::roundToInt (44.0f * scale),
                           juce::roundToInt (710.0f * scale), juce::roundToInt (14.0f * scale));
    version.setBounds (juce::roundToInt (width - 190.0f * scale), juce::roundToInt (44.0f * scale),
                       juce::roundToInt (174.0f * scale), juce::roundToInt (14.0f * scale));

    const auto transportY = juce::roundToInt (header + 7.0f * scale);
    loadButton.setBounds (juce::roundToInt (24.0f * scale), transportY,
                          juce::roundToInt (112.0f * scale), juce::roundToInt (30.0f * scale));
    detectButton.setBounds (juce::roundToInt (142.0f * scale), transportY,
                            juce::roundToInt (104.0f * scale), juce::roundToInt (30.0f * scale));
    rewindButton.setBounds (juce::roundToInt (250.0f * scale), transportY,
                            juce::roundToInt (76.0f * scale), juce::roundToInt (30.0f * scale));
    runButton.setBounds (juce::roundToInt (332.0f * scale), transportY,
                         juce::roundToInt (64.0f * scale), juce::roundToInt (30.0f * scale));
    stopButton.setBounds (juce::roundToInt (402.0f * scale), transportY,
                          juce::roundToInt (60.0f * scale), juce::roundToInt (30.0f * scale));
    auditionBreakButton.setBounds (juce::roundToInt (468.0f * scale), transportY,
                                   juce::roundToInt (116.0f * scale), juce::roundToInt (30.0f * scale));
    tempoSyncButton.setBounds (juce::roundToInt (590.0f * scale), transportY,
                               juce::roundToInt (92.0f * scale), juce::roundToInt (30.0f * scale));
    dawSyncButton.setBounds (juce::roundToInt (688.0f * scale), transportY,
                             juce::roundToInt (82.0f * scale), juce::roundToInt (30.0f * scale));
    internalTempo.setBounds (juce::roundToInt (776.0f * scale), transportY + juce::roundToInt (2.0f * scale),
                             juce::roundToInt (96.0f * scale), juce::roundToInt (26.0f * scale));
    bpmLabel.setBounds (juce::roundToInt (876.0f * scale), transportY + juce::roundToInt (6.0f * scale),
                        juce::roundToInt (32.0f * scale), juce::roundToInt (16.0f * scale));
    tapeStopButton.setBounds (juce::roundToInt (914.0f * scale), transportY,
                              juce::roundToInt (90.0f * scale), juce::roundToInt (30.0f * scale));
    panicButton.setBounds (juce::roundToInt (1010.0f * scale), transportY,
                           juce::roundToInt (62.0f * scale), juce::roundToInt (30.0f * scale));

    sampleName.setBounds (juce::roundToInt (24.0f * scale), juce::roundToInt (header + 40.0f * scale),
                          juce::roundToInt (640.0f * scale), juce::roundToInt (15.0f * scale));

    positionReadout.setBounds (juce::roundToInt (width - 330.0f * scale), juce::roundToInt (header + 8.0f * scale),
                               juce::roundToInt (300.0f * scale), juce::roundToInt (22.0f * scale));
    sourceReadout.setBounds (juce::roundToInt (686.0f * scale), juce::roundToInt (header + 40.0f * scale),
                             juce::roundToInt (300.0f * scale), juce::roundToInt (15.0f * scale));
    statusReadout.setBounds (juce::roundToInt (width - 430.0f * scale), juce::roundToInt (header + 34.0f * scale),
                             juce::roundToInt (400.0f * scale), juce::roundToInt (16.0f * scale));

    const auto waveformTop = header + transport + 8.0f * scale;
    waveform.setBounds (juce::roundToInt (12.0f * scale), juce::roundToInt (waveformTop),
                        juce::roundToInt (width - 24.0f * scale), juce::roundToInt ((float) waveformHeight * scale));

    const auto tabsTop = waveformTop + (float) waveformHeight * scale + 8.0f * scale;
    const auto tabWidth = (float) getWidth() / 7.0f;

    for (int index = 0; index < 7; ++index)
        pageTabs[(size_t) index].setBounds (juce::roundToInt ((float) index * tabWidth + 10.0f * scale),
                                            juce::roundToInt (tabsTop),
                                            juce::roundToInt (tabWidth - 18.0f * scale),
                                            juce::roundToInt ((float) tabHeight * scale));

    const auto pageTop = tabsTop + (float) tabHeight * scale + 4.0f * scale;
    const auto pageHeight = height - (float) footerHeight * scale - pageTop - 8.0f * scale;
    const auto pageBounds = juce::Rectangle<int> (juce::roundToInt (10.0f * scale), juce::roundToInt (pageTop),
                                                  juce::roundToInt (width - 20.0f * scale),
                                                  juce::roundToInt (pageHeight));

    samplePage->setBounds (pageBounds);
    trackerPage->setBounds (pageBounds);
    tapePage->setBounds (pageBounds);
    mutatePage->setBounds (pageBounds);
    performPage->setBounds (pageBounds);
    fxPage->setBounds (pageBounds);
    songPage->setBounds (pageBounds);

    footerLeft.setBounds (juce::roundToInt (24.0f * scale), juce::roundToInt (height - (float) footerHeight * scale + 8.0f * scale),
                          juce::roundToInt (620.0f * scale), juce::roundToInt (14.0f * scale));
    footerRight.setBounds (juce::roundToInt (width - 640.0f * scale), juce::roundToInt (height - (float) footerHeight * scale + 8.0f * scale),
                           juce::roundToInt (616.0f * scale), juce::roundToInt (14.0f * scale));

    setPage (pageIndex);
}

void ACNABreaksAudioProcessorEditor::setPage (int index)
{
    pageIndex = juce::jlimit (0, 6, index);
    updatePageVisibility();
    repaint();

    if (pageIndex == 0)
        samplePage->refresh();
    else if (pageIndex == 1)
        trackerPage->refresh();
    else if (pageIndex == 2)
        tapePage->refresh();
    else if (pageIndex == 3)
        mutatePage->refreshHistory();
    else if (pageIndex == 4)
        performPage->refresh();
    else if (pageIndex == 5)
        fxPage->refresh();
    else
        songPage->refresh();
}

void ACNABreaksAudioProcessorEditor::updatePageVisibility()
{
    samplePage->setVisible (pageIndex == 0);
    trackerPage->setVisible (pageIndex == 1);
    tapePage->setVisible (pageIndex == 2);
    mutatePage->setVisible (pageIndex == 3);
    performPage->setVisible (pageIndex == 4);
    fxPage->setVisible (pageIndex == 5);
    songPage->setVisible (pageIndex == 6);

    const auto palette = lookAndFeel.getPalette();

    for (int index = 0; index < 7; ++index)
    {
        auto& tab = pageTabs[(size_t) index];
        tab.setToggleState (index == pageIndex, juce::dontSendNotification);
        tab.setColour (juce::TextButton::buttonColourId, index == pageIndex ? palette.accent : palette.raised);
        tab.setColour (juce::TextButton::textColourOffId, index == pageIndex ? palette.background : palette.text);
        tab.setColour (juce::TextButton::textColourOnId, palette.background);
    }
}

void ACNABreaksAudioProcessorEditor::setStatus (const juce::String& text)
{
    statusReadout.setText (text, juce::dontSendNotification);
}

bool ACNABreaksAudioProcessorEditor::keyPressed (const juce::KeyPress& key)
{
    if (acna::brandtheme::handleThemeKey (key))
    {
        brandModeActive = true;
        paramPaletteSeen = (int) processor.parameters.getRawParameterValue ("palette")->load();
        appliedBrandMode = -1;
        updatePalette();
        sendLookAndFeelChange();
        repaint();
        return true;
    }

    if (key == juce::KeyPress::spaceKey)
    {
        if (processor.isTransportRunning())
        {
            processor.stopTransport();
            runButton.setToggleState (false, juce::dontSendNotification);
            setStatus ("STOPPED");
        }
        else
        {
            processor.startSequencer();
            runButton.setToggleState (true, juce::dontSendNotification);
            setStatus ("PLAY");
        }

        return true;
    }

    const auto character = key.getTextCharacter();

    if (character >= '1' && character <= '7')
    {
        setPage (character - '1');
        return true;
    }

    if (character == 'r' || character == 'R')
    {
        processor.rewindTransport();
        setStatus ("REWIND");
        return true;
    }

    if (character == 'p' || character == 'P')
    {
        panic();
        return true;
    }

    return false;
}

void ACNABreaksAudioProcessorEditor::showSpectrumForPreview()
{
    setPage (0);
    samplePage->toggleSpectrumForPreview();
}

void ACNABreaksAudioProcessorEditor::timerCallback()
{
    updatePalette();

    tempoReadout.setText ((processor.isHostTempoActive() ? "HOST " : "INT ")
                              + juce::String (processor.getCurrentBpm(), 1) + " BPM",
                          juce::dontSendNotification);

    if (processor.isSampleAuditioning())
        sourceReadout.setText ("SOURCE  /  SAMPLE", juce::dontSendNotification);
    else if (processor.isTransportRunning())
    {
        if (processor.isSongMode())
            sourceReadout.setText ("SOURCE  /  SONG SEC "
                                       + juce::String (processor.getActiveSongSection() + 1).paddedLeft ('0', 2),
                                   juce::dontSendNotification);
        else
            sourceReadout.setText ("SOURCE  /  PATTERN  " + juce::String (processor.getActivePattern() + 1).paddedLeft ('0', 2),
                                   juce::dontSendNotification);
    }
    else
        sourceReadout.setText ("SOURCE  /  IDLE", juce::dontSendNotification);

    const auto palette = lookAndFeel.getPalette();
    runButton.setToggleState (processor.isTransportRunning(), juce::dontSendNotification);
    sourceReadout.setColour (juce::Label::textColourId,
                             processor.isSampleAuditioning() ? palette.secondary
                             : (processor.isTransportRunning() ? palette.accent : palette.muted));

    syncReadout.setText (processor.getTransportStatus() + "  /  "
                             + juce::String (processor.getActiveVoiceCount()) + " VOICES  /  "
                             + juce::String (processor.getSliceCount()) + " SLICES",
                         juce::dontSendNotification);

    const auto ppq = juce::jmax (0.0, processor.getPpqPosition());
    const auto barLength = (double) juce::jmax (0.25f, processor.getBarLengthBeats());
    const auto bar = (int) std::floor (ppq / barLength) + 1;
    const auto beat = (int) std::floor (std::fmod (ppq, barLength)) + 1;
    const auto sixteenth = (int) std::floor (std::fmod (ppq, 1.0) * 4.0) + 1;
    positionReadout.setText (juce::String (bar).paddedLeft ('0', 3) + "."
                                 + juce::String (beat).paddedLeft ('0', 2) + "."
                                 + juce::String (sixteenth).paddedLeft ('0', 2),
                             juce::dontSendNotification);

    const auto name = processor.getSampleName();

    if (sampleName.getText() != name)
        sampleName.setText (name, juce::dontSendNotification);

    waveform.refresh();
    trackerPage->refreshPlayhead();

    if (pageIndex == 2)
        tapePage->refresh();
    else if (pageIndex == 4)
        performPage->refresh();
    else if (pageIndex == 5)
        fxPage->refresh();
    else if (pageIndex == 6)
        songPage->repaint();
}

void ACNABreaksAudioProcessorEditor::refreshAll()
{    selectedSlice = juce::jlimit (0, juce::jmax (0, processor.getSliceCount() - 1), selectedSlice);
    waveform.setSelectedSlice (selectedSlice);
    samplePage->refresh();
    trackerPage->refresh();
    tapePage->refresh();
    mutatePage->refreshHistory();
    performPage->refresh();
    fxPage->refresh();
    sampleName.setText (processor.getSampleName(), juce::dontSendNotification);
    repaint();
}

void ACNABreaksAudioProcessorEditor::chooseSample()
{
    fileChooser = std::make_unique<juce::FileChooser> (
        "Load a break", juce::File::getSpecialLocation (juce::File::userMusicDirectory),
        "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& chooser)
                              {
                                  const auto file = chooser.getResult();

                                  if (file.existsAsFile())
                                      loadSampleFile (file);
                              });
}

void ACNABreaksAudioProcessorEditor::loadSampleFile (const juce::File& file)
{
    if (processor.loadSample (file))
    {
        selectedSlice = 0;
        waveform.setSelectedSlice (0);
        samplePage->refresh();
        refreshAll();
        setStatus ("LOADED  " + file.getFileName());
    }
    else
    {
        setStatus ("SAMPLE LOAD FAILED");
    }
}

void ACNABreaksAudioProcessorEditor::autoSlice()
{
    processor.detectSlices (processor.getSliceSensitivity());
    selectedSlice = 0;
    waveform.setSelectedSlice (0);
    samplePage->refresh();
    waveform.refresh();
    setStatus ("TRANSIENT ANALYSIS COMPLETE");
}

void ACNABreaksAudioProcessorEditor::generatePattern()
{
    processor.generatePattern();
    refreshAll();
    setStatus ("VARIATION GENERATED");
}

void ACNABreaksAudioProcessorEditor::mutatePattern()
{
    processor.mutatePattern();
    refreshAll();
    setStatus ("PATTERN MUTATED");
}

void ACNABreaksAudioProcessorEditor::generateFill()
{
    processor.generateFill();
    refreshAll();
    setStatus ("FILL GENERATED");
}

void ACNABreaksAudioProcessorEditor::resampleCurrentPattern()
{
    if (processor.getSample() == nullptr)
    {
        setStatus ("LOAD A BREAK FIRST");
        return;
    }

    setStatus ("PRINTING TO SAMPLER...");

    if (processor.resampleToSampler (2))
    {
        selectedSlice = 0;
        waveform.setSelectedSlice (0);
        refreshAll();
        setStatus ("RESAMPLED INTO SAMPLER");
    }
    else
    {
        setStatus ("RESAMPLE FAILED");
    }
}

void ACNABreaksAudioProcessorEditor::renderWav (int bars)
{
    fileChooser = std::make_unique<juce::FileChooser> (
        "Export processed audio",
        acna::userpaths::renders ("BREAKS").getChildFile ("ACNA_BREAKS_Render.wav"),
        "*.wav");

    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                              [this, bars] (const juce::FileChooser& chooser)
                              {
                                  auto file = chooser.getResult();

                                  if (file == juce::File { })
                                      return;

                                  if (! file.hasFileExtension ("wav"))
                                      file = file.withFileExtension ("wav");

                                  const auto ok = processor.exportPatternWav (file, bars, true);
                                  setStatus (ok ? "WAV EXPORTED  " + file.getFileName() : "WAV EXPORT FAILED");
                              });
}

void ACNABreaksAudioProcessorEditor::renderMidi()
{
    fileChooser = std::make_unique<juce::FileChooser> (
        "Export MIDI pattern",
        acna::userpaths::exports ("BREAKS").getChildFile ("ACNA_BREAKS_Pattern.mid"),
        "*.mid");

    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& chooser)
                              {
                                  auto file = chooser.getResult();

                                  if (file == juce::File { })
                                      return;

                                  if (! file.hasFileExtension ("mid"))
                                      file = file.withFileExtension ("mid");

                                  const auto ok = processor.exportPatternMidi (file, 4);
                                  setStatus (ok ? "MIDI EXPORTED  " + file.getFileName() : "MIDI EXPORT FAILED");
                              });
}

void ACNABreaksAudioProcessorEditor::savePatternFile()
{
    fileChooser = std::make_unique<juce::FileChooser> (
        "Save ACNA BREAKS pattern",
        acna::userpaths::presets ("BREAKS").getChildFile ("ACNA_BREAKS_Pattern.acnabreaks"),
        "*.acnabreaks");

    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& chooser)
                              {
                                  auto file = chooser.getResult();

                                  if (file == juce::File { })
                                      return;

                                  if (! file.hasFileExtension ("acnabreaks"))
                                      file = file.withFileExtension ("acnabreaks");

                                  const auto ok = processor.exportPatternFile (file);
                                  setStatus (ok ? "PATTERN SAVED  " + file.getFileName() : "PATTERN SAVE FAILED");
                              });
}

void ACNABreaksAudioProcessorEditor::renderSlices()
{
    fileChooser = std::make_unique<juce::FileChooser> (
        "Choose a folder for exported slices",
        acna::userpaths::exports ("BREAKS"),
        "");

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this] (const juce::FileChooser& chooser)
                              {
                                  const auto directory = chooser.getResult();

                                  if (! directory.isDirectory())
                                      return;

                                  const auto ok = processor.exportSlices (directory);
                                  setStatus (ok ? "SLICES EXPORTED" : "SLICE EXPORT FAILED");
                              });
}

void ACNABreaksAudioProcessorEditor::showExportMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("EXPORT STATION");
    menu.addItem (1, "WAV  /  4 BARS");
    menu.addItem (2, "ARRANGEMENT  /  2 BARS PER PATTERN");
    menu.addItem (3, "MIDI FILE");
    menu.addItem (4, "DRAG MIDI TO DAW");
    menu.addSeparator();
    menu.addItem (5, "ACNA PATTERN FILE");
    menu.addItem (6, "EXPORT SLICES");
    menu.addItem (7, "RESAMPLE INTO SAMPLER");
    menu.addSeparator();
    menu.addItem (8, "OPEN 05 PERFORM / EXPORT");
    menu.addItem (10, "SONG  /  FULL ARRANGEMENT WAV");
    menu.addItem (9, "NEW SESSION / CLEAR STATE");

    juce::Component::SafePointer<ACNABreaksAudioProcessorEditor> safeThis (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&exportButton),
                        [safeThis] (int result)
                        {
                            if (safeThis == nullptr || result == 0)
                                return;

                            switch (result)
                            {
                                case 1: safeThis->renderWav (4); break;
                                case 2: safeThis->beginFileExport (3, 2); break;
                                case 3: safeThis->renderMidi(); break;
                                case 4:
                                {
                                    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                                          .getChildFile ("ACNA_BREAKS_Drag_Pattern.mid");

                                    if (safeThis->processor.exportPatternMidi (file, 4))
                                    {
                                        juce::StringArray files;
                                        files.add (file.getFullPathName());
                                        juce::DragAndDropContainer::performExternalDragDropOfFiles (
                                            files, false, &safeThis->exportButton);
                                        safeThis->setStatus ("DRAG MIDI READY");
                                    }
                                    else
                                    {
                                        safeThis->setStatus ("MIDI DRAG FAILED");
                                    }
                                    break;
                                }
                                case 5: safeThis->savePatternFile(); break;
                                case 6: safeThis->renderSlices(); break;
                                case 7: safeThis->resampleCurrentPattern(); break;
                                case 8: safeThis->setPage (4); break;
                                case 10: safeThis->beginFileExport (6, 1); break;
                                case 9:
                                    if (safeThis->newSessionButton.onClick)
                                        safeThis->newSessionButton.onClick();
                                    break;
                                default: break;
                            }
                        });
}

void ACNABreaksAudioProcessorEditor::beginFileExport (int kind, int bars)
{
    if (kind == 3)
    {
        fileChooser = std::make_unique<juce::FileChooser> (
            "Export arrangement",
            acna::userpaths::renders ("BREAKS").getChildFile ("ACNA_BREAKS_Arrangement.wav"),
            "*.wav");

        fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this, bars] (const juce::FileChooser& chooser)
                                  {
                                      auto file = chooser.getResult();

                                      if (file == juce::File { })
                                          return;

                                      if (! file.hasFileExtension ("wav"))
                                          file = file.withFileExtension ("wav");

                                      std::array<int, numPatterns> chain { };

                                      for (int index = 0; index < numPatterns; ++index)
                                          chain[(size_t) index] = processor.getChainSlot (index);

                                      const auto ok = processor.exportArrangementWav (file, chain, juce::jmax (1, bars));
                                      setStatus (ok ? "ARRANGEMENT EXPORTED" : "EXPORT FAILED");
                                  });

        return;
    }

    if (kind == 6)
    {
        fileChooser = std::make_unique<juce::FileChooser> (
            "Export song",
            acna::userpaths::renders ("BREAKS").getChildFile ("ACNA_BREAKS_Song.wav"),
            "*.wav");

        fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& chooser)
                                  {
                                      auto file = chooser.getResult();

                                      if (file == juce::File { })
                                          return;

                                      if (! file.hasFileExtension ("wav"))
                                          file = file.withFileExtension ("wav");

                                      const auto ok = processor.exportSongWav (file);
                                      setStatus (ok ? "SONG EXPORTED" : "SONG EXPORT FAILED");
                                  });

        return;
    }

    if (kind == 2)
        renderMidi();
    else if (kind == 4)
        savePatternFile();
    else if (kind == 5)
        renderSlices();
    else
        renderWav (bars);
}

void ACNABreaksAudioProcessorEditor::panic()
{
    processor.panic();
    setStatus ("PANIC  /  ALL VOICES STOPPED");
}

