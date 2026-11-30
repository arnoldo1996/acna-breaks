#pragma once

#include <JuceHeader.h>

namespace acna::breaks
{
    inline constexpr int numLanes = 6;
    inline constexpr int numPatterns = 8;
    inline constexpr int maxSteps = 32;
    inline constexpr int maxSlices = 64;

    juce::String laneParamId (int lane, const juce::String& suffix);

    juce::StringArray interpolationNames();
    juce::StringArray mutationModeNames();
    juce::StringArray laneRateNames();
    juce::StringArray paletteNames();
    juce::StringArray delayDivisionNames();
    juce::StringArray loopModeNames();

    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
}
