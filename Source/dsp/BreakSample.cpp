#include "BreakSample.h"
#include "../Parameters.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace acna::breaks
{
    namespace
    {
        float monoAt (const juce::AudioBuffer<float>& buffer, int index)
        {
            const auto n = buffer.getNumSamples();
            if (n == 0)
                return 0.0f;

            index = juce::jlimit (0, n - 1, index);
            float sum = 0.0f;

            for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
                sum += buffer.getSample (channel, index);

            return sum / (float) juce::jmax (1, buffer.getNumChannels());
        }

        struct SliceFeatures
        {
            SliceRole role = SliceRole::percussion;
            float centroid = 1200.0f;
            float lowRatio = 0.2f;
            float rms = 0.0f;
        };

        SliceFeatures analyseSlice (const juce::AudioBuffer<float>& buffer, double sampleRate,
                                    int start, int end, juce::dsp::FFT& fft,
                                    std::vector<float>& fftData)
        {
            SliceFeatures features;
            const auto length = juce::jmax (0, end - start);

            if (length < 8)
                return features;

            double energy = 0.0;

            for (int i = start; i < end; ++i)
            {
                const auto value = (double) monoAt (buffer, i);
                energy += value * value;
            }

            features.rms = (float) std::sqrt (energy / (double) length);

            // One-pole low-pass energy ratio, a cheap kick detector.
            const auto alpha = (float) (1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 180.0 / sampleRate));
            float lowState = 0.0f;
            double lowEnergy = 0.0;
            int zeroCrossings = 0;
            float previous = 0.0f;

            for (int i = start; i < end; ++i)
            {
                const auto value = monoAt (buffer, i);
                lowState += alpha * (value - lowState);
                lowEnergy += (double) lowState * lowState;
                if ((value >= 0.0f) != (previous >= 0.0f))
                    ++zeroCrossings;
                previous = value;
            }

            features.lowRatio = energy > 1.0e-9 ? (float) juce::jlimit (0.0, 1.0, lowEnergy / energy) : 0.0f;
            const auto zcr = (float) zeroCrossings / (float) length;

            // Spectral centroid on a 1024-point window.
            constexpr int fftOrder = 10;
            constexpr int fftSize = 1 << fftOrder;
            std::fill (fftData.begin(), fftData.end(), 0.0f);
            const auto windowLength = juce::jmin (fftSize, length);
            double windowSum = 0.0;

            for (int i = 0; i < windowLength; ++i)
            {
                const auto window = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi
                                                             * (float) i / (float) juce::jmax (1, windowLength - 1));
                fftData[(size_t) i] = monoAt (buffer, start + i) * window;
                windowSum += window;
            }

            fft.performFrequencyOnlyForwardTransform (fftData.data());

            double weighted = 0.0, magnitudeSum = 0.0;

            for (int bin = 1; bin < fftSize / 2; ++bin)
            {
                const auto magnitude = (double) fftData[(size_t) bin];
                const auto frequency = (double) bin * sampleRate / (double) fftSize;
                weighted += frequency * magnitude;
                magnitudeSum += magnitude;
            }

            features.centroid = magnitudeSum > 1.0e-9 ? (float) (weighted / magnitudeSum) : 0.0f;

            if (features.lowRatio > 0.55f || features.centroid < 260.0f)
                features.role = SliceRole::kick;
            else if (features.centroid >= 4500.0f && (float) length < (float) sampleRate * 0.12f)
                features.role = SliceRole::hat;
            else if (features.centroid >= 380.0f || zcr > 0.18f)
                features.role = SliceRole::snare;
            else
                features.role = SliceRole::percussion;

            juce::ignoreUnused (windowSum);
            return features;
        }

        float estimateTempo (const std::vector<Slice>& slices, double sampleRate)
        {
            std::vector<float> candidates;

            for (size_t i = 1; i < slices.size(); ++i)
            {
                const auto interval = (double) (slices[i].start - slices[i - 1].start) / sampleRate;
                if (interval < 0.075 || interval > 1.2)
                    continue;

                auto bpm = 60.0 / interval;
                while (bpm < 80.0) bpm *= 2.0;
                while (bpm > 200.0) bpm *= 0.5;
                candidates.push_back ((float) bpm);
            }

            if (candidates.size() < 3)
                return 174.0f;

            const auto middle = candidates.begin() + (long) candidates.size() / 2;
            std::nth_element (candidates.begin(), middle, candidates.end());
            return juce::jlimit (120.0f, 200.0f, *middle);
        }
    }

    //==============================================================================
    float BreakSample::sample (int channel, int index) const noexcept
    {
        if (audio == nullptr)
            return 0.0f;

        const auto n = audio->getNumSamples();
        if (n == 0)
            return 0.0f;

        const auto c = juce::jlimit (0, audio->getNumChannels() - 1, channel);
        return audio->getSample (c, juce::jlimit (0, n - 1, index));
    }

    std::shared_ptr<BreakSample> BreakSample::cloneWithSlices (std::vector<Slice> newSlices) const
    {
        auto copy = std::make_shared<BreakSample>();
        copy->audio = audio;
        copy->sourceSampleRate = sourceSampleRate;
        copy->name = name;
        copy->path = path;
        copy->generation = generation;
        copy->dna = dna;
        copy->slices = std::move (newSlices);
        return copy;
    }

    std::shared_ptr<BreakSample> BreakSample::cloneWithMarkers (const std::vector<int>& markers) const
    {
        const auto total = length();
        std::vector<int> clean { 0 };

        for (auto marker : markers)
            if (marker > 0 && marker < total)
                clean.push_back (marker);

        clean.push_back (total);
        std::sort (clean.begin(), clean.end());
        clean.erase (std::unique (clean.begin(), clean.end()), clean.end());

        if (static_cast<int> (clean.size()) - 1 > maxSlices)
        {
            std::vector<int> reduced { 0 };
            const auto interior = (int) clean.size() - 2;
            const auto stride = (double) interior / (double) (maxSlices - 1);

            for (int i = 0; i < maxSlices - 1; ++i)
                reduced.push_back (clean[(size_t) juce::jlimit (1, interior, (int) (1 + i * stride))]);

            reduced.push_back (total);
            std::sort (reduced.begin(), reduced.end());
            reduced.erase (std::unique (reduced.begin(), reduced.end()), reduced.end());
            clean = std::move (reduced);
        }

        if (clean.size() < 2)
            return nullptr;

        std::vector<Slice> rebuilt;
        rebuilt.reserve (clean.size() - 1);

        for (size_t i = 0; i + 1 < clean.size(); ++i)
        {
            Slice slice;
            slice.start = clean[i];
            slice.end = clean[i + 1];

            if (i < slices.size())
            {
                slice.gain = slices[i].gain;
                slice.pitch = slices[i].pitch;
                slice.pan = slices[i].pan;
                slice.reverse = slices[i].reverse;
                slice.mute = slices[i].mute;
                slice.loop = slices[i].loop;
                slice.role = slices[i].role;
            }

            rebuilt.push_back (slice);
        }

        return cloneWithSlices (std::move (rebuilt));
    }

    void BreakSample::analyse (int sensitivity)
    {
        if (audio == nullptr || length() < 16)
            return;

        auto markers = detectTransients (*audio, sourceSampleRate,
                                         juce::jlimit (0, 100, sensitivity));

        if (markers.empty())
            markers = { 0, length() };

        auto analysed = cloneWithMarkers (markers);

        if (analysed == nullptr)
            return;

        slices = std::move (analysed->slices);

        // Cap slice count while keeping the most useful markers.
        if (static_cast<int> (slices.size()) > maxSlices)
        {
            std::vector<Slice> reduced;
            const auto stride = (double) slices.size() / (double) maxSlices;

            for (int i = 0; i < maxSlices; ++i)
            {
                const auto index = juce::jlimit (0, (int) slices.size() - 1, (int) (i * stride));
                reduced.push_back (slices[(size_t) index]);
            }

            if (! reduced.empty())
                reduced.back().end = length();

            slices = std::move (reduced);
        }

        juce::dsp::FFT fft (10);
        std::vector<float> fftData (2048, 0.0f);
        std::vector<SliceFeatures> features;
        features.reserve (slices.size());

        float centroidSum = 0.0f, lowSum = 0.0f, maxRms = 1.0e-6f;

        for (auto& slice : slices)
        {
            if (slice.end <= slice.start)
            {
                features.push_back ({ });
                continue;
            }

            const auto analysis = analyseSlice (*audio, sourceSampleRate, slice.start, slice.end, fft, fftData);
            slice.role = analysis.role;
            centroidSum += analysis.centroid;
            lowSum += analysis.lowRatio;
            maxRms = juce::jmax (maxRms, analysis.rms);
            features.push_back (analysis);
        }

        if (! slices.empty())
        {
            dna.spectralCentroidHz = centroidSum / (float) slices.size();
            dna.lowEnergyRatio = lowSum / (float) slices.size();
        }

        dna.tempo = estimateTempo (slices, sourceSampleRate);
        dna.transientDensity = slices.empty() ? 0.0f
                                              : (float) slices.size() / juce::jmax (1.0f, (float) length() / (float) sourceSampleRate / (60.0f / dna.tempo) / 4.0f);

        double lengthSum = 0.0, lengthSq = 0.0;

        for (const auto& slice : slices)
        {
            const auto seconds = (double) slice.length() / sourceSampleRate;
            lengthSum += seconds;
            lengthSq += seconds * seconds;
        }

        if (! slices.empty())
        {
            const auto mean = lengthSum / (double) slices.size();
            dna.averageSliceMs = (float) (mean * 1000.0);
            dna.sliceLengthVariance = (float) juce::jmax (0.0, lengthSq / (double) slices.size() - mean * mean);
        }

        dna.kickMask.fill (0);
        dna.snareMask.fill (0);
        dna.hatMask.fill (0);
        dna.accent.fill (0.0f);
        dna.kickCount = dna.snareCount = dna.hatCount = 0;

        const auto stepSeconds = 60.0 / juce::jmax (60.0f, dna.tempo) / 4.0;
        const auto barSamples = stepSeconds * 16.0 * sourceSampleRate;
        float swingSum = 0.0f;
        int swingCount = 0;

        for (size_t sliceIndex = 0; sliceIndex < slices.size(); ++sliceIndex)
        {
            const auto& slice = slices[sliceIndex];
            const auto& analysis = features[sliceIndex];
            const auto position = std::fmod ((double) slice.start, juce::jmax (1.0, barSamples))
                                / juce::jmax (1.0, barSamples) * 16.0;
            const auto grid = juce::jlimit (0, 15, (int) std::llround (position));
            const auto accentValue = juce::jlimit (0.0f, 1.0f, analysis.rms / maxRms);

            dna.accent[(size_t) grid] = juce::jmax (dna.accent[(size_t) grid], accentValue);

            switch (analysis.role)
            {
                case SliceRole::kick:    dna.kickMask[(size_t) grid] = 1; ++dna.kickCount; break;
                case SliceRole::snare:   dna.snareMask[(size_t) grid] = 1; ++dna.snareCount; break;
                case SliceRole::hat:     dna.hatMask[(size_t) grid] = 1; ++dna.hatCount; break;
                default: break;
            }

            if (grid % 2 == 1)
            {
                swingSum += (float) (position - std::floor (position));
                ++swingCount;
            }
        }

        dna.swing = swingCount > 0 ? juce::jlimit (0.40f, 0.72f, 0.5f + (swingSum / (float) swingCount) * 0.5f) : 0.5f;

        float minAccent = 1.0f, maxAccent = 0.0f;

        for (auto accent : dna.accent)
        {
            if (accent > 0.001f)
            {
                minAccent = juce::jmin (minAccent, accent);
                maxAccent = juce::jmax (maxAccent, accent);
            }
        }

        dna.dynamicRange = maxAccent > 0.0f ? maxAccent / juce::jmax (0.001f, minAccent) : 1.0f;
    }

    //==============================================================================
    juce::String BreakDNA::signature() const
    {
        juce::String kick, snare, hat;

        for (int i = 0; i < 16; ++i)
        {
            kick  << (kickMask[(size_t) i] ? "1" : "0");
            snare << (snareMask[(size_t) i] ? "1" : "0");
            hat   << (hatMask[(size_t) i] ? "1" : "0");
        }

        return "K" + kick + " S" + snare + " H" + hat;
    }

    juce::String BreakDNA::summary() const
    {
        return "KICK " + juce::String (kickCount) + "  /  SNARE " + juce::String (snareCount)
             + "  /  HAT " + juce::String (hatCount);
    }

    juce::ValueTree BreakDNA::toValueTree() const
    {
        juce::ValueTree tree ("BREAK_DNA");
        tree.setProperty ("tempo", tempo, nullptr);
        tree.setProperty ("transientDensity", transientDensity, nullptr);
        tree.setProperty ("averageSliceMs", averageSliceMs, nullptr);
        tree.setProperty ("sliceLengthVariance", sliceLengthVariance, nullptr);
        tree.setProperty ("spectralCentroidHz", spectralCentroidHz, nullptr);
        tree.setProperty ("lowEnergyRatio", lowEnergyRatio, nullptr);
        tree.setProperty ("swing", swing, nullptr);
        tree.setProperty ("dynamicRange", dynamicRange, nullptr);
        tree.setProperty ("kickCount", kickCount, nullptr);
        tree.setProperty ("snareCount", snareCount, nullptr);
        tree.setProperty ("hatCount", hatCount, nullptr);

        juce::String accents;
        for (auto accent : this->accent)
            accents << juce::String (accent, 3) << ",";
        tree.setProperty ("accents", accents, nullptr);
        tree.setProperty ("signature", signature(), nullptr);

        return tree;
    }

    BreakDNA BreakDNA::fromValueTree (const juce::ValueTree& tree)
    {
        BreakDNA dna;

        if (! tree.isValid())
            return dna;

        dna.tempo = (float) tree.getProperty ("tempo", 174.0);
        dna.transientDensity = (float) tree.getProperty ("transientDensity", 0.0);
        dna.averageSliceMs = (float) tree.getProperty ("averageSliceMs", 0.0);
        dna.sliceLengthVariance = (float) tree.getProperty ("sliceLengthVariance", 0.0);
        dna.spectralCentroidHz = (float) tree.getProperty ("spectralCentroidHz", 0.0);
        dna.lowEnergyRatio = (float) tree.getProperty ("lowEnergyRatio", 0.0);
        dna.swing = (float) tree.getProperty ("swing", 0.5);
        dna.dynamicRange = (float) tree.getProperty ("dynamicRange", 1.0);
        dna.kickCount = (int) tree.getProperty ("kickCount", 0);
        dna.snareCount = (int) tree.getProperty ("snareCount", 0);
        dna.hatCount = (int) tree.getProperty ("hatCount", 0);

        const auto signature = tree.getProperty ("signature").toString();
        if (signature.length() >= 51)
        {
            const auto kick = signature.substring (1, 17);
            const auto snare = signature.substring (19, 35);
            const auto hat = signature.substring (37, 53);

            for (int i = 0; i < 16; ++i)
            {
                dna.kickMask[(size_t) i] = kick[i] == '1' ? 1 : 0;
                dna.snareMask[(size_t) i] = snare[i] == '1' ? 1 : 0;
                dna.hatMask[(size_t) i] = hat[i] == '1' ? 1 : 0;
            }
        }

        const auto accents = juce::StringArray::fromTokens (tree.getProperty ("accents").toString(), ",", "");
        for (int i = 0; i < juce::jmin (16, accents.size()); ++i)
            dna.accent[(size_t) i] = accents[i].getFloatValue();

        return dna;
    }

    //==============================================================================
    juce::ValueTree BreakSample::toValueTree() const
    {
        juce::ValueTree tree ("SAMPLE");
        tree.setProperty ("name", name, nullptr);
        tree.setProperty ("path", path, nullptr);
        tree.setProperty ("sourceSampleRate", sourceSampleRate, nullptr);
        tree.setProperty ("generation", generation, nullptr);
        tree.addChild (dna.toValueTree(), -1, nullptr);

        juce::ValueTree sliceTree ("SLICES");

        for (const auto& slice : slices)
        {
            juce::ValueTree s ("SLICE");
            s.setProperty ("start", slice.start, nullptr);
            s.setProperty ("end", slice.end, nullptr);
            s.setProperty ("gain", slice.gain, nullptr);
            s.setProperty ("pitch", slice.pitch, nullptr);
            s.setProperty ("pan", slice.pan, nullptr);
            s.setProperty ("reverse", slice.reverse, nullptr);
            s.setProperty ("mute", slice.mute, nullptr);
            s.setProperty ("loop", slice.loop, nullptr);
            s.setProperty ("role", (int) slice.role, nullptr);
            sliceTree.addChild (s, -1, nullptr);
        }

        tree.addChild (sliceTree, -1, nullptr);
        return tree;
    }

    void BreakSample::applyMetadata (const juce::ValueTree& tree)
    {
        if (! tree.isValid() || tree.getType() != juce::Identifier ("SAMPLE"))
            return;

        name = tree.getProperty ("name", "NO SAMPLE LOADED").toString();
        path = tree.getProperty ("path").toString();
        sourceSampleRate = (double) tree.getProperty ("sourceSampleRate", 44100.0);
        generation = (int) tree.getProperty ("generation", 0);
        dna = BreakDNA::fromValueTree (tree.getChildWithName ("BREAK_DNA"));

        const auto sliceTree = tree.getChildWithName ("SLICES");
        std::vector<Slice> restored;

        for (int i = 0; i < sliceTree.getNumChildren(); ++i)
        {
            const auto s = sliceTree.getChild (i);
            Slice slice;
            slice.start = (int) s.getProperty ("start", 0);
            slice.end = (int) s.getProperty ("end", 0);
            slice.gain = (float) s.getProperty ("gain", 1.0);
            slice.pitch = (float) s.getProperty ("pitch", 0.0);
            slice.pan = (float) s.getProperty ("pan", 0.0);
            slice.reverse = (bool) s.getProperty ("reverse", false);
            slice.mute = (bool) s.getProperty ("mute", false);
            slice.loop = (bool) s.getProperty ("loop", false);
            slice.role = (SliceRole) (int) s.getProperty ("role", 1);
            restored.push_back (slice);
        }

        if (! restored.empty())
            slices = std::move (restored);
    }

    //==============================================================================
    std::shared_ptr<BreakSample> BreakSample::fromAudioBuffer (const juce::AudioBuffer<float>& buffer,
                                                               double sourceRate,
                                                               const juce::String& displayName,
                                                               const juce::String& filePath,
                                                               int sensitivity)
    {
        if (buffer.getNumSamples() <= 0)
            return nullptr;

        auto sample = std::make_shared<BreakSample>();
        sample->audio = std::make_shared<const juce::AudioBuffer<float>> (buffer);
        sample->sourceSampleRate = sourceRate > 0.0 ? sourceRate : 44100.0;
        sample->name = displayName;
        sample->path = filePath;
        sample->generation = juce::Random::getSystemRandom().nextInt (1 << 30);
        sample->analyse (sensitivity);
        return sample;
    }

    //==============================================================================
    std::vector<int> detectTransients (const juce::AudioBuffer<float>& buffer,
                                       double sourceRate,
                                       int sensitivity,
                                       double minimumSpacingMs)
    {
        std::vector<int> markers;

        const auto total = buffer.getNumSamples();
        if (total < 32)
            return { 0, total };

        const auto hop = juce::jmax (64, (int) (sourceRate * 0.005));
        std::vector<float> envelope;
        envelope.reserve ((size_t) (total / hop + 2));

        for (int i = 0; i < total; i += hop)
        {
            const auto end = juce::jmin (total, i + hop);
            double energy = 0.0;

            for (int s = i; s < end; ++s)
                for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
                {
                    const auto value = (double) buffer.getSample (channel, s);
                    energy += value * value;
                }

            envelope.push_back ((float) std::sqrt (energy / (double) juce::jmax (1, (end - i) * buffer.getNumChannels())));
        }

        if (envelope.size() < 4)
            return { 0, total };

        double mean = 0.0;
        for (auto value : envelope)
            mean += value;
        mean /= (double) envelope.size();

        double variance = 0.0;
        for (auto value : envelope)
            variance += (value - mean) * (value - mean);
        const auto deviation = (float) std::sqrt (variance / (double) envelope.size());
        const auto sensitivityAmount = (float) juce::jlimit (0, 100, sensitivity) / 100.0f;
        const auto threshold = (float) mean + (0.55f - sensitivityAmount * 0.40f) * juce::jmax (deviation, 1.0e-5f);

        const auto minimumSpacing = (int) (sourceRate * minimumSpacingMs / 1000.0);
        int lastMarker = -minimumSpacing;
        std::vector<std::pair<int, float>> peaks;

        for (size_t i = 1; i + 1 < envelope.size(); ++i)
        {
            const auto strength = envelope[i] - envelope[i - 1];
            const auto isPeak = envelope[i] >= envelope[i - 1] && envelope[i] > envelope[i + 1];

            if (isPeak && strength > threshold * 0.20f && envelope[i] > threshold)
            {
                const auto position = (int) i * hop;

                if (position - lastMarker >= minimumSpacing)
                {
                    peaks.emplace_back (position, strength);
                    lastMarker = position;
                }
                else if (! peaks.empty() && strength > peaks.back().second)
                {
                    peaks.back() = { position, strength };
                    lastMarker = position;
                }
            }
        }

        if (static_cast<int> (peaks.size()) > maxSlices - 1)
        {
            std::nth_element (peaks.begin(), peaks.begin() + (maxSlices - 1), peaks.end(),
                              [] (const auto& a, const auto& b) { return a.second > b.second; });
            peaks.resize ((size_t) maxSlices - 1);
        }

        std::sort (peaks.begin(), peaks.end(),
                   [] (const auto& a, const auto& b) { return a.first < b.first; });

        markers.push_back (0);
        for (const auto& peak : peaks)
            markers.push_back (peak.first);
        markers.push_back (total);

        std::sort (markers.begin(), markers.end());
        markers.erase (std::unique (markers.begin(), markers.end()), markers.end());
        return markers;
    }
}
