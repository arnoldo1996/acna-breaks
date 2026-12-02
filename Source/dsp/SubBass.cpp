#include "SubBass.h"

#include <cmath>

namespace acna::breaks
{
    namespace
    {
        // Sixteen-step jungle bass cells. -1 is a rest, 0 is the root, 12 the octave.
        constexpr int patternCount = 8;
        constexpr int stepCount = 16;

        constexpr std::array<std::array<int, stepCount>, patternCount> patterns
        {{
            {{ 0, -1,  0, -1,  0, -1, 12, -1,  0, -1,  0,  7, -1,  0, -1, -1 }}, // SUB ROLL
            {{ 0,  0, -1,  0, -1,  7, -1,  0,  0,  0, -1,  0,  5, -1,  3, -1 }}, // REGGAE
            {{ 0, -1, -1,  0,  0, -1, 12, -1,  0, -1,  0, -1, 10, -1,  7, -1 }}, // 808 SLIDE
            {{ 0, -1,  0,  0, -1, -1,  7, -1,  0, -1,  0,  0, -1,  5, -1,  3 }}, // AMEN
            {{ 0, -1,  0, -1,  0, -1,  0, 12,  0, -1,  0, -1,  0, -1,  3,  5 }}, // DREAD
            {{ 0,  0, -1, -1,  0,  0, -1,  0, 12, -1,  0, -1,  7, -1,  5, -1 }}, // ROLLER
            {{ 0, -1,  0, -1,  0, -1,  0, -1,  0, -1,  0, -1, 12, -1,  7, -1 }}, // WOBBLE
            {{ 0, -1, -1, -1,  0, -1, -1, -1,  0, -1, -1, -1, -1, -1,  7, -1 }}  // MINIMAL
        }};

        uint32_t bassHash (uint32_t value)
        {
            value ^= value >> 16;
            value *= 0x7feb352dU;
            value ^= value >> 15;
            value *= 0x846ca68bU;
            value ^= value >> 16;
            return value;
        }
    }

    BassStep getBassStep (int pattern, int seed, int step)
    {
        BassStep result;
        const auto row = juce::jlimit (0, patternCount - 1, pattern) % patternCount;
        const auto column = ((step % stepCount) + stepCount) % stepCount;
        auto semitone = patterns[(size_t) row][(size_t) column];

        if (semitone < 0)
            return result;

        // Seed variations keep the cell recognisable while nudging its shape.
        const auto hash = bassHash ((uint32_t) (seed * 2654435761U + row * 40503U + column * 2246822519U));

        if ((hash & 31U) == 0U)
            semitone += 12;
        else if ((hash & 15U) == 1U && semitone > 0)
            semitone -= 5;
        else if ((hash & 15U) == 2U)
            semitone += 7;

        result.semitone = semitone;
        result.gate = true;
        result.accent = (column % 4 == 0) || ((hash & 7U) == 3U);
        return result;
    }

    void SubBassEngine::prepare (double newSampleRate)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
        reset();
    }

    void SubBassEngine::reset()
    {
        voices = { };
        voiceCounter = 0;
        lastOrdinal = std::numeric_limits<long long>::min();
        lastFrequency = 55.0;
    }

    void SubBassEngine::stopAll()
    {
        for (auto& voice : voices)
            voice.active = false;
    }

    int SubBassEngine::getActiveVoiceCount() const noexcept
    {
        int count = 0;

        for (const auto& voice : voices)
            count += voice.active ? 1 : 0;

        return count;
    }

    void SubBassEngine::trigger (int midiNote, float velocity, bool accent, double lengthSeconds,
                                 const BassParams& params)
    {
        Voice* voice = nullptr;

        for (auto& candidate : voices)
        {
            if (! candidate.active)
            {
                voice = &candidate;
                break;
            }
        }

        if (voice == nullptr)
        {
            voice = &voices[0];

            for (auto& candidate : voices)
                if (candidate.age < voice->age)
                    voice = &candidate;
        }

        const auto frequency = 440.0 * std::pow (2.0, (double) (midiNote - 69) / 12.0);
        const auto glideTime = 0.001 + (double) juce::jlimit (0.0f, 1.0f, params.glide) * 0.14;

        *voice = { };
        voice->active = true;
        voice->frequency = params.glide > 0.001f ? lastFrequency : frequency;
        voice->targetFrequency = frequency;
        voice->glideCoefficient = (float) (1.0 - std::exp (-1.0 / (glideTime * sampleRate)));
        voice->velocity = juce::jlimit (0.0f, 1.5f, velocity * (accent ? 1.22f : 1.0f));
        voice->accent = accent ? 1.0f : 0.0f;
        voice->attackIncrement = (float) (1.0 / juce::jmax (1.0, sampleRate * 0.004));
        voice->decayCoefficient = (float) std::exp (-1.0 / juce::jmax (1.0, sampleRate
                                                                              * juce::jlimit (0.04, 1.2, lengthSeconds * 0.62)));
        voice->age = ++voiceCounter;
        lastFrequency = frequency;
    }

    void SubBassEngine::process (juce::AudioBuffer<float>& buffer, int startSample, int numSamples,
                                 const BassParams& params, double ppqStart, double ppqPerSample)
    {
        const auto channels = buffer.getNumChannels();

        if (channels <= 0 || numSamples <= 0)
            return;

        if (! params.enabled)
        {
            lastOrdinal = std::numeric_limits<long long>::min();

            for (auto& voice : voices)
            {
                if (! voice.active)
                    continue;

                voice.envelope -= voice.envelope * 0.002f;

                if (voice.envelope < 0.0002f)
                    voice.active = false;
            }
        }

        const auto cutoff = juce::jlimit (40.0f, 6000.0f, params.cutoffHz);
        const auto cutoffCoefficient = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi
                                                        * juce::jmin (cutoff, (float) sampleRate * 0.42f)
                                                        / (float) sampleRate);
        const auto wave = juce::jlimit (0, (int) BassWave::count - 1, params.waveform);
        const auto drive = juce::jlimit (0.0f, 1.0f, params.drive);
        const auto level = juce::jlimit (0.0f, 1.0f, params.level);
        const auto stepSamples = juce::jmax (1.0, (60.0 / juce::jmax (30.0, params.bpm)) * 0.25 * sampleRate);

        for (int i = 0; i < numSamples; ++i)
        {
            if (params.enabled)
            {
                const auto ppq = ppqStart + (double) i * ppqPerSample;
                const auto ordinal = (long long) std::floor (ppq / 0.25);

                if (ordinal != lastOrdinal)
                {
                    lastOrdinal = ordinal;
                    const auto stepIndex = (int) (((ordinal % 16) + 16) % 16);
                    const auto step = getBassStep (params.pattern, params.seed, stepIndex);

                    if (step.gate)
                        trigger (params.rootNote + step.semitone, step.accent ? 1.0f : 0.78f,
                                 step.accent, stepSamples * 0.88 / sampleRate, params);
                }
            }

            float mixed = 0.0f;

            for (auto& voice : voices)
            {
                if (! voice.active)
                    continue;

                if (voice.frequency != voice.targetFrequency)
                {
                    voice.frequency += (voice.targetFrequency - voice.frequency)
                                       * (double) juce::jlimit (0.0f, 1.0f, voice.glideCoefficient);

                    if (std::abs (voice.frequency - voice.targetFrequency) < 0.01)
                        voice.frequency = voice.targetFrequency;
                }

                voice.phase += voice.frequency / sampleRate;

                while (voice.phase >= 1.0)
                    voice.phase -= 1.0;

                float oscillator = 0.0f;

                switch (wave)
                {
                    case 1:  oscillator = (float) (2.0 * std::abs (2.0 * (voice.phase - std::floor (voice.phase + 0.5))) - 1.0); break;
                    case 2:  oscillator = (float) (2.0 * voice.phase - 1.0); break;
                    case 3:  oscillator = voice.phase < 0.5 ? 1.0f : -1.0f; break;
                    case 0:
                    default: oscillator = (float) std::sin (juce::MathConstants<double>::twoPi * voice.phase); break;
                }

                const auto sub = (float) std::sin (juce::MathConstants<double>::pi * voice.phase);
                auto value = oscillator * 0.72f + sub * 0.38f;

                voice.filterState += cutoffCoefficient * (value - voice.filterState);
                value = voice.filterState;

                const auto driveAmount = juce::jlimit (0.0f, 1.0f, drive + voice.accent * 0.18f);
                const auto driveGain = 1.0f + driveAmount * 5.0f;
                value = std::tanh (value * driveGain) / std::tanh (driveGain);

                if (voice.envelope < 1.0f)
                    voice.envelope = juce::jmin (1.0f, voice.envelope + voice.attackIncrement);
                else
                {
                    voice.envelope -= voice.envelope * (1.0f - voice.decayCoefficient);

                    if (voice.envelope < 0.0003f)
                    {
                        voice.active = false;
                        continue;
                    }
                }

                mixed += value * voice.envelope * voice.velocity;
            }

            mixed *= level * 0.5f;

            for (int channel = 0; channel < channels; ++channel)
                buffer.addSample (channel, startSample + i, mixed);
        }
    }
}
