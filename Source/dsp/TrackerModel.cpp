#include "TrackerModel.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace acna::breaks
{
    namespace
    {
        uint32_t hash32 (uint32_t value)
        {
            value ^= value >> 16;
            value *= 0x7feb352dU;
            value ^= value >> 15;
            value *= 0x846ca68bU;
            value ^= value >> 16;
            return value;
        }

        uint32_t eventHash (int seed, int pattern, int lane, int step, int salt = 0)
        {
            auto value = hash32 ((uint32_t) (seed + 0x9e3779b9));
            value = hash32 (value ^ (uint32_t) (pattern * 73856093));
            value = hash32 (value ^ (uint32_t) (lane * 19349663));
            value = hash32 (value ^ (uint32_t) (step * 83492791));
            return hash32 (value ^ (uint32_t) salt);
        }

        struct RoleIndex
        {
            std::vector<int> kicks, snares, hats, percussion, all;

            void build (const BreakSample& sample)
            {
                all.clear();
                kicks.clear();
                snares.clear();
                hats.clear();
                percussion.clear();

                for (int i = 0; i < sample.numSlices(); ++i)
                {
                    const auto* slice = sample.getSlice (i);
                    if (slice == nullptr)
                        continue;

                    all.push_back (i);

                    switch (slice->role)
                    {
                        case SliceRole::kick:       kicks.push_back (i); break;
                        case SliceRole::snare:      snares.push_back (i); break;
                        case SliceRole::hat:        hats.push_back (i); break;
                        case SliceRole::percussion:
                        case SliceRole::texture:    percussion.push_back (i); break;
                    }
                }

                if (kicks.empty()) kicks = all;
                if (snares.empty()) snares = percussion.empty() ? all : percussion;
                if (hats.empty()) hats = percussion.empty() ? all : percussion;
                if (percussion.empty()) percussion = all;
            }

            int pick (juce::Random& random, const std::vector<int>& preferred, const std::vector<int>& fallback) const
            {
                const auto& list = preferred.empty() ? (fallback.empty() ? all : fallback) : preferred;
                if (list.empty())
                    return -1;
                return list[(size_t) random.nextInt ((int) list.size())];
            }
        };

        int chooseAmount (juce::Random& random, float chance)
        {
            return random.nextFloat() < juce::jlimit (0.0f, 1.0f, chance) ? 1 : 0;
        }

        void put (PatternData& data, int lane, int step, int note, int velocity,
                  TrackerCommand command = TrackerCommand::none, int value = 0,
                  int probability = 100, int micro = 0)
        {
            if (! juce::isPositiveAndBelow (lane, numLanes)
                || ! juce::isPositiveAndBelow (step, maxSteps))
                return;

            auto& event = data.lanes[(size_t) lane].steps[(size_t) step];
            event.note = note;
            event.velocity = juce::jlimit (1, 127, velocity);
            event.command = command;
            event.value = juce::jlimit (0, 255, value);
            event.probability = juce::jlimit (0, 100, probability);
            event.micro = juce::jlimit (-100, 100, micro);
        }
    }

    juce::String trackerCommandCode (TrackerCommand command)
    {
        switch (command)
        {
            case TrackerCommand::none:      return "---";
            case TrackerCommand::retrigger: return "RTG";
            case TrackerCommand::offset:    return "OFS";
            case TrackerCommand::reverse:   return "REV";
            case TrackerCommand::pitch:     return "PIT";
            case TrackerCommand::volume:    return "VOL";
            case TrackerCommand::cut:       return "CUT";
            case TrackerCommand::delay:     return "DLY";
            case TrackerCommand::probability: return "PRB";
            case TrackerCommand::roll:      return "ROL";
            case TrackerCommand::filter:    return "FLT";
            case TrackerCommand::pan:       return "PAN";
            case TrackerCommand::ratchet:   return "RTC";
        }

        return "---";
    }

    juce::String trackerCommandName (TrackerCommand command)
    {
        switch (command)
        {
            case TrackerCommand::none:      return "NONE";
            case TrackerCommand::retrigger: return "RETRIGGER";
            case TrackerCommand::offset:    return "SAMPLE OFFSET";
            case TrackerCommand::reverse:   return "REVERSE";
            case TrackerCommand::pitch:     return "PITCH";
            case TrackerCommand::volume:    return "VOLUME";
            case TrackerCommand::cut:       return "CUT";
            case TrackerCommand::delay:     return "DELAY";
            case TrackerCommand::probability: return "PROBABILITY";
            case TrackerCommand::roll:      return "ROLL";
            case TrackerCommand::filter:    return "FILTER";
            case TrackerCommand::pan:       return "PAN";
            case TrackerCommand::ratchet:   return "RATCHET";
        }

        return "NONE";
    }

    TrackerCommand trackerCommandFromCode (const juce::String& code)
    {
        for (int i = 0; i <= (int) TrackerCommand::ratchet; ++i)
            if (trackerCommandCode ((TrackerCommand) i).equalsIgnoreCase (code))
                return (TrackerCommand) i;
        return TrackerCommand::none;
    }

    //==============================================================================
    PatternBank::PatternBank()
    {
        for (int pattern = 0; pattern < numPatterns; ++pattern)
            for (int lane = 0; lane < numLanes; ++lane)
                bank[(size_t) pattern].lanes[(size_t) lane].length.store (16);

        // Musical starting defaults for pattern 1.
        for (int lane = 0; lane < numLanes; ++lane)
            bank[0].lanes[(size_t) lane].length.store (lane == 4 ? 12 : 16);

        for (int step = 0; step < 16; ++step)
        {
            PatternEvent event;
            event.note = step;
            event.velocity = step % 4 == 0 ? 118 : 92;
            setEvent (0, 0, step, event);
        }
    }

    PatternEvent PatternBank::getEvent (int pattern, int lane, int step) const
    {
        PatternEvent event;

        if (! juce::isPositiveAndBelow (pattern, numPatterns)
            || ! juce::isPositiveAndBelow (lane, numLanes)
            || ! juce::isPositiveAndBelow (step, maxSteps))
            return event;

        const auto& cell = bank[(size_t) pattern].lanes[(size_t) lane].steps[(size_t) step];
        event.note = cell.note.load (std::memory_order_relaxed);
        event.velocity = cell.velocity.load (std::memory_order_relaxed);
        event.command = (TrackerCommand) cell.command.load (std::memory_order_relaxed);
        event.value = cell.value.load (std::memory_order_relaxed);
        event.probability = cell.probability.load (std::memory_order_relaxed);
        event.micro = cell.micro.load (std::memory_order_relaxed);
        return event;
    }

    void PatternBank::writeEvent (int pattern, int lane, int step, const PatternEvent& event)
    {
        auto& cell = bank[(size_t) pattern].lanes[(size_t) lane].steps[(size_t) step];
        cell.note.store (event.note, std::memory_order_relaxed);
        cell.velocity.store (juce::jlimit (0, 127, event.velocity), std::memory_order_relaxed);
        cell.command.store ((int) event.command, std::memory_order_relaxed);
        cell.value.store (juce::jlimit (0, 255, event.value), std::memory_order_relaxed);
        cell.probability.store (juce::jlimit (0, 100, event.probability), std::memory_order_relaxed);
        cell.micro.store (juce::jlimit (-100, 100, event.micro), std::memory_order_relaxed);
    }

    void PatternBank::setEvent (int pattern, int lane, int step, const PatternEvent& event)
    {
        if (! juce::isPositiveAndBelow (pattern, numPatterns)
            || ! juce::isPositiveAndBelow (lane, numLanes)
            || ! juce::isPositiveAndBelow (step, maxSteps))
            return;

        writeEvent (pattern, lane, step, event);
    }

    void PatternBank::clearEvent (int pattern, int lane, int step)
    {
        setEvent (pattern, lane, step, { });
    }

    int PatternBank::getLaneLength (int pattern, int lane) const
    {
        if (! juce::isPositiveAndBelow (pattern, numPatterns)
            || ! juce::isPositiveAndBelow (lane, numLanes))
            return 16;

        return juce::jlimit (1, maxSteps, bank[(size_t) pattern].lanes[(size_t) lane].length.load (std::memory_order_relaxed));
    }

    void PatternBank::setLaneLength (int pattern, int lane, int length)
    {
        if (! juce::isPositiveAndBelow (pattern, numPatterns)
            || ! juce::isPositiveAndBelow (lane, numLanes))
            return;

        bank[(size_t) pattern].lanes[(size_t) lane].length.store (juce::jlimit (1, maxSteps, length));
    }

    PatternData PatternBank::capture (int pattern) const
    {
        PatternData data;

        if (! juce::isPositiveAndBelow (pattern, numPatterns))
            return data;

        for (int lane = 0; lane < numLanes; ++lane)
        {
            data.lanes[(size_t) lane].length = getLaneLength (pattern, lane);

            for (int step = 0; step < maxSteps; ++step)
                data.lanes[(size_t) lane].steps[(size_t) step] = getEvent (pattern, lane, step);
        }

        return data;
    }

    void PatternBank::apply (int pattern, const PatternData& data)
    {
        if (! juce::isPositiveAndBelow (pattern, numPatterns))
            return;

        for (int lane = 0; lane < numLanes; ++lane)
        {
            setLaneLength (pattern, lane, data.lanes[(size_t) lane].length);

            for (int step = 0; step < maxSteps; ++step)
                writeEvent (pattern, lane, step, data.lanes[(size_t) lane].steps[(size_t) step]);
        }
    }

    void PatternBank::clearPattern (int pattern)
    {
        if (! juce::isPositiveAndBelow (pattern, numPatterns))
            return;

        for (int lane = 0; lane < numLanes; ++lane)
            for (int step = 0; step < maxSteps; ++step)
                writeEvent (pattern, lane, step, { });
    }

    void PatternBank::clearAll()
    {
        for (int pattern = 0; pattern < numPatterns; ++pattern)
        {
            clearPattern (pattern);

            for (int lane = 0; lane < numLanes; ++lane)
                setLaneLength (pattern, lane, lane == 4 ? 12 : 16);
        }
    }

    void PatternBank::seedBasic (const BreakSample& sample)
    {
        if (sample.isEmpty())
            return;

        RoleIndex roles;
        roles.build (sample);

        PatternData data;
        juce::Random random (0x5eed1234);

        for (int lane = 0; lane < numLanes; ++lane)
        {
            clearLane (data, lane);
            ensureLaneLength (data, lane, lane == 4 ? 12 : 16);
        }

        const auto kick = [&] { return roles.pick (random, roles.kicks, roles.all); };
        const auto snare = [&] { return roles.pick (random, roles.snares, roles.all); };
        const auto hat = [&] { return roles.pick (random, roles.hats, roles.percussion); };

        // CH02 CHOPS: a playing breakbeat skeleton.
        put (data, 1, 0, kick(), 120);
        put (data, 1, 4, snare(), 112);
        put (data, 1, 8, kick(), 116);
        put (data, 1, 10, kick(), 98);
        put (data, 1, 12, snare(), 118);
        put (data, 1, 14, snare(), 86);

        // CH03 GHOST: low-velocity ghost snares.
        for (int step : { 3, 7, 11, 15 })
            put (data, 2, step, snare(), 26 + random.nextInt (22),
                 TrackerCommand::none, 0, 62 + random.nextInt (26),
                 random.nextInt ({ -14, 15 }));

        // CH04 AMEN: a couple of rolls into the next bar.
        put (data, 3, 6, snare(), 74, TrackerCommand::ratchet, 3);
        put (data, 3, 14, snare(), 82, TrackerCommand::retrigger, 2);
        put (data, 3, 15, hat(), 52);

        // CH05 PERC: eighth-note hats.
        for (int step = 0; step < 12; step += 2)
            put (data, 4, step, hat(), 46 + random.nextInt (18), TrackerCommand::none,
                 0, 90 + random.nextInt (11), random.nextInt ({ -8, 9 }));

        // CH06 GLITCH stays empty by default so the first pattern is musical.
        apply (0, data);
    }

    void PatternBank::clearLane (PatternData& data, int lane) const
    {
        for (auto& event : data.lanes[(size_t) lane].steps)
            event = { };
    }

    void PatternBank::ensureLaneLength (PatternData& data, int lane, int length)
    {
        data.lanes[(size_t) lane].length = juce::jlimit (1, maxSteps, length);
    }

    //==============================================================================
    void PatternBank::generate (int pattern, const BreakSample& sample, const GenerationLocks& locks,
                                int mode, float amount, int seed)
    {
        if (! juce::isPositiveAndBelow (pattern, numPatterns) || sample.isEmpty())
            return;

        RoleIndex roles;
        roles.build (sample);

        const auto slices = sample.numSlices();
        const auto& dna = sample.dna;
        const auto previous = capture (pattern);
        const auto density = juce::jlimit (0.0f, 1.0f, amount);
        const auto destructive = mode == 3;

        PatternData next = previous;
        for (int lane = 0; lane < numLanes; ++lane)
        {
            clearLane (next, lane);
            ensureLaneLength (next, lane, previous.lanes[(size_t) lane].length);
        }

        juce::Random random (juce::jmax (1, seed) * 7919 + pattern * 104729 + 17);

        // --------------------------------------------------------------
        // CH 01 - ORIGINAL BREAK
        // --------------------------------------------------------------
        if (locks.groove)
            next.lanes[0] = previous.lanes[0];
        else
        {
            const auto laneLength = next.lanes[0].length;
            for (int step = 0; step < laneLength; ++step)
            {
                const auto grid = step % 16;
                const auto accent = dna.accent[(size_t) grid] > 0.01f ? dna.accent[(size_t) grid] : 0.72f;
                auto velocity = (int) juce::jlimit (40.0f, 124.0f, 50.0f + accent * 74.0f);
                velocity -= random.nextInt ({ 0, 8 });

                const auto note = slices > 0 ? step % slices : -1;
                if (note >= 0)
                    put (next, 0, step, note, velocity, TrackerCommand::none, 0, 100,
                         random.nextInt ({ -4, 5 }));
            }

            if (locks.kick)
                for (int step = 0; step < laneLength; ++step)
                    if (dna.kickMask[(size_t) (step % 16)] != 0)
                        put (next, 0, step, roles.pick (random, roles.kicks, roles.all), 118);

            if (locks.snare)
                for (int step = 0; step < laneLength; ++step)
                    if (dna.snareMask[(size_t) (step % 16)] != 0)
                        put (next, 0, step, roles.pick (random, roles.snares, roles.all), 108);
        }

        // --------------------------------------------------------------
        // CH 02 - REARRANGED CHOPS
        // --------------------------------------------------------------
        {
            const auto laneLength = next.lanes[1].length;
            for (int step = 0; step < laneLength; ++step)
            {
                const auto grid = step % 16;
                const auto isKick = dna.kickMask[(size_t) grid] != 0;
                const auto isSnare = dna.snareMask[(size_t) grid] != 0;
                const auto isHat = dna.hatMask[(size_t) grid] != 0;

                const auto chance = mode == 1 ? 0.72f : (mode == 2 ? 0.46f : 0.58f);
                if (! (isKick || isSnare) && ! chooseAmount (random, chance * (0.55f + density * 0.45f)))
                    continue;

                int note = -1;
                if (isKick) note = roles.pick (random, roles.kicks, roles.all);
                else if (isSnare) note = roles.pick (random, roles.snares, roles.all);
                else if (isHat) note = roles.pick (random, roles.hats, roles.all);
                else note = roles.pick (random, roles.hats, roles.percussion);

                if (note < 0)
                    continue;

                auto event = PatternEvent { };
                event.note = note;
                event.velocity = isKick ? 116 : (isSnare ? 104 : 74);
                event.velocity += random.nextInt ({ -10, 11 });
                event.probability = mode == 3 ? 70 + random.nextInt (31) : 100;
                event.micro = random.nextInt ({ -6, 7 });

                if (mode == 3 || (mode == 2 && chooseAmount (random, 0.28f)))
                {
                    event.command = chooseAmount (random, 0.5f) ? TrackerCommand::retrigger : TrackerCommand::ratchet;
                    event.value = random.nextInt ({ 2, 7 });
                }

                next.lanes[1].steps[(size_t) step] = event;
            }
        }

        // --------------------------------------------------------------
        // CH 03 - GHOST SNARES
        // --------------------------------------------------------------
        {
            const auto laneLength = next.lanes[2].length;
            const auto ghostChance = 0.12f + density * (mode == 2 ? 0.68f : 0.42f);

            for (int step = 0; step < laneLength; ++step)
            {
                if (! chooseAmount (random, ghostChance))
                    continue;

                auto event = PatternEvent { };
                event.note = roles.pick (random, roles.snares, roles.hats);
                event.velocity = 18 + random.nextInt (46);
                event.probability = 48 + random.nextInt (49);
                event.micro = random.nextInt ({ -22, 23 });
                event.command = chooseAmount (random, 0.30f) ? TrackerCommand::roll : TrackerCommand::none;
                event.value = event.command == TrackerCommand::roll ? random.nextInt ({ 2, 5 }) : 0;
                next.lanes[2].steps[(size_t) step] = event;
            }
        }

        // --------------------------------------------------------------
        // CH 04 - AMEN VARIATIONS
        // --------------------------------------------------------------
        {
            const auto laneLength = next.lanes[3].length;
            const auto densityChance = 0.38f + density * 0.52f;

            for (int step = 0; step < laneLength; ++step)
            {
                if (step % 2 == 0 && ! chooseAmount (random, 0.65f))
                    continue;
                if (! chooseAmount (random, densityChance))
                    continue;

                const auto grid = step % 16;
                auto event = PatternEvent { };
                event.note = dna.snareMask[(size_t) grid] != 0
                                 ? roles.pick (random, roles.snares, roles.all)
                                 : (grid % 4 == 0 ? roles.pick (random, roles.kicks, roles.all)
                                                  : roles.pick (random, roles.hats, roles.all));
                event.velocity = 54 + random.nextInt (62);
                event.probability = 100;
                event.micro = random.nextInt ({ -10, 11 });

                if (mode >= 1 && chooseAmount (random, 0.34f))
                {
                    event.command = chooseAmount (random, 0.5f) ? TrackerCommand::retrigger : TrackerCommand::ratchet;
                    event.value = random.nextInt ({ 2, 8 });
                }
                else if (chooseAmount (random, 0.22f))
                {
                    event.command = TrackerCommand::roll;
                    event.value = random.nextInt ({ 2, 5 });
                }

                next.lanes[3].steps[(size_t) step] = event;
            }
        }

        // --------------------------------------------------------------
        // CH 05 - PERCUSSION
        // --------------------------------------------------------------
        {
            const auto laneLength = next.lanes[4].length;
            for (int step = 0; step < laneLength; ++step)
            {
                const auto chance = step % 2 == 0 ? 0.74f : 0.42f;
                if (! chooseAmount (random, chance))
                    continue;

                auto event = PatternEvent { };
                event.note = roles.pick (random, roles.hats, roles.percussion);
                event.velocity = 42 + random.nextInt (40);
                event.micro = random.nextInt ({ -14, 15 });
                event.probability = 82 + random.nextInt (19);
                next.lanes[4].steps[(size_t) step] = event;
            }
        }

        // --------------------------------------------------------------
        // CH 06 - GLITCH / FILLS
        // --------------------------------------------------------------
        {
            const auto laneLength = next.lanes[5].length;
            const auto chance = destructive ? 0.48f : 0.15f + density * 0.22f;

            for (int step = 0; step < laneLength; ++step)
            {
                if (! chooseAmount (random, chance))
                    continue;

                auto event = PatternEvent { };
                event.note = roles.pick (random, roles.all, roles.percussion);
                event.velocity = 38 + random.nextInt (60);
                event.probability = 55 + random.nextInt (46);
                event.micro = random.nextInt ({ -30, 31 });

                const auto commandRoll = random.nextInt (destructive ? 8 : 6);

                if (! locks.pitch)
                {
                    switch (commandRoll)
                    {
                        case 0: event.command = TrackerCommand::reverse; break;
                        case 1: event.command = TrackerCommand::pitch; event.value = (random.nextBool() ? 1 : -1) * (12 + random.nextInt (13)); break;
                        case 2: event.command = TrackerCommand::offset; event.value = random.nextInt ({ 20, 200 }); break;
                        case 3: event.command = TrackerCommand::filter; event.value = random.nextInt ({ 20, 180 }); break;
                        case 4: event.command = TrackerCommand::ratchet; event.value = random.nextInt ({ 3, 9 }); break;
                        case 5: event.command = TrackerCommand::retrigger; event.value = random.nextInt ({ 2, 6 }); break;
                        case 6: event.command = TrackerCommand::cut; break;
                        default: event.command = TrackerCommand::roll; event.value = random.nextInt ({ 2, 6 }); break;
                    }
                }

                next.lanes[5].steps[(size_t) step] = event;
            }
        }

        apply (pattern, next);
    }

    void PatternBank::mutate (int pattern, const BreakSample& sample, const GenerationLocks& locks,
                              float amount, int seed)
    {
        if (! juce::isPositiveAndBelow (pattern, numPatterns) || sample.isEmpty())
            return;

        auto data = capture (pattern);
        RoleIndex roles;
        roles.build (sample);
        juce::Random random (juce::jmax (1, seed) * 31337 + pattern * 65537);
        const auto edits = 2 + (int) (juce::jlimit (0.0f, 1.0f, amount) * 26.0f);

        for (int edit = 0; edit < edits; ++edit)
        {
            const auto lane = random.nextInt (numLanes);

            if ((locks.groove && lane == 0) || data.lanes[(size_t) lane].length <= 0)
                continue;

            const auto step = random.nextInt (data.lanes[(size_t) lane].length);
            auto& event = data.lanes[(size_t) lane].steps[(size_t) step];
            const auto wasEmpty = event.isEmpty();

            if (wasEmpty)
            {
                event.note = roles.pick (random, lane == 2 ? roles.snares : roles.all, roles.all);
                event.velocity = 28 + random.nextInt (70);
                event.probability = 60 + random.nextInt (41);
                event.micro = random.nextInt ({ -12, 13 });
                continue;
            }

            const auto* slice = sample.getSlice (event.note);
            const auto role = slice != nullptr ? slice->role : SliceRole::percussion;

            if ((locks.kick && role == SliceRole::kick) || (locks.snare && role == SliceRole::snare))
                continue;

            const auto operation = random.nextInt (6);

            switch (operation)
            {
                case 0:
                    if (! locks.slices)
                    {
                        if (role == SliceRole::kick) event.note = roles.pick (random, roles.kicks, roles.all);
                        else if (role == SliceRole::snare) event.note = roles.pick (random, roles.snares, roles.all);
                        else if (role == SliceRole::hat) event.note = roles.pick (random, roles.hats, roles.all);
                        else event.note = roles.pick (random, roles.percussion, roles.all);
                    }
                    break;

                case 1:
                    event.velocity = juce::jlimit (10, 127, event.velocity + random.nextInt ({ -28, 29 }));
                    break;

                case 2:
                    event.probability = juce::jlimit (20, 100, event.probability + random.nextInt ({ -30, 31 }));
                    break;

                case 3:
                    event.micro = juce::jlimit (-40, 40, event.micro + random.nextInt ({ -14, 15 }));
                    break;

                case 4:
                    if (! locks.pitch)
                    {
                        event.command = (TrackerCommand) random.nextInt ((int) TrackerCommand::ratchet + 1);
                        event.value = event.command == TrackerCommand::pitch
                                          ? (random.nextBool() ? 1 : -1) * (5 + random.nextInt (19))
                                          : random.nextInt ({ 2, 12 });
                    }
                    break;

                default:
                    if (random.nextFloat() < 0.25f)
                        event = { };
                    break;
            }
        }

        // A fill in the last quarter.
        if (amount > 0.45f)
        {
            const auto lane = 3;
            const auto length = data.lanes[(size_t) lane].length;
            for (int step = juce::jmax (0, length - 4); step < length; ++step)
                if (chooseAmount (random, 0.45f + amount * 0.35f))
                {
                    auto& event = data.lanes[(size_t) lane].steps[(size_t) step];
                    if (event.isEmpty())
                    {
                        event.note = roles.pick (random, roles.snares, roles.all);
                        event.velocity = 40 + random.nextInt (50);
                        event.probability = 100;
                    }
                    event.command = TrackerCommand::retrigger;
                    event.value = 2 + random.nextInt (4);
                }
        }

        apply (pattern, data);
    }

    void PatternBank::fill (int pattern, const BreakSample& sample, float amount, int seed)
    {
        if (! juce::isPositiveAndBelow (pattern, numPatterns) || sample.isEmpty())
            return;

        auto data = capture (pattern);
        RoleIndex roles;
        roles.build (sample);
        juce::Random random (juce::jmax (1, seed) * 2654435761u + 991);
        const auto strength = juce::jlimit (0.0f, 1.0f, amount);

        for (int lane = 1; lane < numLanes; lane += 2)
        {
            const auto length = data.lanes[(size_t) lane].length;
            const auto start = juce::jmax (0, length - (int) std::ceil (4.0f + strength * 8.0f));

            for (int step = start; step < length; ++step)
            {
                if (! chooseAmount (random, 0.30f + strength * 0.65f))
                    continue;

                auto& event = data.lanes[(size_t) lane].steps[(size_t) step];
                event.note = roles.pick (random, lane == 3 ? roles.snares : roles.hats, roles.all);
                event.velocity = juce::jlimit (20, 127, 36 + random.nextInt (70));
                event.probability = 70 + random.nextInt (31);
                event.command = chooseAmount (random, 0.65f) ? TrackerCommand::retrigger : TrackerCommand::ratchet;
                event.value = 2 + random.nextInt (6);
            }
        }

        apply (pattern, data);
    }

    //==============================================================================
    juce::ValueTree PatternBank::toValueTree() const
    {
        juce::ValueTree root ("TRACKER");

        for (int pattern = 0; pattern < numPatterns; ++pattern)
        {
            juce::ValueTree patternTree ("PATTERN");
            patternTree.setProperty ("index", pattern, nullptr);

            for (int lane = 0; lane < numLanes; ++lane)
            {
                juce::ValueTree laneTree ("LANE");
                laneTree.setProperty ("index", lane, nullptr);
                laneTree.setProperty ("length", getLaneLength (pattern, lane), nullptr);

                for (int step = 0; step < maxSteps; ++step)
                {
                    const auto event = getEvent (pattern, lane, step);
                    if (event.isEmpty())
                        continue;

                    juce::ValueTree eventTree ("EVENT");
                    eventTree.setProperty ("step", step, nullptr);
                    eventTree.setProperty ("note", event.note, nullptr);
                    eventTree.setProperty ("velocity", event.velocity, nullptr);
                    eventTree.setProperty ("command", (int) event.command, nullptr);
                    eventTree.setProperty ("value", event.value, nullptr);
                    eventTree.setProperty ("probability", event.probability, nullptr);
                    eventTree.setProperty ("micro", event.micro, nullptr);
                    laneTree.addChild (eventTree, -1, nullptr);
                }

                patternTree.addChild (laneTree, -1, nullptr);
            }

            root.addChild (patternTree, -1, nullptr);
        }

        return root;
    }

    void PatternBank::fromValueTree (const juce::ValueTree& root)
    {
        if (! root.isValid() || root.getType() != juce::Identifier ("TRACKER"))
            return;

        for (int pattern = 0; pattern < numPatterns; ++pattern)
        {
            clearPattern (pattern);
            for (int lane = 0; lane < numLanes; ++lane)
                setLaneLength (pattern, lane, 16);
        }

        for (int p = 0; p < root.getNumChildren(); ++p)
        {
            const auto patternTree = root.getChild (p);
            if (patternTree.getType() != juce::Identifier ("PATTERN"))
                continue;

            const auto pattern = (int) patternTree.getProperty ("index", -1);
            if (! juce::isPositiveAndBelow (pattern, numPatterns))
                continue;

            for (int l = 0; l < patternTree.getNumChildren(); ++l)
            {
                const auto laneTree = patternTree.getChild (l);
                if (laneTree.getType() != juce::Identifier ("LANE"))
                    continue;

                const auto lane = (int) laneTree.getProperty ("index", -1);
                if (! juce::isPositiveAndBelow (lane, numLanes))
                    continue;

                setLaneLength (pattern, lane, (int) laneTree.getProperty ("length", 16));

                for (int e = 0; e < laneTree.getNumChildren(); ++e)
                {
                    const auto eventTree = laneTree.getChild (e);
                    const auto step = (int) eventTree.getProperty ("step", -1);
                    if (! juce::isPositiveAndBelow (step, maxSteps))
                        continue;

                    PatternEvent event;
                    event.note = (int) eventTree.getProperty ("note", -1);
                    event.velocity = (int) eventTree.getProperty ("velocity", 0);
                    event.command = (TrackerCommand) (int) eventTree.getProperty ("command", 0);
                    event.value = (int) eventTree.getProperty ("value", 0);
                    event.probability = (int) eventTree.getProperty ("probability", 100);
                    event.micro = (int) eventTree.getProperty ("micro", 0);
                    writeEvent (pattern, lane, step, event);
                }
            }
        }
    }
}
