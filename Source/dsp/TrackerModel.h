#pragma once

#include "BreakSample.h"
#include "../Parameters.h"

#include <array>
#include <atomic>
#include <vector>

namespace acna::breaks
{
    enum class TrackerCommand
    {
        none = 0,
        retrigger,
        offset,
        reverse,
        pitch,
        volume,
        cut,
        delay,
        probability,
        roll,
        filter,
        pan,
        ratchet
    };

    struct PatternEvent
    {
        int note = -1;                 // slice index, -1 = empty
        int velocity = 0;              // 0..127
        TrackerCommand command = TrackerCommand::none;
        int value = 0;                 // 0..255, command dependent
        int probability = 100;         // 0..100
        int micro = 0;                 // -100..100, percent of a step

        bool isEmpty() const noexcept { return note < 0 || velocity <= 0; }
    };

    struct LaneData
    {
        int length = 16;
        std::array<PatternEvent, maxSteps> steps { };
    };

    struct PatternData
    {
        std::array<LaneData, numLanes> lanes { };
    };

    struct GenerationLocks
    {
        bool kick = true;
        bool snare = false;
        bool pitch = false;
        bool slices = false;
        bool groove = false;
    };

    juce::String trackerCommandCode (TrackerCommand);
    juce::String trackerCommandName (TrackerCommand);
    TrackerCommand trackerCommandFromCode (const juce::String&);

    class PatternBank
    {
    public:
        PatternBank();

        PatternEvent getEvent (int pattern, int lane, int step) const;
        void setEvent (int pattern, int lane, int step, const PatternEvent& event);
        void clearEvent (int pattern, int lane, int step);

        int getLaneLength (int pattern, int lane) const;
        void setLaneLength (int pattern, int lane, int length);

        PatternData capture (int pattern) const;
        void apply (int pattern, const PatternData& data);
        void clearPattern (int pattern);
        void clearAll();
        void seedBasic (const BreakSample& sample);

        void generate (int pattern, const BreakSample& sample, const GenerationLocks& locks,
                       int mode, float amount, int seed);
        void mutate (int pattern, const BreakSample& sample, const GenerationLocks& locks,
                     float amount, int seed);
        void fill (int pattern, const BreakSample& sample, float amount, int seed);

        juce::ValueTree toValueTree() const;
        void fromValueTree (const juce::ValueTree&);

    private:
        struct AtomicEvent
        {
            std::atomic<int> note { -1 };
            std::atomic<int> velocity { 0 };
            std::atomic<int> command { 0 };
            std::atomic<int> value { 0 };
            std::atomic<int> probability { 100 };
            std::atomic<int> micro { 0 };
        };

        struct AtomicLane
        {
            std::array<AtomicEvent, maxSteps> steps;
            std::atomic<int> length { 16 };
        };

        struct AtomicPattern
        {
            std::array<AtomicLane, numLanes> lanes;
        };

        std::array<AtomicPattern, numPatterns> bank;

        void writeEvent (int pattern, int lane, int step, const PatternEvent&);
        void clearLane (PatternData& data, int lane) const;
        static void ensureLaneLength (PatternData& data, int lane, int length);
    };
}
