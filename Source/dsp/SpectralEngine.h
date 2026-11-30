#pragma once

#include <JuceHeader.h>
#include <array>
#include <vector>

namespace acna::breaks
{
    struct SpectralParams
    {
        float freeze = 0.0f;       // 0..1
        float smear = 0.0f;        // 0..1
        float shiftHz = 0.0f;      // frequency shift in Hz
        float mix = 0.0f;          // 0..1 wet
    };

    /** Real-time STFT processor using a 512-point FFT and 75% overlap.

        The processor reports a fixed latency of fftSize samples. The dry path is
        delayed by the same amount so wet and dry remain aligned while the host
        performs plug-in delay compensation.
    */
    class SpectralEngine
    {
    public:
        static constexpr int fftOrder = 9;
        static constexpr int fftSize = 1 << fftOrder;
        static constexpr int hopSize = fftSize / 4;
        static constexpr int latencySamples = fftSize;

        void prepare (double sampleRate, int maximumBlockSize);
        void reset();
        void process (juce::AudioBuffer<float>& buffer, const SpectralParams& params);

        int getLatencySamples() const noexcept { return latencySamples; }

    private:
        struct ChannelState
        {
            std::vector<float> inputFifo;
            int inputCount = 0;

            std::vector<float> ola;
            std::vector<float> outputFifo;
            int outputRead = 0;
            int outputWrite = 0;
            int outputCount = 0;
            int outputCapacity = 1;

            std::vector<float> dryDelay;
            int dryWrite = 0;
            int dryRead = 0;

            std::vector<float> fftData;
            std::vector<float> window;
            std::vector<float> previousPhase;
            std::vector<float> sumPhase;
            std::vector<float> smoothMagnitude;
            std::vector<float> frozenMagnitude;
            std::vector<float> frozenPhase;
            std::vector<float> frameMagnitude;
            std::vector<float> framePhase;
            std::vector<float> outMagnitude;
            std::vector<float> outPhase;
            bool initialised = false;
            bool frozen = false;
        };

        void processFrame (int channel, ChannelState& state, const SpectralParams& params);
        void pushOutput (ChannelState& state, float value);
        float popOutput (ChannelState& state);
        static float wrapPhase (float phase);

        std::array<ChannelState, 2> channels;
        double hostSampleRate = 44100.0;
        juce::dsp::FFT fft { fftOrder };
    };
}
