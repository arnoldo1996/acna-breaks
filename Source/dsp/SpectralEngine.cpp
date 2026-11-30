#include "SpectralEngine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace acna::breaks
{
    namespace
    {
        constexpr float twoPi = juce::MathConstants<float>::twoPi;
        constexpr int binCount = SpectralEngine::fftSize / 2 + 1;
    }

    void SpectralEngine::prepare (double sampleRate, int maximumBlockSize)
    {
        juce::ignoreUnused (maximumBlockSize);
        hostSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;

        for (auto& channel : channels)
        {
            channel.inputFifo.assign ((size_t) fftSize, 0.0f);
            channel.ola.assign ((size_t) fftSize, 0.0f);
            channel.outputCapacity = fftSize * 4;
            channel.outputFifo.assign ((size_t) channel.outputCapacity, 0.0f);
            channel.dryDelay.assign ((size_t) fftSize, 0.0f);
            channel.fftData.assign ((size_t) fftSize * 2, 0.0f);
            channel.window.resize ((size_t) fftSize);

            for (int i = 0; i < fftSize; ++i)
                channel.window[(size_t) i] = 0.5f - 0.5f * std::cos (twoPi * (float) i / (float) (fftSize - 1));

            channel.previousPhase.assign ((size_t) binCount, 0.0f);
            channel.sumPhase.assign ((size_t) binCount, 0.0f);
            channel.smoothMagnitude.assign ((size_t) binCount, 0.0f);
            channel.frozenMagnitude.assign ((size_t) binCount, 0.0f);
            channel.frozenPhase.assign ((size_t) binCount, 0.0f);
            channel.frameMagnitude.assign ((size_t) binCount, 0.0f);
            channel.framePhase.assign ((size_t) binCount, 0.0f);
            channel.outMagnitude.assign ((size_t) binCount, 0.0f);
            channel.outPhase.assign ((size_t) binCount, 0.0f);
        }

        reset();
    }

    void SpectralEngine::reset()
    {
        for (auto& channel : channels)
        {
            std::fill (channel.inputFifo.begin(), channel.inputFifo.end(), 0.0f);
            std::fill (channel.ola.begin(), channel.ola.end(), 0.0f);
            std::fill (channel.outputFifo.begin(), channel.outputFifo.end(), 0.0f);
            std::fill (channel.dryDelay.begin(), channel.dryDelay.end(), 0.0f);
            std::fill (channel.fftData.begin(), channel.fftData.end(), 0.0f);
            std::fill (channel.previousPhase.begin(), channel.previousPhase.end(), 0.0f);
            std::fill (channel.sumPhase.begin(), channel.sumPhase.end(), 0.0f);
            std::fill (channel.smoothMagnitude.begin(), channel.smoothMagnitude.end(), 0.0f);
            std::fill (channel.frozenMagnitude.begin(), channel.frozenMagnitude.end(), 0.0f);
            std::fill (channel.frozenPhase.begin(), channel.frozenPhase.end(), 0.0f);
            channel.inputCount = 0;
            channel.outputRead = 0;
            channel.outputWrite = 0;
            channel.outputCount = 0;
            channel.dryWrite = 0;
            channel.dryRead = 0;
            channel.initialised = false;
            channel.frozen = false;
        }
    }

    float SpectralEngine::wrapPhase (float phase)
    {
        while (phase > juce::MathConstants<float>::pi)
            phase -= twoPi;
        while (phase < -juce::MathConstants<float>::pi)
            phase += twoPi;
        return phase;
    }

    void SpectralEngine::pushOutput (ChannelState& state, float value)
    {
        if (state.outputCapacity <= 0)
            return;

        state.outputFifo[(size_t) state.outputWrite] = value;
        state.outputWrite = (state.outputWrite + 1) % state.outputCapacity;

        if (state.outputCount < state.outputCapacity)
            ++state.outputCount;
    }

    float SpectralEngine::popOutput (ChannelState& state)
    {
        if (state.outputCount <= 0)
            return 0.0f;

        const auto value = state.outputFifo[(size_t) state.outputRead];
        state.outputRead = (state.outputRead + 1) % state.outputCapacity;
        --state.outputCount;
        return value;
    }

    void SpectralEngine::processFrame (int channel, ChannelState& state, const SpectralParams& params)
    {
        juce::ignoreUnused (channel);

        for (int i = 0; i < fftSize; ++i)
            state.fftData[(size_t) i] = state.inputFifo[(size_t) i] * state.window[(size_t) i];

        std::fill (state.fftData.begin() + fftSize, state.fftData.end(), 0.0f);
        fft.performRealOnlyForwardTransform (state.fftData.data(), true);

        const auto smear = juce::jlimit (0.0f, 1.0f, params.smear);
        const auto freeze = juce::jlimit (0.0f, 1.0f, params.freeze);
        const auto expectedStep = twoPi * (float) hopSize / (float) fftSize;

        for (int bin = 0; bin < binCount; ++bin)
        {
            const auto real = state.fftData[(size_t) (bin * 2)];
            const auto imaginary = state.fftData[(size_t) (bin * 2 + 1)];
            const auto magnitude = std::sqrt (real * real + imaginary * imaginary);
            const auto phase = std::atan2 (imaginary, real);
            const auto expected = expectedStep * (float) bin;
            const auto deviation = wrapPhase (phase - state.previousPhase[(size_t) bin] - expected);
            state.previousPhase[(size_t) bin] = phase;
            state.sumPhase[(size_t) bin] = wrapPhase (state.sumPhase[(size_t) bin] + expected + deviation);

            if (! state.initialised)
                state.smoothMagnitude[(size_t) bin] = magnitude;
            else
                state.smoothMagnitude[(size_t) bin] += (1.0f - smear)
                                                     * (magnitude - state.smoothMagnitude[(size_t) bin]);

            if (freeze > 0.0001f && ! state.frozen)
            {
                std::copy (state.smoothMagnitude.begin(), state.smoothMagnitude.end(),
                           state.frozenMagnitude.begin());
                std::copy (state.sumPhase.begin(), state.sumPhase.end(),
                           state.frozenPhase.begin());
                state.frozen = true;
            }
            else if (freeze <= 0.0001f)
            {
                state.frozen = false;
            }

            auto outMagnitude = state.smoothMagnitude[(size_t) bin];
            auto outPhase = state.sumPhase[(size_t) bin];

            if (state.frozen)
            {
                state.frozenPhase[(size_t) bin] = wrapPhase (state.frozenPhase[(size_t) bin] + expected);
                outMagnitude = state.smoothMagnitude[(size_t) bin]
                             + (state.frozenMagnitude[(size_t) bin] - state.smoothMagnitude[(size_t) bin]) * freeze;

                if (freeze > 0.5f)
                    outPhase = state.frozenPhase[(size_t) bin];
            }

            state.frameMagnitude[(size_t) bin] = outMagnitude;
            state.framePhase[(size_t) bin] = outPhase;
        }

        state.initialised = true;

        std::fill (state.outMagnitude.begin(), state.outMagnitude.end(), 0.0f);
        std::fill (state.outPhase.begin(), state.outPhase.end(), 0.0f);

        const auto offsetBins = (int) std::llround ((double) params.shiftHz * (double) fftSize / hostSampleRate);

        for (int bin = 0; bin < binCount; ++bin)
        {
            const auto destination = bin + offsetBins;

            if (destination >= 0 && destination < binCount)
            {
                state.outMagnitude[(size_t) destination] = state.frameMagnitude[(size_t) bin];
                state.outPhase[(size_t) destination] = state.framePhase[(size_t) bin];
            }
        }

        std::fill (state.fftData.begin(), state.fftData.end(), 0.0f);

        for (int bin = 0; bin < binCount; ++bin)
        {
            const auto magnitude = state.outMagnitude[(size_t) bin];
            const auto phase = state.outPhase[(size_t) bin];
            state.fftData[(size_t) (bin * 2)] = magnitude * std::cos (phase);
            state.fftData[(size_t) (bin * 2 + 1)] = magnitude * std::sin (phase);
        }

        state.fftData[1] = 0.0f;
        state.fftData[(size_t) (fftSize + 1)] = 0.0f;

        fft.performRealOnlyInverseTransform (state.fftData.data());

        constexpr float synthesisNormalisation = 2.0f / 3.0f;

        for (int i = 0; i < fftSize; ++i)
            state.ola[(size_t) i] += state.fftData[(size_t) i] * state.window[(size_t) i] * synthesisNormalisation;

        for (int i = 0; i < hopSize; ++i)
            pushOutput (state, state.ola[(size_t) i]);

        std::memmove (state.ola.data(), state.ola.data() + hopSize,
                      sizeof (float) * (size_t) (fftSize - hopSize));
        std::fill (state.ola.end() - hopSize, state.ola.end(), 0.0f);

        std::memmove (state.inputFifo.data(), state.inputFifo.data() + hopSize,
                      sizeof (float) * (size_t) (fftSize - hopSize));
        state.inputCount = fftSize - hopSize;
    }

    void SpectralEngine::process (juce::AudioBuffer<float>& buffer, const SpectralParams& params)
    {
        const auto numSamples = buffer.getNumSamples();
        const auto channelCount = juce::jmin (2, buffer.getNumChannels());

        if (numSamples <= 0 || channelCount <= 0 || channels[0].inputFifo.empty())
            return;

        const auto mix = juce::jlimit (0.0f, 1.0f, params.mix);

        for (int sample = 0; sample < numSamples; ++sample)
        {
            for (int channel = 0; channel < channelCount; ++channel)
            {
                auto& state = channels[(size_t) channel];
                const auto input = buffer.getSample (channel, sample);

                // Read the delayed dry and wet samples before advancing the frame.
                const auto wet = popOutput (state);
                const auto dry = state.dryDelay[(size_t) state.dryRead];
                state.dryDelay[(size_t) state.dryWrite] = input;
                state.dryWrite = (state.dryWrite + 1) % fftSize;
                state.dryRead = (state.dryRead + 1) % fftSize;

                state.inputFifo[(size_t) state.inputCount++] = input;

                if (state.inputCount >= fftSize)
                    processFrame (channel, state, params);

                buffer.setSample (channel, sample, dry * (1.0f - mix) + wet * mix);
            }
        }
    }
}
