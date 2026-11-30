#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>

namespace acna::breaks
{
    struct TapeParams
    {
        float amount = 0.0f;
        float drive = 0.35f;
        float wow = 0.12f;
        float flutter = 0.08f;
        float hiss = 0.04f;
        float bias = 0.10f;
        float headBump = 0.20f;
        float dropout = 0.0f;
        float tone = 0.80f;
        int generations = 0;
        bool stopRequested = false;
    };

    class TapeEngine
    {
    public:
        void prepare (double sampleRate);
        void reset();
        void requestTapeStop() noexcept { stopRequested.store (true); }
        bool isStopping() const noexcept { return stopActive || stopRequested.load(); }

        void process (juce::AudioBuffer<float>& buffer, const TapeParams& params);

    private:
        float readDelay (int channel, double position) const;
        float nextNoise();

        static constexpr int ringSize = 1 << 18;

        double hostSampleRate = 44100.0;
        std::array<std::vector<float>, 2> ring;
        int writePosition = 0;
        double transportRead = 0.0;
        double transportSpeed = 1.0;
        double wowPhase = 0.0;
        double flutterPhase = 0.0;
        double stopElapsed = 0.0;
        bool stopActive = false;
        std::atomic<bool> stopRequested { false };

        std::array<float, 2> toneState { };
        std::array<float, 2> headState { };
        std::array<float, 2> dcState { };
        std::array<float, 2> hissState { };
        std::array<float, 2> dropoutState { };
        float dropoutGain = 1.0f;
        int dropoutRemaining = 0;

        juce::Random random { 0x51ed270b };
    };
}
