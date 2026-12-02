#pragma once

#include <JuceHeader.h>

#include <array>
#include <limits>

namespace acna::breaks
{
    /** The four useful jungle sub-bass shapes. */
    enum class BassWave
    {
        sine = 0,
        triangle,
        saw,
        square,
        count
    };

    struct BassStep
    {
        int semitone = -1;   // -1 = rest
        bool gate = false;
        bool accent = false;
    };

    struct BassParams
    {
        bool enabled = false;
        int rootNote = 33;         // A1
        int waveform = 0;
        float cutoffHz = 240.0f;
        float drive = 0.25f;
        float glide = 0.10f;
        float level = 0.75f;
        int pattern = 0;
        int seed = 174;
        double bpm = 174.0;
    };

    inline juce::StringArray bassWaveNames()
    {
        return { "SINE", "TRIANGLE", "SAW", "SQUARE" };
    }

    inline juce::StringArray bassPatternNames()
    {
        return { "SUB ROLL", "REGGAE", "808 SLIDE", "AMEN", "DREAD", "ROLLER", "WOBBLE", "MINIMAL" };
    }

    /** Returns the note for a 16-step jungle bass pattern. Semitone 0 is the root. */
    BassStep getBassStep (int pattern, int seed, int step);

    /** A compact sub-bass instrument: four voices, glide, drive and a low-pass. */
    class SubBassEngine
    {
    public:
        static constexpr int maxVoices = 4;

        void prepare (double newSampleRate);
        void reset();
        void stopAll();

        /** Renders the bass into the buffer, triggering 16th-note steps from PPQ. */
        void process (juce::AudioBuffer<float>& buffer, int startSample, int numSamples,
                      const BassParams& params, double ppqStart, double ppqPerSample);

        int getActiveVoiceCount() const noexcept;

    private:
        struct Voice
        {
            bool active = false;
            double phase = 0.0;
            double frequency = 55.0;
            double targetFrequency = 55.0;
            float glideCoefficient = 1.0f;
            float envelope = 0.0f;
            float attackIncrement = 0.01f;
            float decayCoefficient = 0.999f;
            float velocity = 1.0f;
            float accent = 0.0f;
            float filterState = 0.0f;
            uint64_t age = 0;
        };

        void trigger (int midiNote, float velocity, bool accent, double lengthSeconds,
                      const BassParams& params);

        std::array<Voice, maxVoices> voices;
        double sampleRate = 44100.0;
        uint64_t voiceCounter = 0;
        long long lastOrdinal = std::numeric_limits<long long>::min();
        double lastFrequency = 55.0;
    };
}
