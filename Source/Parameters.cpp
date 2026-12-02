#include "Parameters.h"
#include "dsp/PerformanceFx.h"
#include "dsp/SubBass.h"
#include "dsp/VintageSampler.h"

namespace acna::breaks
{
    juce::StringArray interpolationNames()
    {
        return { "NEAREST", "LINEAR", "CUBIC" };
    }

    juce::StringArray mutationModeNames()
    {
        return { "CONTROLLED", "STRUCTURAL", "RHYTHMIC", "DESTRUCTIVE" };
    }

    juce::StringArray laneRateNames()
    {
        return { "1/2x", "1x", "3/2x", "2x" };
    }

    juce::StringArray paletteNames()
    {
        return { "LAB LIME", "VIOLET", "SIGNAL AMBER", "ICE BLUE", "CRIMSON" };
    }

    juce::StringArray delayDivisionNames()
    {
        return { "1/8", "1/4", "DOTTED 1/8", "1/2", "1 BAR" };
    }

    juce::StringArray loopModeNames()
    {
        return { "OFF", "FORWARD" };
    }
}

juce::String acna::breaks::laneParamId (int lane, const juce::String& suffix)
{
    return "lane" + juce::String (lane + 1) + "_" + suffix;
}

juce::AudioProcessorValueTreeState::ParameterLayout acna::breaks::createParameterLayout()
{
    using namespace juce;

    AudioProcessorValueTreeState::ParameterLayout layout;
    const auto id = [] (const char* name) { return ParameterID { name, 1 }; };

    const auto floatParameter = [&] (const char* name, const char* label, float minimum, float maximum,
                                     float value, float step = 0.01f)
    {
        layout.add (std::make_unique<AudioParameterFloat> (
            id (name), name, NormalisableRange<float> { minimum, maximum, step }, value,
            AudioParameterFloatAttributes().withLabel (label)));
    };

    const auto percentParameter = [&] (const char* name, float value, float minimum = 0.0f, float maximum = 100.0f)
    {
        layout.add (std::make_unique<AudioParameterFloat> (
            id (name), name, NormalisableRange<float> { minimum, maximum, 0.1f }, value,
            AudioParameterFloatAttributes()
                .withLabel ("%")
                .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; })
                .withValueFromStringFunction ([] (const String& text) { return text.getFloatValue(); })));
    };

    // ------------------------------------------------------------------
    // Transport
    // ------------------------------------------------------------------
    floatParameter ("tempo", "BPM", 60.0f, 200.0f, 174.0f, 0.1f);
    layout.add (std::make_unique<AudioParameterBool> (id ("tempoSync"), "Tempo Sync", true));
    layout.add (std::make_unique<AudioParameterBool> (id ("dawSync"), "DAW Transport Sync", true));
    layout.add (std::make_unique<AudioParameterBool> (id ("play"), "Internal Play", false));
    floatParameter ("swing", "%", 0.0f, 0.75f, 0.06f, 0.001f);
    percentParameter ("humanise", 0.0f);

    // ------------------------------------------------------------------
    // Sampler
    // ------------------------------------------------------------------
    floatParameter ("pitch", "st", -24.0f, 24.0f, 0.0f, 0.01f);
    layout.add (std::make_unique<AudioParameterChoice> (id ("interpolation"), "Interpolation", interpolationNames(), 2));
    floatParameter ("bitDepth", "bit", 4.0f, 16.0f, 16.0f, 1.0f);
    floatParameter ("srcrush", "x", 1.0f, 32.0f, 1.0f, 1.0f);
    floatParameter ("attack", "ms", 0.0f, 200.0f, 1.5f, 0.1f);
    floatParameter ("release", "ms", 5.0f, 2000.0f, 120.0f, 1.0f);
    layout.add (std::make_unique<AudioParameterChoice> (id ("loopMode"), "Loop Mode", loopModeNames(), 0));
    layout.add (std::make_unique<AudioParameterChoice> (id ("samplerModel"), "Sampler Model",
                                                       vintageModelNames(), 0));
    percentParameter ("vintageAmount", 0.0f);

    // ------------------------------------------------------------------
    // Song / jungle station
    // ------------------------------------------------------------------
    layout.add (std::make_unique<AudioParameterBool> (id ("songMode"), "Song Mode", false));

    layout.add (std::make_unique<AudioParameterBool> (id ("bassEnabled"), "Sub Bass", false));
    layout.add (std::make_unique<AudioParameterInt> (id ("bassRoot"), "Bass Root", 21, 48, 33));
    layout.add (std::make_unique<AudioParameterChoice> (id ("bassWave"), "Bass Wave", bassWaveNames(), 0));
    layout.add (std::make_unique<AudioParameterChoice> (id ("bassPattern"), "Bass Pattern", bassPatternNames(), 0));
    floatParameter ("bassCutoff", "Hz", 60.0f, 2000.0f, 240.0f, 1.0f);
    percentParameter ("bassDrive", 30.0f);
    percentParameter ("bassGlide", 12.0f);
    percentParameter ("bassLevel", 75.0f);
    layout.add (std::make_unique<AudioParameterInt> (id ("bassSeed"), "Bass Seed", 1, 9999, 174));

    // ------------------------------------------------------------------
    // Master
    // ------------------------------------------------------------------
    floatParameter ("cutoff", "Hz", 30.0f, 20000.0f, 18000.0f, 1.0f);
    floatParameter ("resonance", "%", 0.10f, 1.0f, 0.20f, 0.01f);
    percentParameter ("drive", 6.0f);
    percentParameter ("width", 100.0f, 0.0f, 200.0f);
    floatParameter ("output", "dB", -24.0f, 6.0f, -3.0f, 0.1f);
    floatParameter ("ceiling", "dBFS", -6.0f, -0.1f, -0.8f, 0.1f);

    percentParameter ("delayMix", 0.0f);
    layout.add (std::make_unique<AudioParameterChoice> (id ("delayDivision"), "Delay Division", delayDivisionNames(), 2));
    percentParameter ("delayFeedback", 30.0f, 0.0f, 85.0f);
    percentParameter ("reverbMix", 0.0f);
    percentParameter ("reverbSize", 50.0f);
    percentParameter ("reverbDamping", 50.0f);
    percentParameter ("reverbWidth", 80.0f);

    // ------------------------------------------------------------------
    // Performance FX
    // ------------------------------------------------------------------
    layout.add (std::make_unique<AudioParameterChoice> (id ("fxMode"), "Performance FX", performanceFxModeNames(), 0));
    layout.add (std::make_unique<AudioParameterChoice> (id ("fxDivision"), "FX Division", performanceFxDivisionNames(), 0));
    layout.add (std::make_unique<AudioParameterInt> (id ("fxRepeats"), "FX Repeats", 1, 12, 3));
    percentParameter ("fxMix", 60.0f);
    percentParameter ("fxFeedback", 55.0f, 0.0f, 95.0f);
    percentParameter ("fxTone", 70.0f);
    floatParameter ("fxRate", "Hz", 20.0f, 8000.0f, 220.0f, 1.0f);
    percentParameter ("fxGate", 50.0f);

    // ------------------------------------------------------------------
    // Spectral stage
    // ------------------------------------------------------------------
    percentParameter ("spectralFreeze", 0.0f);
    percentParameter ("spectralSmear", 0.0f);
    floatParameter ("spectralShift", "Hz", -4000.0f, 4000.0f, 0.0f, 1.0f);
    percentParameter ("spectralMix", 0.0f);

    // ------------------------------------------------------------------
    // Tape
    // ------------------------------------------------------------------
    percentParameter ("tapeAmount", 0.0f);
    percentParameter ("tapeDrive", 35.0f);
    percentParameter ("tapeWow", 12.0f);
    percentParameter ("tapeFlutter", 8.0f);
    percentParameter ("tapeHiss", 4.0f);
    percentParameter ("tapeBias", 10.0f);
    percentParameter ("tapeHeadBump", 20.0f);
    percentParameter ("tapeDropout", 0.0f);
    percentParameter ("tapeTone", 80.0f);
    layout.add (std::make_unique<AudioParameterInt> (id ("tapeGenerations"), "Generation Loss", 0, 4, 0));

    // ------------------------------------------------------------------
    // Mutation
    // ------------------------------------------------------------------
    layout.add (std::make_unique<AudioParameterChoice> (id ("mutationMode"), "Mutation Mode", mutationModeNames(), 0));
    percentParameter ("mutationAmount", 35.0f);
    layout.add (std::make_unique<AudioParameterInt> (id ("mutationSeed"), "Mutation Seed", 1, 999999, 174));
    layout.add (std::make_unique<AudioParameterBool> (id ("lockKick"), "Lock Kick Placement", true));
    layout.add (std::make_unique<AudioParameterBool> (id ("lockSnare"), "Lock Snare Placement", false));
    layout.add (std::make_unique<AudioParameterBool> (id ("lockPitch"), "Lock Slice Pitch", false));
    layout.add (std::make_unique<AudioParameterBool> (id ("lockSlices"), "Lock Slice Selection", false));
    layout.add (std::make_unique<AudioParameterBool> (id ("lockGroove"), "Lock Groove", false));

    // ------------------------------------------------------------------
    // Performance
    // ------------------------------------------------------------------
    layout.add (std::make_unique<AudioParameterChoice> (
        id ("patternSlot"), "Pattern Slot",
        StringArray { "01", "02", "03", "04", "05", "06", "07", "08" }, 0));
    layout.add (std::make_unique<AudioParameterBool> (id ("chainEnabled"), "Pattern Chain", false));
    percentParameter ("macro1", 0.0f);
    percentParameter ("macro2", 0.0f);
    percentParameter ("macro3", 0.0f);
    percentParameter ("macro4", 0.0f);
    percentParameter ("fillAmount", 50.0f);
    layout.add (std::make_unique<AudioParameterChoice> (id ("palette"), "Colour Palette", paletteNames(), 0));

    // ------------------------------------------------------------------
    // Sequencer lanes
    // ------------------------------------------------------------------
    constexpr std::array<int, numLanes> defaultLengths { 16, 16, 16, 16, 12, 16 };
    constexpr std::array<int, numLanes> defaultRates { 1, 1, 1, 1, 1, 1 };
    constexpr std::array<float, numLanes> defaultLevels { 0.86f, 0.80f, 0.48f, 0.72f, 0.52f, 0.42f };
    constexpr std::array<float, numLanes> defaultPans { 0.0f, 0.0f, -0.22f, 0.22f, -0.35f, 0.35f };

    for (int lane = 0; lane < numLanes; ++lane)
    {
        layout.add (std::make_unique<AudioParameterInt> (
            ParameterID { laneParamId (lane, "length"), 1 }, "Lane Length", 1, maxSteps, defaultLengths[(size_t) lane]));
        layout.add (std::make_unique<AudioParameterChoice> (
            ParameterID { laneParamId (lane, "rate"), 1 }, "Lane Rate", laneRateNames(), defaultRates[(size_t) lane]));
        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { laneParamId (lane, "level"), 1 }, "Lane Level",
            NormalisableRange<float> { 0.0f, 1.0f, 0.001f }, defaultLevels[(size_t) lane],
            AudioParameterFloatAttributes().withLabel ("level")));
        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { laneParamId (lane, "pan"), 1 }, "Lane Pan",
            NormalisableRange<float> { -1.0f, 1.0f, 0.001f }, defaultPans[(size_t) lane],
            AudioParameterFloatAttributes().withLabel ("pan")));
        layout.add (std::make_unique<AudioParameterBool> (
            ParameterID { laneParamId (lane, "mute"), 1 }, "Lane Mute", false));
    }

    return layout;
}
