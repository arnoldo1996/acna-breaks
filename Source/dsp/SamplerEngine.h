#pragma once

#include "BreakSample.h"
#include "VintageSampler.h"

#include <array>

namespace acna::breaks
{
    enum class Interpolation
    {
        nearest = 0,
        linear,
        cubic
    };

    struct PlaybackSettings
    {
        float pitchSemitones = 0.0f;
        float gain = 1.0f;
        float pan = 0.0f;
        float filterAmount = 0.0f;       // 0 = open, 1 = dark
        int bitDepth = 16;
        int crush = 1;
        int startOffset = 0;             // samples into the slice
        float offsetFraction = 0.0f;     // additional offset as a fraction of the slice
        int delaySamples = 0;            // scheduling delay inside the block
        int attackSamples = 2;
        int releaseSamples = 1200;
        bool reverse = false;
        bool loop = false;
        Interpolation interpolation = Interpolation::cubic;
        int vintageModel = 0;
        float vintageAmount = 0.0f;
    };

    class SamplerEngine
    {
    public:
        static constexpr int maxVoices = 64;

        void prepare (double sampleRate);
        void reset();
        void stopAll();

        void trigger (const BreakSample& sample, int sliceIndex, float velocity,
                      float laneGain, float lanePan, const PlaybackSettings& settings,
                      int lane = -1);

        /** Auditions the complete sample from start to end, ignoring slice boundaries. */
        void triggerWholeSample (const BreakSample& sample, float velocity, float gain,
                                 float pan, const PlaybackSettings& settings);

        void stopLane (int lane);

        void render (juce::AudioBuffer<float>& output, const BreakSample* sample,
                     int startSample, int numSamples, int expectedGeneration);

        int getActiveVoiceCount() const noexcept;

    private:
        struct Voice
        {
            bool active = false;
            bool releasing = false;
            bool reverse = false;
            bool loop = false;
            std::shared_ptr<const juce::AudioBuffer<float>> audio;
            int generation = -1;
            int slice = 0;
            int lane = -1;
            int start = 0;
            int end = 0;
            double position = 0.0;
            double increment = 1.0;
            float envelope = 0.0f;
            float envelopeIncrement = 1.0f;
            float releaseDecrement = 0.0f;
            float velocity = 1.0f;
            float laneGain = 1.0f;
            float gainLeft = 1.0f;
            float gainRight = 1.0f;
            float filterStateL = 0.0f;
            float filterStateR = 0.0f;
            float filterCoefficient = 1.0f;
            int bitDepth = 16;
            int crush = 1;
            int holdCounter = 0;
            int delayRemaining = 0;
            int fadeRemaining = 0;
            float heldLeft = 0.0f;
            float heldRight = 0.0f;
            Interpolation interpolation = Interpolation::cubic;
            int vintageModel = 0;
            float vintageAmount = 0.0f;
            float vintageRate = 1.0f;
            float vintagePhase = 1.0f;
            float vintageInputL = 0.0f;
            float vintageInputR = 0.0f;
            float vintageInputCoefficient = 1.0f;
            float vintageOutputL = 0.0f;
            float vintageOutputR = 0.0f;
            float vintageOutputCoefficient = 1.0f;
            float vintageLevels = 8388608.0f;
            float vintageDriveGain = 1.0f;
            uint64_t age = 0;
        };

        float readInterpolated (const Voice& voice, int channel, double position) const;
        void startVoice (const BreakSample& sample, int start, int end, float pitchSemitones,
                         float pan, float gain, float velocity, const PlaybackSettings& settings,
                         int lane);
        void renderVoice (Voice& voice, juce::AudioBuffer<float>& output,
                          int startSample, int numSamples);

        std::array<Voice, maxVoices> voices;
        double hostSampleRate = 44100.0;
        uint64_t voiceCounter = 0;
    };
}
