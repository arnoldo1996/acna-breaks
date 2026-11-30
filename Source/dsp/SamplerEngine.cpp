#include "SamplerEngine.h"

#include <cmath>

namespace acna::breaks
{
    void SamplerEngine::prepare (double sampleRate)
    {
        hostSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
        reset();
    }

    void SamplerEngine::reset()
    {
        voices = { };
        voiceCounter = 0;
    }

    void SamplerEngine::stopAll()
    {
        for (auto& voice : voices)
        {
            if (voice.active)
            {
                voice.releasing = true;
                voice.fadeRemaining = 64;
            }
        }
    }

    int SamplerEngine::getActiveVoiceCount() const noexcept
    {
        int count = 0;
        for (const auto& voice : voices)
            count += voice.active ? 1 : 0;
        return count;
    }

    void SamplerEngine::trigger (const BreakSample& sample, int sliceIndex, float velocity,
                                 float laneGain, float lanePan, const PlaybackSettings& settings,
                                 int lane)
    {
        const auto* slice = sample.getSlice (sliceIndex);

        if (slice == nullptr || slice->mute || sample.audio == nullptr)
            return;

        const auto total = sample.length();
        const auto offset = settings.startOffset
                          + (int) ((float) juce::jmax (0, slice->end - slice->start)
                                   * juce::jlimit (0.0f, 0.98f, settings.offsetFraction));
        const auto start = juce::jlimit (0, juce::jmax (0, total - 1), slice->start + offset);
        const auto end = juce::jlimit (start + 1, total, slice->end);

        auto sliceSettings = settings;
        sliceSettings.reverse = settings.reverse != slice->reverse;
        sliceSettings.loop = settings.loop || slice->loop;
        sliceSettings.gain *= slice->gain * laneGain;

        startVoice (sample, start, end, settings.pitchSemitones + slice->pitch,
                    settings.pan + slice->pan + lanePan, sliceSettings.gain,
                    velocity, sliceSettings, lane);
    }

    void SamplerEngine::triggerWholeSample (const BreakSample& sample, float velocity,
                                            float gain, float pan, const PlaybackSettings& settings)
    {
        if (sample.audio == nullptr || sample.length() < 2)
            return;

        auto wholeSettings = settings;
        wholeSettings.reverse = false;
        wholeSettings.loop = false;

        startVoice (sample, 0, sample.length(), settings.pitchSemitones,
                    pan, gain, velocity, wholeSettings, -1);
    }

    void SamplerEngine::startVoice (const BreakSample& sample, int start, int end,
                                    float pitchSemitones, float pan, float gain,
                                    float velocity, const PlaybackSettings& settings, int lane)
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

        const auto pitch = pitchSemitones;
        const auto ratio = std::pow (2.0, (double) pitch / 12.0)
                         * sample.sourceSampleRate / hostSampleRate;
        const auto limitedPan = juce::jlimit (-1.0f, 1.0f, pan);
        const auto angle = (limitedPan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;

        *voice = { };
        voice->active = true;
        voice->audio = sample.audio;
        voice->generation = sample.generation;
        voice->lane = lane;
        voice->start = start;
        voice->end = end;
        voice->reverse = settings.reverse;
        voice->loop = settings.loop;
        voice->position = settings.reverse ? (double) (end - 1) : (double) start;
        voice->increment = settings.reverse ? -ratio : ratio;
        voice->velocity = juce::jlimit (0.0f, 1.0f, velocity);
        voice->laneGain = 1.0f;
        voice->gainLeft = std::cos (angle) * gain;
        voice->gainRight = std::sin (angle) * gain;
        voice->envelope = 0.0f;
        voice->envelopeIncrement = 1.0f / (float) juce::jmax (1, settings.attackSamples);
        voice->releaseDecrement = 1.0f / (float) juce::jmax (1, settings.releaseSamples);
        voice->bitDepth = juce::jlimit (1, 24, settings.bitDepth);
        voice->crush = juce::jlimit (1, 64, settings.crush);
        voice->interpolation = settings.interpolation;
        voice->age = ++voiceCounter;
        voice->delayRemaining = juce::jmax (0, settings.delaySamples);

        const auto cutoff = 20000.0f * std::pow (0.02f, juce::jlimit (0.0f, 1.0f, settings.filterAmount));
        voice->filterCoefficient = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi
                                                    * juce::jmin (cutoff, (float) hostSampleRate * 0.45f)
                                                    / (float) hostSampleRate);
    }

    void SamplerEngine::stopLane (int lane)
    {
        for (auto& voice : voices)
        {
            if (voice.active && voice.lane == lane)
            {
                voice.releasing = true;
                voice.fadeRemaining = juce::jmax (voice.fadeRemaining, 64);
            }
        }
    }

    float SamplerEngine::readInterpolated (const Voice& voice, int channel, double position) const
    {
        if (voice.audio == nullptr)
            return 0.0f;

        const auto total = voice.audio->getNumSamples();
        const auto sourceChannel = juce::jlimit (0, voice.audio->getNumChannels() - 1, channel);
        const auto index = (int) std::floor (position);
        const auto fraction = (float) (position - (double) index);
        const auto read = [&] (int offset)
        {
            const auto sampleIndex = juce::jlimit (voice.start, juce::jmax (voice.start, voice.end - 1), index + offset);
            return voice.audio->getSample (sourceChannel, juce::jlimit (0, total - 1, sampleIndex));
        };

        switch (voice.interpolation)
        {
            case Interpolation::nearest:
                return read (0);

            case Interpolation::linear:
            {
                const auto a = read (0);
                const auto b = read (1);
                return a + (b - a) * fraction;
            }

            case Interpolation::cubic:
            default:
            {
                const auto y0 = read (-1);
                const auto y1 = read (0);
                const auto y2 = read (1);
                const auto y3 = read (2);
                const auto a0 = -0.5f * y0 + 1.5f * y1 - 1.5f * y2 + 0.5f * y3;
                const auto a1 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
                const auto a2 = -0.5f * y0 + 0.5f * y2;
                return ((a0 * fraction + a1) * fraction + a2) * fraction + y1;
            }
        }
    }

    void SamplerEngine::renderVoice (Voice& voice, juce::AudioBuffer<float>& output,
                                     int startSample, int numSamples)
    {
        if (! voice.active)
            return;

        if (voice.audio == nullptr)
        {
            voice.active = false;
            return;
        }

        const auto levels = (float) (1 << juce::jlimit (1, 24, voice.bitDepth));
        const auto outputChannels = output.getNumChannels();

        for (int i = 0; i < numSamples && voice.active; ++i)
        {
            if (voice.delayRemaining > 0)
            {
                --voice.delayRemaining;
                continue;
            }

            if (voice.holdCounter == 0)
            {
                if (voice.position >= (double) voice.end || voice.position < (double) voice.start)
                {
                    if (voice.loop)
                    {
                        const auto span = (double) juce::jmax (1, voice.end - voice.start);
                        while (voice.position >= (double) voice.end) voice.position -= span;
                        while (voice.position < (double) voice.start) voice.position += span;
                    }
                    else
                    {
                        if (voice.fadeRemaining == 0)
                            voice.fadeRemaining = 48;

                        voice.position = juce::jlimit ((double) voice.start, (double) juce::jmax (voice.start, voice.end - 1),
                                                       voice.position);
                    }
                }

                voice.heldLeft = std::round (readInterpolated (voice, 0, voice.position) * levels) / levels;
                voice.heldRight = std::round (readInterpolated (voice, 1, voice.position) * levels) / levels;
                voice.position += voice.increment * (double) voice.crush;

                if (voice.filterCoefficient < 0.999f)
                {
                    voice.filterStateL += voice.filterCoefficient * (voice.heldLeft - voice.filterStateL);
                    voice.filterStateR += voice.filterCoefficient * (voice.heldRight - voice.filterStateR);
                    voice.heldLeft = voice.filterStateL;
                    voice.heldRight = voice.filterStateR;
                }
            }

            voice.holdCounter = (voice.holdCounter + 1) % voice.crush;

            if (voice.envelope < 1.0f && ! voice.releasing)
                voice.envelope = juce::jmin (1.0f, voice.envelope + voice.envelopeIncrement);
            else if (voice.releasing)
            {
                voice.envelope -= voice.releaseDecrement;
                if (voice.envelope <= 0.0f)
                {
                    voice.active = false;
                    break;
                }
            }

            auto fade = 1.0f;

            if (voice.fadeRemaining > 0)
            {
                fade = (float) voice.fadeRemaining / 48.0f;
                --voice.fadeRemaining;

                if (voice.fadeRemaining <= 0)
                {
                    voice.active = false;
                    break;
                }
            }

            const auto gain = voice.envelope * voice.velocity * voice.laneGain * fade;

            if (outputChannels > 0)
                output.addSample (0, startSample + i, voice.heldLeft * gain * voice.gainLeft);
            if (outputChannels > 1)
                output.addSample (1, startSample + i, voice.heldRight * gain * voice.gainRight);
        }
    }

    void SamplerEngine::render (juce::AudioBuffer<float>& output, const BreakSample* sample,
                                int startSample, int numSamples, int expectedGeneration)
    {
        if (sample == nullptr || sample->generation != expectedGeneration)
        {
            for (auto& voice : voices)
                if (voice.active)
                    voice.active = false;
            return;
        }

        for (auto& voice : voices)
            renderVoice (voice, output, startSample, numSamples);
    }
}
