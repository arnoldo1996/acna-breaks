#include "PerformanceFx.h"

#include <cmath>

namespace acna::breaks
{
    juce::StringArray performanceFxModeNames()
    {
        return { "OFF", "BEAT REPEAT", "STUTTER", "MICRO LOOP", "GATE",
                 "RING MOD", "COMB", "HALF SPEED", "DOUBLE SPEED" };
    }

    juce::StringArray performanceFxDivisionNames()
    {
        return { "1/16", "1/8", "1/4", "1/2", "1 BAR" };
    }

    void PerformanceFx::prepare (double sampleRate, int maximumBlockSize)
    {
        hostSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
        ringSize = juce::jmax (1024, (int) (hostSampleRate * 4.2) + juce::jmax (0, maximumBlockSize) + 4);

        for (auto& channel : ring)
            channel.assign ((size_t) ringSize, 0.0f);

        const auto loopSize = (size_t) juce::jmax (512, ringSize);
        for (auto& channel : loop)
            channel.assign (loopSize, 0.0f);

        speedLength = juce::jmax (256, (int) hostSampleRate);
        for (auto& channel : speedLoop)
            channel.assign ((size_t) speedLength, 0.0f);

        combSize = juce::jmax (512, (int) (hostSampleRate * 2.0) + 4);
        for (auto& channel : comb)
            channel.assign ((size_t) combSize, 0.0f);

        reset();
    }

    void PerformanceFx::reset()
    {
        for (auto& channel : ring)
            std::fill (channel.begin(), channel.end(), 0.0f);
        for (auto& channel : loop)
            std::fill (channel.begin(), channel.end(), 0.0f);
        for (auto& channel : speedLoop)
            std::fill (channel.begin(), channel.end(), 0.0f);
        for (auto& channel : comb)
            std::fill (channel.begin(), channel.end(), 0.0f);

        writePosition = 0;
        loopLength = 0;
        loopPosition = 0;
        loopRepeatCount = 0;
        loopRepeatTarget = 1;
        loopActive = false;
        captureCountdown = 0;
        speedCaptured = false;
        speedPosition = 0.0;
        combWrite = 0;
        combTone = { };
        gatePhase = 0.0;
        gateGain = 1.0f;
        ringPhase = 0.0;
        toneState = { };
        lastMode = -1;
        lastDivision = -1.0f;
    }

    float PerformanceFx::readRing (int channel, double position) const
    {
        if (ringSize <= 1)
            return 0.0f;

        while (position < 0.0)
            position += (double) ringSize;
        while (position >= (double) ringSize)
            position -= (double) ringSize;

        const auto index = (int) position;
        const auto next = (index + 1) % ringSize;
        const auto fraction = (float) (position - (double) index);
        const auto& data = ring[(size_t) juce::jlimit (0, 1, channel)];
        return data[(size_t) index] * (1.0f - fraction) + data[(size_t) next] * fraction;
    }

    float PerformanceFx::readLoop (int channel, int position) const
    {
        if (loopLength <= 0)
            return 0.0f;

        position = juce::jlimit (0, loopLength - 1, position);
        const auto fade = juce::jmin (256, juce::jmax (1, loopLength / 4));
        auto envelope = 1.0f;

        if (position < fade)
            envelope = (float) position / (float) fade;
        else if (position > loopLength - fade)
            envelope = (float) (loopLength - position) / (float) fade;

        return loop[(size_t) juce::jlimit (0, 1, channel)][(size_t) position] * envelope;
    }

    float PerformanceFx::readSpeedLoop (int channel, double position) const
    {
        if (speedLength <= 1)
            return 0.0f;

        while (position < 0.0)
            position += (double) speedLength;
        while (position >= (double) speedLength)
            position -= (double) speedLength;

        const auto index = (int) position;
        const auto next = (index + 1) % speedLength;
        const auto fraction = (float) (position - (double) index);
        const auto& data = speedLoop[(size_t) juce::jlimit (0, 1, channel)];
        return data[(size_t) index] * (1.0f - fraction) + data[(size_t) next] * fraction;
    }

    void PerformanceFx::captureLoop (int length)
    {
        if (loop.empty() || loop[0].empty())
            return;

        loopLength = juce::jlimit (1, (int) loop[0].size(), length);
        loopPosition = 0;
        loopRepeatCount = 0;

        for (int i = 0; i < loopLength; ++i)
        {
            auto index = writePosition - loopLength + i;

            while (index < 0)
                index += ringSize;
            while (index >= ringSize)
                index -= ringSize;

            for (int channel = 0; channel < 2; ++channel)
                loop[(size_t) channel][(size_t) i] = ring[(size_t) channel][(size_t) index];
        }
    }

    void PerformanceFx::captureSpeedLoop()
    {
        if (speedLoop.empty() || speedLoop[0].empty())
            return;

        for (int i = 0; i < speedLength; ++i)
        {
            auto index = writePosition - speedLength + i;

            while (index < 0)
                index += ringSize;
            while (index >= ringSize)
                index -= ringSize;

            for (int channel = 0; channel < 2; ++channel)
                speedLoop[(size_t) channel][(size_t) i] = ring[(size_t) channel][(size_t) index];
        }

        speedPosition = 0.0;
        speedCaptured = true;
    }

    void PerformanceFx::process (juce::AudioBuffer<float>& buffer, const PerformanceFxParams& params)
    {
        const auto numSamples = buffer.getNumSamples();
        const auto channels = juce::jmin (2, buffer.getNumChannels());

        if (numSamples <= 0 || channels <= 0 || ring.empty() || ring[0].empty())
            return;

        const auto mode = juce::jlimit (0, (int) PerformanceFxMode::doubleSpeed, params.mode);
        const auto divisionBeats = juce::jlimit (0.0625f, 8.0f, params.divisionBeats);
        const auto divisionSamples = juce::jlimit (64, ringSize - 4,
                                                   (int) std::llround (hostSampleRate * 60.0
                                                                       / juce::jmax (30.0, params.bpm)
                                                                       * (double) divisionBeats));
        const auto mix = juce::jlimit (0.0f, 1.0f, params.mix);
        const auto effectiveMix = mode == (int) PerformanceFxMode::off ? 0.0f : mix;
        const auto feedback = juce::jlimit (0.0f, 0.95f, params.feedback);
        const auto gateAmount = juce::jlimit (0.0f, 1.0f, params.gate);
        const auto ringFrequency = juce::jlimit (1.0f, 8000.0f, params.ringHz);
        const auto toneCutoff = 600.0f * std::pow (20.0f, juce::jlimit (0.0f, 1.0f, params.tone));
        const auto toneCoefficient = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi
                                                      * juce::jmin (toneCutoff, (float) hostSampleRate * 0.45f)
                                                      / (float) hostSampleRate);
        const auto repeatTarget = juce::jlimit (1, 12, params.repeats);
        const auto stutterLength = juce::jmax (32, divisionSamples / 2);
        const auto speed = mode == (int) PerformanceFxMode::halfSpeed ? 0.5 : 2.0;

        if (mode != lastMode || std::abs (divisionBeats - lastDivision) > 0.0001f)
        {
            loopActive = false;
            captureCountdown = 0;
            loopPosition = 0;
            loopRepeatCount = 0;
            speedCaptured = false;
            speedPosition = 0.0;
            combWrite = 0;
            combTone = { };
            toneState = { };
            gatePhase = 0.0;
            gateGain = 1.0f;
            ringPhase = 0.0;

            for (auto& channel : comb)
                std::fill (channel.begin(), channel.end(), 0.0f);

            lastMode = mode;
            lastDivision = divisionBeats;
        }

        for (int sample = 0; sample < numSamples; ++sample)
        {
            float input[2] { 0.0f, 0.0f };
            float wet[2] { 0.0f, 0.0f };

            for (int channel = 0; channel < channels; ++channel)
            {
                input[(size_t) channel] = buffer.getSample (channel, sample);
                ring[(size_t) channel][(size_t) writePosition] = input[(size_t) channel];
            }

            if (mode == (int) PerformanceFxMode::beatRepeat || mode == (int) PerformanceFxMode::stutter)
            {
                const auto targetLength = mode == (int) PerformanceFxMode::stutter ? stutterLength : divisionSamples;

                if (captureCountdown <= 0)
                {
                    captureLoop (targetLength);
                    loopRepeatTarget = repeatTarget;
                    loopActive = true;
                    captureCountdown = juce::jmax (1, loopLength * repeatTarget);
                }

                if (loopActive && loopLength > 0)
                {
                    const auto decay = std::pow (feedback, (float) loopRepeatCount);

                    for (int channel = 0; channel < channels; ++channel)
                        wet[(size_t) channel] = readLoop (channel, loopPosition) * decay;
                }
            }
            else if (mode == (int) PerformanceFxMode::microLoop)
            {
                if (! loopActive || loopLength != divisionSamples)
                {
                    captureLoop (divisionSamples);
                    loopActive = true;
                }

                if (loopLength > 0)
                    for (int channel = 0; channel < channels; ++channel)
                        wet[(size_t) channel] = readLoop (channel, loopPosition);
            }
            else if (mode == (int) PerformanceFxMode::gate)
            {
                const auto target = gatePhase < (1.0 - (double) gateAmount) ? 1.0f : 0.0f;
                gateGain += 0.0025f * (target - gateGain);

                if (gatePhase >= 1.0)
                    gatePhase -= 1.0;

                gatePhase += 1.0 / (double) juce::jmax (1, divisionSamples);

                for (int channel = 0; channel < channels; ++channel)
                    wet[(size_t) channel] = input[(size_t) channel] * gateGain;
            }
            else if (mode == (int) PerformanceFxMode::ringMod)
            {
                const auto carrier = (float) std::sin (ringPhase);
                ringPhase += juce::MathConstants<double>::twoPi * (double) ringFrequency / hostSampleRate;

                if (ringPhase > juce::MathConstants<double>::twoPi)
                    ringPhase -= juce::MathConstants<double>::twoPi;

                for (int channel = 0; channel < channels; ++channel)
                    wet[(size_t) channel] = input[(size_t) channel] * carrier;
            }
            else if (mode == (int) PerformanceFxMode::comb)
            {
                const auto delay = juce::jlimit (1, combSize - 2, divisionSamples / 4);

                for (int channel = 0; channel < channels; ++channel)
                {
                    auto readIndex = combWrite - delay;

                    while (readIndex < 0)
                        readIndex += combSize;
                    while (readIndex >= combSize)
                        readIndex -= combSize;

                    const auto delayed = comb[(size_t) channel][(size_t) readIndex];
                    combTone[(size_t) channel] += 0.35f * (delayed - combTone[(size_t) channel]);
                    wet[(size_t) channel] = combTone[(size_t) channel];
                    comb[(size_t) channel][(size_t) combWrite] = input[(size_t) channel]
                                                               + delayed * feedback;
                }
            }
            else if (mode == (int) PerformanceFxMode::halfSpeed || mode == (int) PerformanceFxMode::doubleSpeed)
            {
                if (! speedCaptured)
                    captureSpeedLoop();

                for (int channel = 0; channel < channels; ++channel)
                    wet[(size_t) channel] = readSpeedLoop (channel, speedPosition);
            }
            else
            {
                for (int channel = 0; channel < channels; ++channel)
                    wet[(size_t) channel] = input[(size_t) channel];
            }

            for (int channel = 0; channel < channels; ++channel)
            {
                if (mode != (int) PerformanceFxMode::off)
                {
                    toneState[(size_t) channel] += toneCoefficient * (wet[(size_t) channel] - toneState[(size_t) channel]);
                    wet[(size_t) channel] = toneState[(size_t) channel];
                }

                const auto output = input[(size_t) channel] * (1.0f - effectiveMix)
                                  + wet[(size_t) channel] * effectiveMix;
                buffer.setSample (channel, sample, output);
            }

            ++writePosition;
            if (writePosition >= ringSize)
                writePosition = 0;

            if (mode == (int) PerformanceFxMode::beatRepeat || mode == (int) PerformanceFxMode::stutter
                || mode == (int) PerformanceFxMode::microLoop)
            {
                if (loopActive && loopLength > 0)
                {
                    ++loopPosition;

                    if (loopPosition >= loopLength)
                    {
                        loopPosition = 0;
                        ++loopRepeatCount;

                        if (mode != (int) PerformanceFxMode::microLoop && loopRepeatCount >= loopRepeatTarget)
                            loopActive = false;
                    }
                }
            }

            if (captureCountdown > 0)
                --captureCountdown;

            if (mode == (int) PerformanceFxMode::comb)
            {
                ++combWrite;

                if (combWrite >= combSize)
                    combWrite = 0;
            }

            if (mode == (int) PerformanceFxMode::halfSpeed || mode == (int) PerformanceFxMode::doubleSpeed)
            {
                speedPosition += speed;

                while (speedPosition >= (double) speedLength)
                    speedPosition -= (double) speedLength;
            }
        }
    }
}
