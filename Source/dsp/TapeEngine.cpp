#include "TapeEngine.h"

#include <cmath>

namespace acna::breaks
{
    void TapeEngine::prepare (double sampleRate)
    {
        hostSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;

        for (auto& channel : ring)
            channel.assign ((size_t) ringSize, 0.0f);

        reset();
    }

    void TapeEngine::reset()
    {
        for (auto& channel : ring)
            std::fill (channel.begin(), channel.end(), 0.0f);

        writePosition = 0;
        transportRead = 0.0;
        transportSpeed = 1.0;
        wowPhase = 0.0;
        flutterPhase = 0.0;
        stopElapsed = 0.0;
        stopActive = false;
        stopRequested.store (false);
        toneState = { };
        headState = { };
        dcState = { };
        hissState = { };
        dropoutState = { };
        dropoutGain = 1.0f;
        dropoutRemaining = 0;
    }

    float TapeEngine::nextNoise()
    {
        return random.nextFloat() * 2.0f - 1.0f;
    }

    float TapeEngine::readDelay (int channel, double position) const
    {
        const auto& data = ring[(size_t) juce::jlimit (0, 1, channel)];

        while (position < 0.0)
            position += (double) ringSize;

        while (position >= (double) ringSize)
            position -= (double) ringSize;

        const auto index = (int) position;
        const auto fraction = (float) (position - (double) index);
        const auto next = (index + 1) % ringSize;
        return data[(size_t) index] * (1.0f - fraction) + data[(size_t) next] * fraction;
    }

    void TapeEngine::process (juce::AudioBuffer<float>& buffer, const TapeParams& params)
    {
        const auto numSamples = buffer.getNumSamples();
        const auto channels = juce::jmin (2, buffer.getNumChannels());

        if (numSamples <= 0 || channels <= 0 || ring[0].empty())
            return;

        if (params.stopRequested || stopRequested.exchange (false))
        {
            stopActive = true;
            stopElapsed = 0.0;
            transportRead = (double) writePosition - 92.0;
        }

        const auto amount = stopActive ? 1.0f : juce::jlimit (0.0f, 1.0f, params.amount);
        const auto drive = juce::jlimit (0.0f, 1.0f, params.drive);
        const auto driveGain = 1.0f + drive * 9.0f;
        const auto driveNormalise = 1.0f / std::tanh (driveGain);
        const auto wowDepth = juce::jlimit (0.0f, 1.0f, params.wow);
        const auto flutterDepth = juce::jlimit (0.0f, 1.0f, params.flutter);
        const auto bias = juce::jlimit (0.0f, 1.0f, params.bias);
        const auto bump = juce::jlimit (0.0f, 1.0f, params.headBump);
        const auto hiss = juce::jlimit (0.0f, 1.0f, params.hiss);
        const auto dropout = juce::jlimit (0.0f, 1.0f, params.dropout);
        const auto generations = juce::jlimit (0, 4, params.generations);
        const auto toneCutoff = 1500.0f * std::pow (12.0f, juce::jlimit (0.0f, 1.0f, params.tone));
        const auto toneCoefficient = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi
                                                      * juce::jmin (toneCutoff, (float) hostSampleRate * 0.45f)
                                                      / (float) hostSampleRate);
        const auto headCoefficient = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi
                                                      * 90.0f / (float) hostSampleRate);
        const auto dcCoefficient = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi
                                                    * 18.0f / (float) hostSampleRate);
        const auto hissCoefficient = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi
                                                      * 2400.0f / (float) hostSampleRate);

        for (int sample = 0; sample < numSamples; ++sample)
        {
            float dry[2] { 0.0f, 0.0f };
            float wet[2] { 0.0f, 0.0f };

            for (int channel = 0; channel < channels; ++channel)
            {
                dry[(size_t) channel] = buffer.getSample (channel, sample);
                ring[(size_t) channel][(size_t) writePosition] = dry[(size_t) channel];
            }

            wowPhase += juce::MathConstants<double>::twoPi * 0.55 / hostSampleRate;
            flutterPhase += juce::MathConstants<double>::twoPi * 5.70 / hostSampleRate;

            if (wowPhase > juce::MathConstants<double>::twoPi)
                wowPhase -= juce::MathConstants<double>::twoPi;
            if (flutterPhase > juce::MathConstants<double>::twoPi)
                flutterPhase -= juce::MathConstants<double>::twoPi;

            double readPosition = (double) writePosition - 92.0
                                - std::sin (wowPhase) * 54.0 * (double) wowDepth
                                - std::sin (flutterPhase) * 14.0 * (double) flutterDepth;

            if (stopActive)
            {
                stopElapsed += 1.0 / hostSampleRate;

                if (stopElapsed < 0.42)
                    transportSpeed = juce::jmax (0.0, 1.0 - stopElapsed / 0.42);
                else if (stopElapsed < 0.68)
                    transportSpeed = 0.0;
                else if (stopElapsed < 1.02)
                    transportSpeed = juce::jmin (1.0, (stopElapsed - 0.68) / 0.34);
                else
                {
                    stopActive = false;
                    transportSpeed = 1.0;
                    transportRead = readPosition;
                }

                transportRead += transportSpeed;
                readPosition = transportRead;
            }

            const auto stopFade = stopActive ? juce::jlimit (0.0f, 1.0f, (float) transportSpeed * 2.5f) : 1.0f;

            if (dropoutRemaining > 0)
                --dropoutRemaining;
            else if (dropout > 0.0f && random.nextFloat() < dropout * 0.000018f)
            {
                dropoutRemaining = random.nextInt ({ 120, 1400 });
                dropoutGain = 0.08f + random.nextFloat() * 0.32f;
            }

            for (int channel = 0; channel < channels; ++channel)
            {
                auto value = readDelay (channel, readPosition);

                // Head bump: low-frequency emphasis around 90 Hz.
                headState[(size_t) channel] += headCoefficient * (value - headState[(size_t) channel]);
                value += headState[(size_t) channel] * bump * 0.55f;

                // Bias and saturation.
                value += bias * 0.11f;
                value = std::tanh (value * driveGain) * driveNormalise;

                // Remove the bias DC component.
                dcState[(size_t) channel] += dcCoefficient * (value - dcState[(size_t) channel]);
                value -= dcState[(size_t) channel];

                // Tone shaping.
                toneState[(size_t) channel] += toneCoefficient * (value - toneState[(size_t) channel]);
                value = toneState[(size_t) channel];

                // Generation loss: each copy darkens, adds noise and loses level.
                for (int generation = 0; generation < generations; ++generation)
                {
                    value = value * 0.972f + nextNoise() * 0.0018f * (float) (generation + 1);
                    value = std::tanh (value * 1.08f) / 1.08f;
                }

                // Tape hiss.
                const auto noise = nextNoise();
                hissState[(size_t) channel] += hissCoefficient * (noise - hissState[(size_t) channel]);
                value += (noise - hissState[(size_t) channel]) * hiss * 0.028f;

                // Dropouts.
                value *= 1.0f - (1.0f - dropoutGain) * (dropoutRemaining > 0 ? 1.0f : 0.0f);

                wet[(size_t) channel] = value * stopFade;
            }

            ++writePosition;
            if (writePosition >= ringSize)
                writePosition = 0;

            for (int channel = 0; channel < channels; ++channel)
            {
                const auto mixed = dry[(size_t) channel] * (1.0f - amount)
                                 + wet[(size_t) channel] * amount;
                buffer.setSample (channel, sample, mixed);
            }
        }
    }
}
