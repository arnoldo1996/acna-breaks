#pragma once

#include <JuceHeader.h>
#include <array>
#include <vector>

namespace acna::breaks
{
    enum class PerformanceFxMode
    {
        off = 0,
        beatRepeat,
        stutter,
        microLoop,
        gate,
        ringMod,
        comb,
        halfSpeed,
        doubleSpeed
    };

    juce::StringArray performanceFxModeNames();
    juce::StringArray performanceFxDivisionNames();

    struct PerformanceFxParams
    {
        int mode = 0;
        double bpm = 174.0;
        float divisionBeats = 0.25f;   // 1/16 at four beats per bar
        int repeats = 3;
        float mix = 0.0f;
        float feedback = 0.55f;
        float tone = 0.7f;
        float ringHz = 220.0f;
        float gate = 0.5f;
    };

    /** Real-time master performance effects: beat repeat, stutter, micro-loop, gate,
        ring modulation, comb filtering and half/double speed.
    */
    class PerformanceFx
    {
    public:
        void prepare (double sampleRate, int maximumBlockSize);
        void reset();
        void process (juce::AudioBuffer<float>& buffer, const PerformanceFxParams& params);

    private:
        void captureLoop (int length);
        void captureSpeedLoop();
        float readRing (int channel, double position) const;
        float readLoop (int channel, int position) const;
        float readSpeedLoop (int channel, double position) const;

        double hostSampleRate = 44100.0;
        int ringSize = 1;
        int writePosition = 0;
        std::array<std::vector<float>, 2> ring;

        int loopLength = 0;
        int loopPosition = 0;
        int loopRepeatCount = 0;
        int loopRepeatTarget = 1;
        bool loopActive = false;
        int captureCountdown = 0;
        std::array<std::vector<float>, 2> loop;

        bool speedCaptured = false;
        int speedLength = 0;
        double speedPosition = 0.0;
        std::array<std::vector<float>, 2> speedLoop;

        int combSize = 1;
        int combWrite = 0;
        std::array<std::vector<float>, 2> comb;
        std::array<float, 2> combTone { };

        double gatePhase = 0.0;
        float gateGain = 1.0f;
        double ringPhase = 0.0;

        std::array<float, 2> toneState { };
        int lastMode = -1;
        float lastDivision = -1.0f;
    };
}
