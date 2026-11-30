#pragma once

#include "../PluginProcessor.h"

namespace acna::breaks::ui
{
    class TrackerGrid final : public juce::Component
    {
    public:
        explicit TrackerGrid (ACNABreaksAudioProcessor&);

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        bool keyPressed (const juce::KeyPress&) override;

        void setSelected (int lane, int step);
        int getSelectedLane() const noexcept { return selectedLane; }
        int getSelectedStep() const noexcept { return selectedStep; }
        void setScrollRow (int row);
        int getScrollRow() const noexcept { return scrollRow; }
        int getVisibleRows() const noexcept { return visibleRows; }
        void refresh() { repaint(); }

        std::function<void (int, int)> onSelectionChanged;
        std::function<void ()> onEventChanged;

    private:
        struct Cell
        {
            int lane = -1;
            int step = -1;
            juce::Rectangle<float> bounds;
        };

        Cell cellAt (juce::Point<float>) const;
        juce::Rectangle<float> gridArea() const;
        void selectAt (juce::Point<float>);
        void showMenu (int lane, int step);
        void toggleCell (int lane, int step);
        void clearCell (int lane, int step);
        void nudgeVelocity (int lane, int step, int amount);
        int maxLength() const;
        int laneForX (float x) const;
        int stepForY (float y) const;
        juce::Colour colourFor (int lane) const;

        ACNABreaksAudioProcessor& processor;
        int selectedLane = 0;
        int selectedStep = 0;
        int scrollRow = 0;
        int visibleRows = 16;
        static constexpr float headerHeight = 28.0f;
        static constexpr float stepColumnWidth = 48.0f;
    };
}
