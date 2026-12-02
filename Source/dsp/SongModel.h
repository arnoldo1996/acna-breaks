#pragma once

#include <JuceHeader.h>

#include <algorithm>
#include <array>
#include <atomic>

namespace acna::breaks
{
    /** A sixteen-slot song arrangement.

        Each section points at one of the eight tracker patterns and holds for a
        number of bars, so a complete jungle arrangement can be built and played
        from a single instance without leaving the plug-in.
    */
    class SongModel
    {
    public:
        static constexpr int maxSections = 16;

        SongModel()
        {
            for (int index = 0; index < maxSections; ++index)
            {
                patterns[(size_t) index].store (index % 8);
                bars[(size_t) index].store (index < 8 ? 2 : 4);
                bassPatterns[(size_t) index].store (-1);
                bassTransposes[(size_t) index].store (0);
                breakOn[(size_t) index].store (true);
                bassOn[(size_t) index].store (true);
            }

            length.store (8);
        }

        int getLength() const noexcept { return juce::jlimit (1, maxSections, length.load()); }
        void setLength (int newLength) noexcept { length.store (juce::jlimit (1, maxSections, newLength)); }

        int getSectionPattern (int section) const noexcept
        {
            return patterns[(size_t) juce::jlimit (0, maxSections - 1, section)].load();
        }

        void setSectionPattern (int section, int pattern) noexcept
        {
            patterns[(size_t) juce::jlimit (0, maxSections - 1, section)]
                .store (juce::jlimit (0, 7, pattern));
        }

        int getSectionBars (int section) const noexcept
        {
            return bars[(size_t) juce::jlimit (0, maxSections - 1, section)].load();
        }

        void setSectionBars (int section, int newBars) noexcept
        {
            static constexpr std::array<int, 4> allowed { 1, 2, 4, 8 };
            auto value = newBars;

            if (std::find (allowed.begin(), allowed.end(), value) == allowed.end())
                value = 2;

            bars[(size_t) juce::jlimit (0, maxSections - 1, section)].store (value);
        }

        /** -1 follows the global bass pattern; 0..7 selects a pattern for this section. */
        int getSectionBassPattern (int section) const noexcept
        {
            return bassPatterns[(size_t) juce::jlimit (0, maxSections - 1, section)].load();
        }

        void setSectionBassPattern (int section, int pattern) noexcept
        {
            bassPatterns[(size_t) juce::jlimit (0, maxSections - 1, section)]
                .store (pattern < 0 ? -1 : juce::jlimit (0, 7, pattern));
        }

        int getSectionBassTranspose (int section) const noexcept
        {
            return bassTransposes[(size_t) juce::jlimit (0, maxSections - 1, section)].load();
        }

        void setSectionBassTranspose (int section, int semitones) noexcept
        {
            bassTransposes[(size_t) juce::jlimit (0, maxSections - 1, section)]
                .store (juce::jlimit (-24, 24, semitones));
        }

        bool isSectionBreakOn (int section) const noexcept
        {
            return breakOn[(size_t) juce::jlimit (0, maxSections - 1, section)].load();
        }

        void setSectionBreakOn (int section, bool enabled) noexcept
        {
            breakOn[(size_t) juce::jlimit (0, maxSections - 1, section)].store (enabled);
        }

        bool isSectionBassOn (int section) const noexcept
        {
            return bassOn[(size_t) juce::jlimit (0, maxSections - 1, section)].load();
        }

        void setSectionBassOn (int section, bool enabled) noexcept
        {
            bassOn[(size_t) juce::jlimit (0, maxSections - 1, section)].store (enabled);
        }

        int getTotalBars() const noexcept
        {
            int total = 0;

            for (int index = 0; index < getLength(); ++index)
                total += getSectionBars (index);

            return juce::jmax (1, total);
        }

        int getSectionStartBar (int section) const noexcept
        {
            int start = 0;

            for (int index = 0; index < juce::jlimit (0, maxSections - 1, section); ++index)
                start += getSectionBars (index);

            return start;
        }

        /** Maps an absolute bar (already reduced by the caller if needed) to a section. */
        int getSectionAtBar (int bar) const noexcept
        {
            const auto total = getTotalBars();
            auto position = ((bar % total) + total) % total;
            int start = 0;

            for (int index = 0; index < getLength(); ++index)
            {
                const auto span = getSectionBars (index);

                if (position < start + span)
                    return index;

                start += span;
            }

            return getLength() - 1;
        }

        int getBarWithinSection (int bar) const noexcept
        {
            const auto total = getTotalBars();
            const auto position = ((bar % total) + total) % total;
            return position - getSectionStartBar (getSectionAtBar (bar));
        }

        void clear()
        {
            for (int index = 0; index < maxSections; ++index)
            {
                patterns[(size_t) index].store (0);
                bars[(size_t) index].store (2);
                bassPatterns[(size_t) index].store (-1);
                bassTransposes[(size_t) index].store (0);
                breakOn[(size_t) index].store (true);
                bassOn[(size_t) index].store (true);
            }

            length.store (8);
        }

        /** Builds a usable sixteen-section jungle arrangement from the current bank. */
        void autoArrange()
        {
            static constexpr int arrangement[maxSections] { 0, 0, 1, 1, 2, 3, 4, 5, 1, 2, 3, 4, 5, 6, 7, 0 };
            static constexpr int arrangementBars[maxSections] { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2 };
            static constexpr int bassCell[maxSections] { 1, 1, 2, 2, 3, 3, 4, 5, 1, 2, 3, 0, 5, 6, 7, 0 };
            static constexpr int transpose[maxSections] { 0, 0, 0, 0, 5, 5, 0, 0, 0, 0, -5, -5, 0, 7, 7, 0 };

            for (int index = 0; index < maxSections; ++index)
            {
                patterns[(size_t) index].store (arrangement[index]);
                bars[(size_t) index].store (arrangementBars[index]);
                bassPatterns[(size_t) index].store (bassCell[index]);
                bassTransposes[(size_t) index].store (transpose[index]);
                breakOn[(size_t) index].store (index != 6 && index != 13);
                bassOn[(size_t) index].store (index != 4);
            }

            length.store (16);
        }

        juce::ValueTree toValueTree() const
        {
            juce::ValueTree tree ("SONG");
            tree.setProperty ("length", getLength(), nullptr);

            for (int index = 0; index < maxSections; ++index)
            {
                juce::ValueTree section ("SECTION");
                section.setProperty ("index", index, nullptr);
                section.setProperty ("pattern", getSectionPattern (index), nullptr);
                section.setProperty ("bars", getSectionBars (index), nullptr);
                section.setProperty ("bassPattern", getSectionBassPattern (index), nullptr);
                section.setProperty ("bassTranspose", getSectionBassTranspose (index), nullptr);
                section.setProperty ("breakOn", isSectionBreakOn (index), nullptr);
                section.setProperty ("bassOn", isSectionBassOn (index), nullptr);
                tree.addChild (section, -1, nullptr);
            }

            return tree;
        }

        void fromValueTree (const juce::ValueTree& tree)
        {
            if (! tree.isValid() || tree.getType() != juce::Identifier ("SONG"))
                return;

            length.store (juce::jlimit (1, maxSections, (int) tree.getProperty ("length", 8)));

            for (int index = 0; index < tree.getNumChildren(); ++index)
            {
                const auto section = tree.getChild (index);

                if (section.getType() != juce::Identifier ("SECTION"))
                    continue;

                const auto slot = (int) section.getProperty ("index", -1);

                if (! juce::isPositiveAndBelow (slot, maxSections))
                    continue;

                patterns[(size_t) slot].store (juce::jlimit (0, 7, (int) section.getProperty ("pattern", 0)));
                setSectionBars (slot, (int) section.getProperty ("bars", 2));
                setSectionBassPattern (slot, (int) section.getProperty ("bassPattern", -1));
                setSectionBassTranspose (slot, (int) section.getProperty ("bassTranspose", 0));
                setSectionBreakOn (slot, (bool) section.getProperty ("breakOn", true));
                setSectionBassOn (slot, (bool) section.getProperty ("bassOn", true));
            }
        }

    private:
        std::array<std::atomic<int>, maxSections> patterns;
        std::array<std::atomic<int>, maxSections> bars;
        std::array<std::atomic<int>, maxSections> bassPatterns;
        std::array<std::atomic<int>, maxSections> bassTransposes;
        std::array<std::atomic<bool>, maxSections> breakOn;
        std::array<std::atomic<bool>, maxSections> bassOn;
        std::atomic<int> length { 8 };
    };
}
