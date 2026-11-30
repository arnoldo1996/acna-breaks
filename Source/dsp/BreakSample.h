#pragma once

#include <JuceHeader.h>
#include <array>
#include <memory>
#include <vector>

namespace acna::breaks
{
    enum class SliceRole
    {
        kick = 0,
        snare,
        hat,
        percussion,
        texture
    };

    struct Slice
    {
        int start = 0;
        int end = 0;
        float gain = 1.0f;
        float pitch = 0.0f;      // semitones
        float pan = 0.0f;        // -1 .. 1
        bool reverse = false;
        bool mute = false;
        bool loop = false;
        SliceRole role = SliceRole::percussion;

        int length() const noexcept { return juce::jmax (0, end - start); }
    };

    struct BreakDNA
    {
        float tempo = 174.0f;
        float transientDensity = 0.0f;       // transients per bar
        float averageSliceMs = 0.0f;
        float sliceLengthVariance = 0.0f;
        float spectralCentroidHz = 0.0f;
        float lowEnergyRatio = 0.0f;
        float swing = 0.5f;                  // 0.5 = straight
        float dynamicRange = 0.0f;
        std::array<float, 16> accent { };
        std::array<int, 16> kickMask { };
        std::array<int, 16> snareMask { };
        std::array<int, 16> hatMask { };
        int kickCount = 0;
        int snareCount = 0;
        int hatCount = 0;

        juce::String signature() const;
        juce::String summary() const;
        juce::ValueTree toValueTree() const;
        static BreakDNA fromValueTree (const juce::ValueTree&);
    };

    /** Immutable audio + mutable slice metadata. The audio buffer is shared when
        slices are cloned, so slice edits never copy the sample data.
    */
    class BreakSample
    {
    public:
        std::shared_ptr<const juce::AudioBuffer<float>> audio;
        double sourceSampleRate = 44100.0;
        juce::String name { "NO SAMPLE LOADED" };
        juce::String path;
        int generation = 0;
        std::vector<Slice> slices;
        BreakDNA dna;

        int length() const noexcept { return audio != nullptr ? audio->getNumSamples() : 0; }
        int numSlices() const noexcept { return static_cast<int> (slices.size()); }
        bool isEmpty() const noexcept { return length() <= 0 || slices.empty(); }

        float sample (int channel, int index) const noexcept;

        const Slice* getSlice (int index) const noexcept
        {
            return juce::isPositiveAndBelow (index, static_cast<int> (slices.size()))
                       ? &slices[(size_t) index] : nullptr;
        }

        std::shared_ptr<BreakSample> cloneWithSlices (std::vector<Slice> newSlices) const;
        std::shared_ptr<BreakSample> cloneWithMarkers (const std::vector<int>& markers) const;

        /** Analyse transients, rebuild slices and compute the Break DNA profile. */
        void analyse (int sensitivity);

        juce::ValueTree toValueTree() const;
        void applyMetadata (const juce::ValueTree&);

        static std::shared_ptr<BreakSample> fromAudioBuffer (const juce::AudioBuffer<float>& buffer,
                                                             double sourceRate,
                                                             const juce::String& displayName,
                                                             const juce::String& filePath,
                                                             int sensitivity = 55);
    };

    /** Onset detector shared by the slicer and the DNA analyser. */
    std::vector<int> detectTransients (const juce::AudioBuffer<float>& buffer,
                                       double sourceRate,
                                       int sensitivity,
                                       double minimumSpacingMs = 45.0);
}
