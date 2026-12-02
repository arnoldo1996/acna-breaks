#pragma once

#include <JuceHeader.h>

#include <cmath>

namespace acna::breaks
{
    /** Classic hardware sampler characters.

        Each profile describes the conversion stage of a legendary machine: its
        word length, working sample rate, bandwidth limiting and the gentle
        console/anti-alias colour that makes the source sound like it was
        printed through that box. They are applied per voice so pitched slices
        degrade exactly like the original hardware.
    */
    enum class VintageModel
    {
        clean = 0,
        sp1200,
        mpc60,
        s950,
        sp12,
        eps,
        sk1,
        fairlight,
        eightBit,
        twelveBit,
        s1000,
        emax,
        emulatorII,
        fz1,
        s50,
        dss1,
        mirage,
        prophet2000,
        count
    };

    struct VintageProfile
    {
        const char* name;
        const char* shortName;
        const char* note;
        float bits = 16.0f;
        float sampleRateHz = 44100.0f;
        float inputCutoffHz = 18000.0f;
        float outputCutoffHz = 18000.0f;
        float drive = 0.0f;
        float noise = 0.0f;
        bool nearest = false;
    };

    inline const VintageProfile& vintageProfile (int model) noexcept
    {
        static const VintageProfile profiles[] =
        {
            { "CLEAN / NO MODEL", "CLEAN", "Full-resolution modern playback.", 16.0f, 44100.0f, 20000.0f, 20000.0f, 0.00f, 0.0f, false },
            { "AKAI SP-1200", "SP1200", "12-bit, 26.04 kHz, gritty drum-machine punch.", 12.0f, 26040.0f, 10500.0f, 9800.0f, 0.22f, 0.0006f, true },
            { "AKAI MPC60", "MPC60", "12-bit, 40 kHz, warm swing-box fidelity.", 12.0f, 40000.0f, 15000.0f, 14500.0f, 0.14f, 0.0004f, false },
            { "AKAI S950", "S950", "12-bit, 32 kHz, the jungle workhorse.", 12.0f, 32000.0f, 12500.0f, 12000.0f, 0.18f, 0.0005f, false },
            { "EMU SP-12", "SP12", "12-bit, 26.04 kHz, fat and slightly dulled.", 12.0f, 26040.0f, 9500.0f, 8600.0f, 0.26f, 0.0007f, true },
            { "ENSONIQ EPS", "EPS", "13-bit, 52 kHz, early digital sheen.", 13.0f, 52000.0f, 18000.0f, 17500.0f, 0.10f, 0.0003f, false },
            { "CASIO SK-1", "SK1", "8-bit, 9.6 kHz, toy-sampler lo-fi.", 8.0f, 9600.0f, 3800.0f, 3400.0f, 0.30f, 0.0012f, true },
            { "FAIRLIGHT CMI", "FAIRLIGHT", "8-bit, 24 kHz, Page-R sample grit.", 8.0f, 24000.0f, 8000.0f, 7200.0f, 0.34f, 0.0009f, true },
            { "8-BIT CRUSH", "8BIT", "Generic 8-bit / 11 kHz telephone grit.", 8.0f, 11025.0f, 4800.0f, 4400.0f, 0.26f, 0.0010f, true },
            { "12-BIT CLASSIC", "12BIT", "Generic 12-bit / 22 kHz early-digital tone.", 12.0f, 22050.0f, 9000.0f, 8600.0f, 0.18f, 0.0005f, false },
            { "AKAI S1000", "S1000", "16-bit, 44.1 kHz, the clean jungle sampler.", 16.0f, 44100.0f, 19000.0f, 18000.0f, 0.07f, 0.0002f, false },
            { "EMU EMAX", "EMAX", "12-bit, 27.7 kHz, warm E-mu grit.", 12.0f, 27700.0f, 11000.0f, 10400.0f, 0.20f, 0.0006f, false },
            { "EMU EMULATOR II", "EMUII", "8-bit, 26 kHz, Peter Gabriel-era bite.", 8.0f, 26000.0f, 8200.0f, 7600.0f, 0.28f, 0.0009f, true },
            { "CASIO FZ-1", "FZ1", "16-bit, 36 kHz, bright early CD-era sampler.", 16.0f, 36400.0f, 16000.0f, 15500.0f, 0.09f, 0.0003f, false },
            { "ROLAND S-50", "S50", "12-bit, 30 kHz, distinctive Roland crunch.", 12.0f, 30000.0f, 11500.0f, 11000.0f, 0.17f, 0.0005f, false },
            { "KORG DSS-1", "DSS1", "12-bit, 32 kHz, warm hybrid-sampler tone.", 12.0f, 32000.0f, 11000.0f, 10500.0f, 0.19f, 0.0005f, false },
            { "ENSONIQ MIRAGE", "MIRAGE", "8-bit, 22 kHz, masked-EPROM grit.", 8.0f, 22050.0f, 7800.0f, 7000.0f, 0.30f, 0.0010f, true },
            { "PROPHET 2000", "P2000", "12-bit, 23.4 kHz, Sequential warmth.", 12.0f, 23400.0f, 8500.0f, 8000.0f, 0.21f, 0.0006f, true }
        };

        const auto index = juce::jlimit (0, (int) VintageModel::count - 1, model);
        return profiles[index];
    }

    inline juce::StringArray vintageModelNames()
    {
        juce::StringArray names;

        for (int model = 0; model < (int) VintageModel::count; ++model)
            names.add (vintageProfile (model).name);

        return names;
    }

    inline juce::String vintageModelShortName (int model)
    {
        return vintageProfile (model).shortName;
    }

    /** Prints the selected sampler character into an audio buffer in place.

        This is the destructive "print through the sampler" pass used by the
        slice workbench and the model card.
    */
    inline void printVintageModel (juce::AudioBuffer<float>& buffer, double sourceRate,
                                   int model, float amount)
    {
        if (model <= 0 || amount <= 0.0001f || sourceRate <= 0.0)
            return;

        const auto& profile = vintageProfile (model);
        const auto mix = juce::jlimit (0.0f, 1.0f, amount);
        const auto effectiveBits = 24.0f - (24.0f - profile.bits) * mix;
        const auto effectiveRate = sourceRate + ((double) profile.sampleRateHz - sourceRate) * (double) mix;
        const auto holdRatio = juce::jlimit (0.02f, 1.0f, (float) (effectiveRate / sourceRate));

        const auto inputCutoff = juce::jlimit (40.0f, (float) sourceRate * 0.45f,
                                               juce::jmin ((float) sourceRate * 0.45f, profile.inputCutoffHz)
                                                   * mix + (float) sourceRate * 0.45f * (1.0f - mix));
        const auto outputCutoff = juce::jlimit (40.0f, (float) sourceRate * 0.45f,
                                                juce::jmin ((float) sourceRate * 0.45f, profile.outputCutoffHz)
                                                    * mix + (float) sourceRate * 0.45f * (1.0f - mix));

        const auto inputCoefficient = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi
                                                       * inputCutoff / (float) sourceRate);
        const auto outputCoefficient = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi
                                                        * outputCutoff / (float) sourceRate);
        const auto levels = std::pow (2.0f, juce::jlimit (4.0f, 24.0f, effectiveBits) - 1.0f);
        const auto drive = juce::jlimit (0.0f, 1.0f, profile.drive * mix);
        const auto driveGain = 1.0f + drive * 4.0f;
        const auto noise = profile.noise * mix;

        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        {
            auto* data = buffer.getWritePointer (channel);
            float inputState = 0.0f;
            float outputState = 0.0f;
            float held = 0.0f;
            float phase = 1.0f;
            uint32_t noiseState = 0x1234567U + (uint32_t) channel * 0x9e3779b9U;

            for (int index = 0; index < buffer.getNumSamples(); ++index)
            {
                phase += holdRatio;

                if (phase >= 1.0f)
                {
                    phase -= 1.0f;
                    inputState += inputCoefficient * (data[index] - inputState);
                    held = inputState;
                }

                held = std::round (held * levels) / levels;

                noiseState = noiseState * 1664525U + 1013904223U;
                const auto noiseValue = ((float) (noiseState >> 8) / 8388608.0f - 1.0f) * noise;
                held += noiseValue;

                if (driveGain > 1.001f)
                    held = std::tanh (held * driveGain) / std::tanh (driveGain);

                outputState += outputCoefficient * (held - outputState);
                data[index] = outputState;
            }
        }
    }
}
