#pragma once

#include "../PluginProcessor.h"

namespace acna::breaks::ui
{
    class WaveformLab final : public juce::Component
    {
    public:
        explicit WaveformLab (ACNABreaksAudioProcessor&);

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

        void setSelectedSlice (int index);
        int getSelectedSlice() const noexcept { return selectedSlice; }
        void refresh() { repaint(); }
        void setSpectralView (bool active, juce::Image image);
        bool isSpectralView() const noexcept { return spectralView; }

        std::function<void (int)> onSliceSelected;
        std::function<void ()> onSlicesChanged;

    private:
        struct View
        {
            double start = 0.0;
            double length = 1.0;
        };

        View getView() const;
        juce::Rectangle<float> waveformArea() const;
        double xToSample (float x) const;
        float sampleToX (int sample) const;
        int findMarker (float x) const;
        int sliceAt (float x) const;
        void clampView();

        ACNABreaksAudioProcessor& processor;
        int selectedSlice = 0;
        double zoom = 1.0;
        double viewStart = 0.0;
        int draggingMarker = -1;
        bool panning = false;
        float panAnchorX = 0.0f;
        double panAnchorStart = 0.0;
        bool draggingSelection = false;
        bool spectralView = false;
        std::vector<juce::Colour> spectralCells;
        int spectralColumns = 0;
        int spectralRows = 0;
    };
}
