#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "AcnaUserPaths.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace acna::breaks
{
    namespace
    {
        uint32_t hashValue (uint32_t value)
        {
            value ^= value >> 16;
            value *= 0x7feb352dU;
            value ^= value >> 15;
            value *= 0x846ca68bU;
            value ^= value >> 16;
            return value;
        }

        uint32_t hitHash (int seed, int pattern, int lane, long long ordinal)
        {
            auto value = hashValue ((uint32_t) (seed + 0x9e3779b9));
            value = hashValue (value ^ (uint32_t) (pattern * 73856093));
            value = hashValue (value ^ (uint32_t) (lane * 19349663));
            value = hashValue (value ^ (uint32_t) (ordinal * 83492791));
            return value;
        }

        float laneRateValue (int index)
        {
            constexpr std::array<float, 4> rates { 0.5f, 1.0f, 1.5f, 2.0f };
            return rates[(size_t) juce::jlimit (0, 3, index)];
        }

        void writeWav (const juce::File& file, const juce::AudioBuffer<float>& buffer, double sampleRate)
        {
            file.deleteFile();
            auto stream = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream());

            if (stream == nullptr)
                return;

            juce::WavAudioFormat format;
            auto writer = std::unique_ptr<juce::AudioFormatWriter> (
                format.createWriterFor (stream.get(), sampleRate,
                                        (unsigned int) juce::jmax (1, buffer.getNumChannels()),
                                        24, { }, 0));

            if (writer == nullptr)
                return;

            stream.release();
            writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
        }

        void writePatternData (juce::ValueTree& parent, const PatternData& data)
        {
            for (int lane = 0; lane < numLanes; ++lane)
            {
                juce::ValueTree laneTree ("LANE");
                laneTree.setProperty ("index", lane, nullptr);
                laneTree.setProperty ("length", data.lanes[(size_t) lane].length, nullptr);

                for (int step = 0; step < maxSteps; ++step)
                {
                    const auto& event = data.lanes[(size_t) lane].steps[(size_t) step];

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

                parent.addChild (laneTree, -1, nullptr);
            }
        }

        PatternData readPatternData (const juce::ValueTree& parent)
        {
            PatternData data;

            for (int lane = 0; lane < numLanes; ++lane)
                data.lanes[(size_t) lane].length = 16;

            for (int l = 0; l < parent.getNumChildren(); ++l)
            {
                const auto laneTree = parent.getChild (l);

                if (laneTree.getType() != juce::Identifier ("LANE"))
                    continue;

                const auto lane = (int) laneTree.getProperty ("index", -1);

                if (! juce::isPositiveAndBelow (lane, numLanes))
                    continue;

                data.lanes[(size_t) lane].length = juce::jlimit (1, maxSteps, (int) laneTree.getProperty ("length", 16));

                for (int e = 0; e < laneTree.getNumChildren(); ++e)
                {
                    const auto eventTree = laneTree.getChild (e);
                    const auto step = (int) eventTree.getProperty ("step", -1);

                    if (! juce::isPositiveAndBelow (step, maxSteps))
                        continue;

                    auto& event = data.lanes[(size_t) lane].steps[(size_t) step];
                    event.note = (int) eventTree.getProperty ("note", -1);
                    event.velocity = (int) eventTree.getProperty ("velocity", 0);
                    event.command = (TrackerCommand) (int) eventTree.getProperty ("command", 0);
                    event.value = (int) eventTree.getProperty ("value", 0);
                    event.probability = (int) eventTree.getProperty ("probability", 100);
                    event.micro = (int) eventTree.getProperty ("micro", 0);
                }
            }

            return data;
        }
    }

    //==============================================================================
    ACNABreaksAudioProcessor::ACNABreaksAudioProcessor()
        : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
          parameters (*this, nullptr, "ACNA_BREAKS_STATE", createParameterLayout())
    {
        liveSample.store (nullptr);

        for (auto& ordinal : lastOrdinal)
            ordinal = std::numeric_limits<long long>::min();

        for (auto& step : playheadStep)
            step.store (0);

        for (int index = 0; index < numPatterns; ++index)
            chainPatterns[(size_t) index].store (index);

        for (int lane = 0; lane < numLanes; ++lane)
        {
            auto& pointers = laneParameterPointers[(size_t) lane];
            pointers.length = parameters.getRawParameterValue (laneParamId (lane, "length"));
            pointers.level = parameters.getRawParameterValue (laneParamId (lane, "level"));
            pointers.pan = parameters.getRawParameterValue (laneParamId (lane, "pan"));
            pointers.rate = parameters.getRawParameterValue (laneParamId (lane, "rate"));
            pointers.mute = parameters.getRawParameterValue (laneParamId (lane, "mute"));
        }

        reverb.setSampleRate (44100.0);
    }

    void ACNABreaksAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
    {
        hostSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
        hostBlockSize = juce::jmax (16, samplesPerBlock);

        sampler.prepare (hostSampleRate);
        bass.prepare (hostSampleRate);
        tape.prepare (hostSampleRate);
        performanceFx.prepare (hostSampleRate, hostBlockSize);
        spectral.prepare (hostSampleRate, hostBlockSize);
        setLatencySamples (spectral.getLatencySamples());

        const juce::dsp::ProcessSpec spec { hostSampleRate,
                                           (juce::uint32) hostBlockSize,
                                           2 };
        masterFilter.prepare (spec);
        masterFilter.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
        masterFilter.reset();

        for (auto& delay : delayLines)
        {
            delay.prepare (spec);
            delay.setMaximumDelayInSamples ((int) (hostSampleRate * 2.5));
            delay.reset();
        }

        reverb.setSampleRate (hostSampleRate);
        reverb.reset();

        resetScheduler();
        outputLevel.store (0.0f);
    }

    void ACNABreaksAudioProcessor::releaseResources()
    {
        sampler.reset();
        bass.reset();
        tape.reset();
        performanceFx.reset();
        spectral.reset();
        masterFilter.reset();

        for (auto& delay : delayLines)
            delay.reset();

        reverb.reset();
        resetScheduler();
    }

    bool ACNABreaksAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
    {
        const auto output = layouts.getMainOutputChannelSet();
        return output == juce::AudioChannelSet::mono() || output == juce::AudioChannelSet::stereo();
    }

    void ACNABreaksAudioProcessor::resetScheduler()
    {
        for (auto& hit : pendingHits)
            hit = { };

        for (auto& ordinal : lastOrdinal)
            ordinal = std::numeric_limits<long long>::min();

        for (auto& step : playheadStep)
            step.store (0);

        internalPpq = 0.0;
        chainIndex = 0;
        lastChainBar = -1.0;
        currentPpq.store (0.0);
        activeVoiceCount.store (0);
        sampleAuditionSeconds.store (0.0);
        wholeSampleSolo.store (false);
    }

    float ACNABreaksAudioProcessor::readParam (const char* id) const
    {
        if (auto* value = parameters.getRawParameterValue (id))
            return value->load();

        return 0.0f;
    }

    PlaybackSettings ACNABreaksAudioProcessor::makePlaybackSettings() const
    {
        PlaybackSettings settings;
        settings.pitchSemitones = readParam ("pitch");
        settings.bitDepth = (int) readParam ("bitDepth");
        settings.crush = (int) readParam ("srcrush");
        settings.attackSamples = juce::jmax (1, (int) (readParam ("attack") * 0.001f * (float) hostSampleRate));
        settings.releaseSamples = juce::jmax (1, (int) (readParam ("release") * 0.001f * (float) hostSampleRate));
        settings.interpolation = (Interpolation) juce::jlimit (0, 2, (int) readParam ("interpolation"));
        settings.loop = (int) readParam ("loopMode") == 1;
        settings.vintageModel = (int) readParam ("samplerModel");
        settings.vintageAmount = readParam ("vintageAmount") / 100.0f;
        return settings;
    }

    BassParams ACNABreaksAudioProcessor::makeBassParams() const
    {
        BassParams params;
        params.enabled = readParam ("bassEnabled") > 0.5f;
        params.rootNote = juce::jlimit (21, 48, (int) readParam ("bassRoot"));
        params.waveform = (int) readParam ("bassWave");
        params.cutoffHz = readParam ("bassCutoff");
        params.drive = readParam ("bassDrive") / 100.0f;
        params.glide = readParam ("bassGlide") / 100.0f;
        params.level = readParam ("bassLevel") / 100.0f;
        params.pattern = (int) readParam ("bassPattern");
        params.seed = (int) readParam ("bassSeed");
        params.bpm = juce::jlimit (30.0, 300.0, currentBpm.load());
        return params;
    }

    //==============================================================================
    bool ACNABreaksAudioProcessor::loadSample (const juce::File& file)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();

        auto reader = std::unique_ptr<juce::AudioFormatReader> (formats.createReaderFor (file));

        if (reader == nullptr || reader->lengthInSamples <= 0)
            return false;

        const auto length = (int) juce::jmin<juce::int64> (reader->lengthInSamples,
                                                          (juce::int64) (reader->sampleRate * 120.0));

        juce::AudioBuffer<float> loaded (2, length);
        loaded.clear();

        if (reader->numChannels == 1)
        {
            reader->read (&loaded, 0, length, 0, true, false);
            loaded.copyFrom (1, 0, loaded, 0, 0, length);
        }
        else
        {
            reader->read (&loaded, 0, length, 0, true, true);
        }

        return loadSampleFromBuffer (loaded, reader->sampleRate, file.getFileName(),
                                     file.getFullPathName(), sliceSensitivity.load());
    }

    bool ACNABreaksAudioProcessor::loadSampleFromBuffer (const juce::AudioBuffer<float>& buffer,
                                                         double sourceRate,
                                                         const juce::String& displayName,
                                                         const juce::String& filePath,
                                                         int sensitivity)
    {
        if (buffer.getNumSamples() <= 0)
            return false;

        juce::AudioBuffer<float> stereo (2, buffer.getNumSamples());
        stereo.clear();

        if (buffer.getNumChannels() == 1)
        {
            stereo.copyFrom (0, 0, buffer, 0, 0, buffer.getNumSamples());
            stereo.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());
        }
        else
        {
            for (int channel = 0; channel < 2; ++channel)
                stereo.copyFrom (channel, 0, buffer, channel, 0, buffer.getNumSamples());
        }

        auto loaded = BreakSample::fromAudioBuffer (stereo, sourceRate, displayName, filePath, sensitivity);

        if (loaded == nullptr)
            return false;

        publishSample (loaded);

        if (! sessionHasPatternEdits)
        {
            patterns.seedBasic (*loaded);
            setPatternSlot (0);
        }

        schedulerResetRequest.store (true);
        return true;
    }

    void ACNABreaksAudioProcessor::publishSample (std::shared_ptr<const BreakSample> sample)
    {
        heldSample = std::move (sample);
        liveSample.store (heldSample);

        const juce::ScopedLock lock (sliceChainLock);
        sliceChain.clear();

        if (heldSample != nullptr)
            for (int index = 0; index < heldSample->numSlices(); ++index)
                sliceChain.push_back (index);

        sliceChainRevision.fetch_add (1);
    }

    juce::String ACNABreaksAudioProcessor::getSampleName() const
    {
        return heldSample != nullptr ? heldSample->name : "NO SAMPLE LOADED";
    }

    int ACNABreaksAudioProcessor::getSliceCount() const
    {
        return heldSample != nullptr ? heldSample->numSlices() : 0;
    }

    std::vector<int> ACNABreaksAudioProcessor::getSliceMarkers() const
    {
        std::vector<int> markers;

        if (heldSample == nullptr)
            return markers;

        for (const auto& slice : heldSample->slices)
            markers.push_back (slice.start);

        if (! heldSample->slices.empty())
            markers.push_back (heldSample->slices.back().end);

        return markers;
    }

    void ACNABreaksAudioProcessor::setSliceMarkers (const std::vector<int>& markers)
    {
        const auto current = liveSample.load();

        if (current == nullptr)
            return;

        auto snapped = markers;
        std::sort (snapped.begin(), snapped.end());
        snapped.erase (std::unique (snapped.begin(), snapped.end()), snapped.end());

        // Snap interior boundaries to the nearest zero crossing (within 96 samples).
        for (size_t index = 1; index + 1 < snapped.size(); ++index)
        {
            const auto minimum = snapped[index - 1] + 1;
            const auto maximum = snapped[index + 1] - 1;
            auto position = juce::jlimit (minimum, maximum, snapped[index]);
            auto best = position;
            auto bestDistance = 97;

            for (int delta = 0; delta <= 96; ++delta)
            {
                for (const auto candidate : { position - delta, position + delta })
                {
                    if (candidate <= minimum || candidate >= maximum || candidate >= current->length())
                        continue;

                    const auto a = current->sample (0, candidate);
                    const auto b = current->sample (0, candidate - 1);

                    if (a == 0.0f || (a >= 0.0f) != (b >= 0.0f))
                    {
                        if (delta < bestDistance)
                        {
                            bestDistance = delta;
                            best = candidate;
                        }
                    }
                }
            }

            snapped[index] = best;
        }

        if (auto updated = current->cloneWithMarkers (snapped))
            publishSample (updated);
    }

    void ACNABreaksAudioProcessor::detectSlices (int sensitivity)
    {
        const auto current = liveSample.load();

        if (current == nullptr)
            return;

        auto analysed = std::make_shared<BreakSample> (*current);
        analysed->analyse (juce::jlimit (0, 100, sensitivity));
        publishSample (analysed);
    }

    void ACNABreaksAudioProcessor::updateSlice (int index, const Slice& slice)
    {
        const auto current = liveSample.load();

        if (current == nullptr || ! juce::isPositiveAndBelow (index, current->numSlices()))
            return;

        auto slices = current->slices;
        auto updated = slice;
        const auto total = current->length();
        updated.start = juce::jlimit (0, juce::jmax (0, total - 1), updated.start);
        updated.end = juce::jlimit (updated.start + 1, total, updated.end);
        slices[(size_t) index] = updated;
        publishSample (current->cloneWithSlices (std::move (slices)));
    }

    void ACNABreaksAudioProcessor::auditionSlice (int index, float velocity)
    {
        const auto current = liveSample.load();

        if (current == nullptr || current->getSlice (index) == nullptr)
            return;

        auditionVelocity.store (juce::jlimit (0.0f, 1.0f, velocity));
        auditionRequest.store (index);

        const auto* slice = current->getSlice (index);
        sampleAuditionSeconds.store ((double) slice->length() / juce::jmax (1.0, current->sourceSampleRate));
    }

    void ACNABreaksAudioProcessor::auditionWholeSample (float velocity)
    {
        if (liveSample.load() == nullptr)
            return;

        auditionVelocity.store (juce::jlimit (0.0f, 1.0f, velocity));

        // Auditioning the raw break is a solo action: stop the pattern transport
        // and any active voices so the source is unambiguous.
        previewEnabled.store (false);
        panicRequest.store (true);
        transportMuted.store (true);
        wholeSampleAuditionRequest.store (true);

        if (auto* parameter = parameters.getParameter ("play"))
            parameter->setValueNotifyingHost (0.0f);
    }

    //==============================================================================
    PatternEvent ACNABreaksAudioProcessor::getEvent (int pattern, int lane, int step) const
    {
        return patterns.getEvent (pattern, lane, step);
    }

    void ACNABreaksAudioProcessor::setEvent (int pattern, int lane, int step, const PatternEvent& event)
    {
        sessionHasPatternEdits = true;
        patterns.setEvent (pattern, lane, step, event);
    }

    int ACNABreaksAudioProcessor::getLaneLength (int pattern, int lane) const
    {
        juce::ignoreUnused (pattern);

        if (! juce::isPositiveAndBelow (lane, numLanes))
            return 16;

        if (auto* value = parameters.getRawParameterValue (laneParamId (lane, "length")))
            return juce::jlimit (1, maxSteps, (int) value->load());

        return 16;
    }

    void ACNABreaksAudioProcessor::setLaneLength (int pattern, int lane, int length)
    {
        sessionHasPatternEdits = true;
        if (! juce::isPositiveAndBelow (lane, numLanes))
            return;

        length = juce::jlimit (1, maxSteps, length);

        if (auto* parameter = parameters.getParameter (laneParamId (lane, "length")))
            parameter->setValueNotifyingHost (parameter->convertTo0to1 ((float) length));

        patterns.setLaneLength (juce::jlimit (0, numPatterns - 1, pattern), lane, length);
    }

    int ACNABreaksAudioProcessor::getPatternSlotParameter() const
    {
        return juce::jlimit (0, numPatterns - 1, (int) readParam ("patternSlot"));
    }

    int ACNABreaksAudioProcessor::getActivePattern() const
    {
        const auto overrideValue = patternOverride.load();
        return juce::jlimit (0, numPatterns - 1,
                             overrideValue >= 0 ? overrideValue : getPatternSlotParameter());
    }

    void ACNABreaksAudioProcessor::setPatternSlot (int slot)
    {
        slot = juce::jlimit (0, numPatterns - 1, slot);
        patternOverride.store (-1);

        if (auto* parameter = parameters.getParameter ("patternSlot"))
            parameter->setValueNotifyingHost (parameter->convertTo0to1 ((float) slot));
    }

    void ACNABreaksAudioProcessor::syncPatternLaneLengths (int pattern)
    {
        for (int lane = 0; lane < numLanes; ++lane)
            patterns.setLaneLength (pattern, lane, getLaneLength (pattern, lane));
    }

    void ACNABreaksAudioProcessor::generatePattern()
    {
        sessionHasPatternEdits = true;
        const auto sample = liveSample.load();

        if (sample == nullptr)
            return;

        syncPatternLaneLengths (getActivePattern());

        GenerationLocks locks;
        locks.kick = readParam ("lockKick") > 0.5f;
        locks.snare = readParam ("lockSnare") > 0.5f;
        locks.pitch = readParam ("lockPitch") > 0.5f;
        locks.slices = readParam ("lockSlices") > 0.5f;
        locks.groove = readParam ("lockGroove") > 0.5f;

        const auto mode = (int) readParam ("mutationMode");
        const auto amount = readParam ("mutationAmount") / 100.0f;
        const auto seed = (int) readParam ("mutationSeed");

        patterns.generate (getActivePattern(), *sample, locks, mode, amount, seed);
        pushHistory ("GENERATE  " + mutationModeNames()[juce::jlimit (0, 3, mode)]
                     + "  /  SEED " + juce::String (seed));
    }

    void ACNABreaksAudioProcessor::mutatePattern()
    {
        sessionHasPatternEdits = true;
        const auto sample = liveSample.load();

        if (sample == nullptr)
            return;

        syncPatternLaneLengths (getActivePattern());

        GenerationLocks locks;
        locks.kick = readParam ("lockKick") > 0.5f;
        locks.snare = readParam ("lockSnare") > 0.5f;
        locks.pitch = readParam ("lockPitch") > 0.5f;
        locks.slices = readParam ("lockSlices") > 0.5f;
        locks.groove = readParam ("lockGroove") > 0.5f;

        const auto amount = readParam ("mutationAmount") / 100.0f;
        const auto seed = (int) readParam ("mutationSeed") + juce::Random::getSystemRandom().nextInt (9973);

        patterns.mutate (getActivePattern(), *sample, locks, amount, seed);
        pushHistory ("MUTATE  /  SEED " + juce::String (seed));
    }

    void ACNABreaksAudioProcessor::generateFill()
    {
        sessionHasPatternEdits = true;
        const auto sample = liveSample.load();

        if (sample == nullptr)
            return;

        syncPatternLaneLengths (getActivePattern());

        const auto amount = readParam ("fillAmount") / 100.0f;
        const auto seed = (int) readParam ("mutationSeed") + juce::Random::getSystemRandom().nextInt (9973);
        patterns.fill (getActivePattern(), *sample, amount, seed);
        pushHistory ("FILL  /  " + juce::String (juce::roundToInt (amount * 100.0f)) + " %");
    }

    void ACNABreaksAudioProcessor::clearActivePattern()
    {
        sessionHasPatternEdits = true;
        patterns.clearPattern (getActivePattern());
    }

    int ACNABreaksAudioProcessor::getPlayheadStep (int lane) const
    {
        if (! juce::isPositiveAndBelow (lane, numLanes))
            return -1;

        return playheadStep[(size_t) lane].load();
    }

    int ACNABreaksAudioProcessor::getChainSlot (int index) const
    {
        if (! juce::isPositiveAndBelow (index, numPatterns))
            return 0;

        return chainPatterns[(size_t) index].load();
    }

    void ACNABreaksAudioProcessor::setChainSlot (int index, int pattern)
    {
        if (! juce::isPositiveAndBelow (index, numPatterns))
            return;

        chainPatterns[(size_t) index].store (juce::jlimit (0, numPatterns - 1, pattern));
    }

    //==============================================================================
    void ACNABreaksAudioProcessor::pushHistory (const juce::String& label)
    {
        HistoryEntry entry;
        entry.label = label;
        entry.pattern = getActivePattern();
        entry.seed = (int) readParam ("mutationSeed");
        entry.mode = (int) readParam ("mutationMode");
        entry.data = patterns.capture (entry.pattern);

        const juce::ScopedLock lock (historyLock);
        history.insert (history.begin(), std::move (entry));

        if ((int) history.size() > maxHistory)
            history.resize ((size_t) maxHistory);
    }

    int ACNABreaksAudioProcessor::getHistoryCount() const
    {
        const juce::ScopedLock lock (historyLock);
        return (int) history.size();
    }

    HistoryEntry ACNABreaksAudioProcessor::getHistoryEntry (int index) const
    {
        const juce::ScopedLock lock (historyLock);

        if (juce::isPositiveAndBelow (index, (int) history.size()))
            return history[(size_t) index];

        return { };
    }

    void ACNABreaksAudioProcessor::recallHistory (int index)
    {
        sessionHasPatternEdits = true;
        const juce::ScopedLock lock (historyLock);

        if (! juce::isPositiveAndBelow (index, (int) history.size()))
            return;

        patterns.apply (getActivePattern(), history[(size_t) index].data);
    }

    void ACNABreaksAudioProcessor::toggleHistoryFavourite (int index)
    {
        const juce::ScopedLock lock (historyLock);

        if (juce::isPositiveAndBelow (index, (int) history.size()))
            history[(size_t) index].favourite = ! history[(size_t) index].favourite;
    }

    void ACNABreaksAudioProcessor::clearHistory()
    {
        const juce::ScopedLock lock (historyLock);
        history.clear();
    }

    //==============================================================================
    juce::String ACNABreaksAudioProcessor::getTransportStatus() const
    {
        if (isSampleAuditioning())
            return "SAMPLE AUDITION";

        if (isTransportRunning())
            return isHostPlaying() ? "PATTERN / HOST SYNC" : "PATTERN / INTERNAL";

        return "STOPPED";
    }

    void ACNABreaksAudioProcessor::panic()
    {
        previewEnabled.store (false);
        panicRequest.store (true);
        transportMuted.store (true);
        sampleAuditionSeconds.store (0.0);
        wholeSampleSolo.store (false);

        if (auto* parameter = parameters.getParameter ("play"))
            parameter->setValueNotifyingHost (0.0f);

        if (auto* parameter = parameters.getParameter ("chainEnabled"))
            parameter->setValueNotifyingHost (0.0f);
    }

    void ACNABreaksAudioProcessor::stopTransport()
    {
        previewEnabled.store (false);
        transportStopRequest.store (true);
        transportMuted.store (true);
        sampleAuditionSeconds.store (0.0);
        wholeSampleSolo.store (false);

        if (auto* parameter = parameters.getParameter ("play"))
            parameter->setValueNotifyingHost (0.0f);
    }

    void ACNABreaksAudioProcessor::rewindTransport()
    {
        rewindRequest.store (true);
    }

    void ACNABreaksAudioProcessor::initializeSession()
    {
        transportMuted.store (false);
        wholeSampleSolo.store (false);
        previewEnabled.store (false);
        sampleAuditionSeconds.store (0.0);
        panicRequest.store (true);
        schedulerResetRequest.store (true);

        publishSample (nullptr);

        {
            const juce::ScopedLock lock (historyLock);
            history.clear();
        }

        patterns.clearAll();
        song.clear();
        bass.reset();
        activeSongSection.store (0);
        songModeWasActive = false;

        {
            const juce::ScopedLock lock (sliceChainLock);
            sliceChain.clear();
            sliceChainRevision.fetch_add (1);
        }

        for (auto* parameter : getParameters())
            if (parameter != nullptr)
                parameter->setValueNotifyingHost (parameter->getDefaultValue());

        for (int index = 0; index < numPatterns; ++index)
            chainPatterns[(size_t) index].store (index);

        patternOverride.store (-1);
        lastParamPattern = 0;
        sessionHasPatternEdits = false;
        sliceSensitivity.store (55);
        currentPpq.store (0.0);
        internalPpq = 0.0;
    }

    //==============================================================================
    void ACNABreaksAudioProcessor::startSequencer()
    {
        transportMuted.store (false);
        wholeSampleSolo.store (false);
        previewEnabled.store (false);
        sampleAuditionSeconds.store (0.0);
        wholeSampleAuditionRequest.store (false);
        auditionRequest.store (-1);
        stopVoicesRequest.store (true);

        if (auto* parameter = parameters.getParameter ("play"))
            parameter->setValueNotifyingHost (1.0f);
    }

    void ACNABreaksAudioProcessor::handleMidi (const juce::MidiBuffer& midi, const BlockState& state,
                                                const BreakSample* sample, int numSamples)
    {
        juce::ignoreUnused (numSamples);

        for (const auto metadata : midi)
        {
            const auto message = metadata.getMessage();

            if (message.isNoteOn() && sample != nullptr)
            {
                const auto slice = message.getNoteNumber() - 36;

                if (slice >= 0 && slice < sample->numSlices())
                {
                    PendingHit hit;
                    hit.ppq = state.ppqStart;
                    hit.lane = 0;
                    hit.note = slice;
                    hit.velocity = message.getFloatVelocity();
                    triggerHit (state, sample, hit, 0);
                }
            }
            else if (message.isProgramChange())
            {
                patternOverride.store (message.getProgramChangeNumber() % numPatterns);
            }
            else if (message.isAllNotesOff() || message.isAllSoundOff())
            {
                sampler.stopAll();
            }
        }
    }

    void ACNABreaksAudioProcessor::addHit (const BlockState& state, int lane, int note, float velocity,
                                           int command, int value, double ppq, bool cut)
    {
        juce::ignoreUnused (state);

        for (auto& hit : pendingHits)
        {
            if (hit.active)
                continue;

            hit.active = true;
            hit.ppq = juce::jmax (0.0, ppq);
            hit.lane = lane;
            hit.note = note;
            hit.velocity = velocity;
            hit.command = command;
            hit.value = value;
            hit.cut = cut;
            return;
        }
    }

    void ACNABreaksAudioProcessor::scheduleLane (const BlockState& state, const BreakSample* sample, int lane,
                                                 int numSamples)
    {
        juce::ignoreUnused (sample);

        const auto stepPpq = 0.25 / juce::jmax (0.25f, state.laneRate[(size_t) lane]);
        const auto length = juce::jmax (1, state.laneLength[(size_t) lane]);
        const auto blockEnd = state.ppqStart + (double) numSamples * state.ppqPerSample;

        const auto firstOrdinal = (long long) std::floor ((state.ppqStart - stepPpq * 1.5) / stepPpq);
        const auto lastOrdinalToCheck = (long long) std::floor (blockEnd / stepPpq) + 1;

        for (auto ordinal = firstOrdinal; ordinal <= lastOrdinalToCheck; ++ordinal)
        {
            if (ordinal <= lastOrdinal[(size_t) lane])
                continue;

            if (ordinal < 0)
            {
                lastOrdinal[(size_t) lane] = ordinal;
                continue;
            }

            auto step = (int) (ordinal % length);
            if (step < 0)
                step += length;

            const auto event = patterns.getEvent (state.pattern, lane, step);

            if (event.isEmpty())
            {
                lastOrdinal[(size_t) lane] = ordinal;
                continue;
            }

            const auto basePpq = (double) ordinal * stepPpq;
            const auto swingOffset = (step % 2 == 1) ? (double) state.swing * 0.45 * stepPpq : 0.0;
            const auto microOffset = (double) event.micro / 100.0 * stepPpq * 0.25;
            const auto humanOffset = (double) state.humanise / 100.0 * stepPpq * 0.08
                                   * (((hitHash (state.seed, state.pattern, lane, ordinal) % 2001) / 1000.0) - 1.0);
            auto when = basePpq + swingOffset + microOffset + humanOffset;

            if (when < state.ppqStart - stepPpq * 0.75)
            {
                lastOrdinal[(size_t) lane] = ordinal;
                continue;
            }

            auto probability = event.probability;

            if (event.command == TrackerCommand::probability)
                probability = (event.value * 100) / 255;

            if (probability < 100)
            {
                const auto roll = hitHash (state.seed, state.pattern, lane, ordinal) % 100;

                if ((int) roll >= probability)
                {
                    lastOrdinal[(size_t) lane] = ordinal;
                    continue;
                }
            }

            auto command = event.command;
            auto value = event.value;

            if (command == TrackerCommand::delay)
                when += (double) value / 255.0 * stepPpq * 0.5;

            auto repeats = 1;

            if (command == TrackerCommand::retrigger || command == TrackerCommand::ratchet
                || command == TrackerCommand::roll)
                repeats = juce::jlimit (1, 12, 2 + value / 32);

            const auto spacing = stepPpq / (double) juce::jmax (1, repeats);

            for (int repeat = 0; repeat < repeats; ++repeat)
            {
                const auto hitPpq = when + spacing * (double) repeat;

                if (repeat == 0 || hitPpq >= state.ppqStart)
                    addHit (state, lane, event.note, (float) event.velocity / 127.0f,
                            (int) command, value, hitPpq);
            }

            lastOrdinal[(size_t) lane] = ordinal;
        }
    }

    void ACNABreaksAudioProcessor::triggerHit (const BlockState& state, const BreakSample* sample,
                                               const PendingHit& hit, int delaySamples)
    {
        if (hit.cut)
        {
            sampler.stopAll();
            return;
        }

        if (sample == nullptr || hit.note < 0 || hit.note >= sample->numSlices())
            return;

        if (state.laneMute[(size_t) juce::jlimit (0, numLanes - 1, hit.lane)])
            return;

        auto settings = state.baseSettings;

        switch ((TrackerCommand) hit.command)
        {
            case TrackerCommand::reverse:
                settings.reverse = ! settings.reverse;
                break;

            case TrackerCommand::offset:
                settings.offsetFraction = (float) hit.value / 255.0f;
                break;

            case TrackerCommand::pitch:
                settings.pitchSemitones += (float) (hit.value > 127 ? hit.value - 256 : hit.value);
                break;

            case TrackerCommand::volume:
                settings.gain *= juce::jlimit (0.0f, 1.0f, (float) hit.value / 127.0f);
                break;

            case TrackerCommand::filter:
                settings.filterAmount = (float) hit.value / 255.0f;
                break;

            case TrackerCommand::pan:
                settings.pan += (float) (hit.value - 128) / 128.0f;
                break;

            case TrackerCommand::cut:
                sampler.stopAll();
                return;

            default:
                break;
        }

        settings.pan = juce::jlimit (-1.0f, 1.0f, settings.pan + state.lanePan[(size_t) hit.lane]);
        settings.delaySamples = juce::jmax (0, delaySamples);

        // Each tracker lane is monophonic: a new hit chokes the previous voice on
        // that lane so dense generated patterns do not pile into noise.
        sampler.stopLane (hit.lane);
        sampler.trigger (*sample, hit.note, hit.velocity, state.laneGain[(size_t) hit.lane],
                         0.0f, settings, hit.lane);
    }

    void ACNABreaksAudioProcessor::processPending (const BlockState& state, const BreakSample* sample,
                                                   int numSamples)
    {
        const auto blockEnd = state.ppqStart + (double) numSamples * state.ppqPerSample;

        for (auto& hit : pendingHits)
        {
            if (! hit.active)
                continue;

            if (hit.ppq > blockEnd + 4.0)
            {
                hit.active = false;
                continue;
            }

            if (hit.ppq > blockEnd)
                continue;

            auto offset = (int) std::llround ((hit.ppq - state.ppqStart) / state.ppqPerSample);
            offset = juce::jlimit (0, juce::jmax (0, numSamples - 1), offset);
            triggerHit (state, sample, hit, offset);
            hit.active = false;
        }
    }

    //==============================================================================
    void ACNABreaksAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
    {
        juce::ScopedNoDenormals noDenormals;
        buffer.clear();

        const auto numSamples = buffer.getNumSamples();

        if (numSamples <= 0)
            return;

        const auto sample = liveSample.load();

        juce::AudioPlayHead::PositionInfo info;
        bool hasPosition = false;

        if (auto* playHead = getPlayHead())
            if (auto position = playHead->getPosition())
            {
                info = *position;
                hasPosition = true;
            }

        const auto hostBpm = info.getBpm().orFallback (0.0);
        const auto hostPpq = info.getPpqPosition();
        const auto hostIsPlaying = info.getIsPlaying();

        if (hasPosition)
        {
            if (auto signature = info.getTimeSignature())
            {
                const auto numerator = juce::jlimit (1, 32, signature->numerator);
                const auto denominator = juce::jlimit (1, 32, signature->denominator);
                timeSignatureNumerator.store (numerator);
                timeSignatureDenominator.store (denominator);
                barLengthBeats.store ((float) numerator * 4.0f / (float) denominator);
            }
        }

        const auto tempoSync = readParam ("tempoSync") > 0.5f;
        const auto dawSync = readParam ("dawSync") > 0.5f;
        const auto internalRun = readParam ("play") > 0.5f;
        const auto preview = previewEnabled.load();

        const auto bpm = juce::jlimit (30.0, 300.0, tempoSync && hostBpm > 1.0 ? hostBpm : readParam ("tempo"));
        const auto useHostClock = dawSync && hostIsPlaying && hostPpq.hasValue();
        auto playing = preview || internalRun || (dawSync && hostIsPlaying);

        if (internalRun)
            transportMuted.store (false);

        if (transportMuted.load())
            playing = false;

        if (wholeSampleSolo.load())
            playing = false;

        currentBpm.store (bpm);
        hostPlaying.store (hostIsPlaying);
        hostTempoActive.store (tempoSync && hostBpm > 1.0);
        transportRunning.store (playing);

        double ppqStart = useHostClock ? *hostPpq : internalPpq;

        if (transportStopRequest.exchange (false))
        {
            playing = false;
            transportRunning.store (false);
            sampler.stopAll();
            bass.reset();
            sampleAuditionSeconds.store (0.0);
            wholeSampleSolo.store (false);

            for (auto& hit : pendingHits)
                hit.active = false;

            for (auto& ordinal : lastOrdinal)
                ordinal = std::numeric_limits<long long>::min();

            for (auto& step : playheadStep)
                step.store (-1);
        }

        if (rewindRequest.exchange (false))
        {
            internalPpq = 0.0;
            currentPpq.store (0.0);
            chainIndex = 0;
            lastChainBar = -1.0;
            activeSongSection.store (0);
            bass.reset();

            if (! useHostClock)
                ppqStart = 0.0;

            for (auto& hit : pendingHits)
                hit.active = false;

            for (auto& ordinal : lastOrdinal)
                ordinal = std::numeric_limits<long long>::min();

            for (auto& step : playheadStep)
                step.store (-1);
        }

        if (! playing)
        {
            for (auto& ordinal : lastOrdinal)
                ordinal = std::numeric_limits<long long>::min();

            for (auto& hit : pendingHits)
                hit.active = false;

            for (auto& step : playheadStep)
                step.store (-1);

            lastChainBar = -1.0;
        }
        else if (std::abs (ppqStart - currentPpq.load()) > 4.0)
        {
            for (auto& ordinal : lastOrdinal)
                ordinal = std::numeric_limits<long long>::min();

            for (auto& hit : pendingHits)
                hit.active = false;
        }

        BlockState state;
        state.bpm = bpm;
        state.ppqStart = ppqStart;
        state.ppqPerSample = bpm / (60.0 * hostSampleRate);
        state.seed = (int) readParam ("mutationSeed");
        state.swing = readParam ("swing");
        state.humanise = readParam ("humanise");
        state.baseSettings = makePlaybackSettings();

        const auto paramPattern = getPatternSlotParameter();

        if (paramPattern != lastParamPattern)
        {
            patternOverride.store (-1);
            lastParamPattern = paramPattern;
        }

        const auto chainEnabled = readParam ("chainEnabled") > 0.5f;
        const auto songMode = readParam ("songMode") > 0.5f;

        if (songMode != songModeWasActive)
        {
            if (! songMode)
                patternOverride.store (-1);

            songModeWasActive = songMode;
            lastChainBar = -1.0;
        }

        auto sectionBreakOn = true;

        if (songMode && playing)
        {
            const auto barLength = (double) juce::jmax (0.25f, barLengthBeats.load());
            const auto bar = (int) std::floor (ppqStart / barLength);
            const auto section = song.getSectionAtBar (bar);
            patternOverride.store (song.getSectionPattern (section));
            activeSongSection.store (section);
            sectionBreakOn = song.isSectionBreakOn (section);
            lastChainBar = -1.0;
        }
        else if (chainEnabled && playing && ! songMode)
        {
            const auto bar = std::floor (ppqStart / (double) juce::jmax (0.25f, barLengthBeats.load()));

            if (bar != lastChainBar)
            {
                chainIndex = lastChainBar < 0.0 ? 0 : (chainIndex + 1) % numPatterns;
                patternOverride.store (chainPatterns[(size_t) chainIndex].load());
                lastChainBar = bar;
            }
        }
        else if (! chainEnabled && ! songMode)
        {
            lastChainBar = -1.0;
        }

        state.breakEnabled = sectionBreakOn;

        if (playing && ! sectionBreakOn && breakEnabledWasOn)
            sampler.stopAll();

        breakEnabledWasOn = ! playing || sectionBreakOn;

        if (! playing)
            activeSongSection.store (0);

        state.pattern = juce::jlimit (0, numPatterns - 1,
                                      patternOverride.load() >= 0 ? patternOverride.load() : paramPattern);

        for (int lane = 0; lane < numLanes; ++lane)
        {
            const auto& pointers = laneParameterPointers[(size_t) lane];
            state.laneGain[(size_t) lane] = juce::jlimit (0.0f, 1.0f, pointers.level != nullptr ? pointers.level->load() : 0.8f);
            state.lanePan[(size_t) lane] = juce::jlimit (-1.0f, 1.0f, pointers.pan != nullptr ? pointers.pan->load() : 0.0f);
            state.laneMute[(size_t) lane] = pointers.mute != nullptr && pointers.mute->load() > 0.5f;
            state.laneLength[(size_t) lane] = juce::jlimit (1, maxSteps, pointers.length != nullptr ? (int) pointers.length->load() : 16);
            state.laneRate[(size_t) lane] = laneRateValue (pointers.rate != nullptr ? (int) pointers.rate->load() : 1);
        }

        handleMidi (midi, state, sample.get(), numSamples);

        if (schedulerResetRequest.exchange (false))
        {
            for (auto& hit : pendingHits)
                hit.active = false;

            for (auto& ordinal : lastOrdinal)
                ordinal = std::numeric_limits<long long>::min();

            for (auto& step : playheadStep)
                step.store (-1);

            internalPpq = 0.0;
            chainIndex = 0;
            lastChainBar = -1.0;
            activeSongSection.store (0);
            bass.reset();
            currentPpq.store (0.0);

            if (! useHostClock)
            {
                ppqStart = 0.0;
                state.ppqStart = 0.0;
            }
        }

        if (panicRequest.exchange (false))
        {
            sampler.stopAll();
            bass.stopAll();
            playing = false;
            transportRunning.store (false);

            for (auto& hit : pendingHits)
                hit.active = false;
        }

        if (stopVoicesRequest.exchange (false))
        {
            sampler.stopAll();
            bass.reset();

            for (auto& hit : pendingHits)
                hit.active = false;
        }

        const auto audition = auditionRequest.exchange (-1);

        if (audition >= 0 && sample != nullptr)
            sampler.trigger (*sample, audition, auditionVelocity.load(), 1.0f, 0.0f,
                             state.baseSettings, -1);

        if (wholeSampleAuditionRequest.exchange (false) && sample != nullptr)
        {
            sampler.triggerWholeSample (*sample, auditionVelocity.load(), 1.0f, 0.0f, state.baseSettings);
            sampleAuditionSeconds.store ((double) sample->length() / juce::jmax (1.0, sample->sourceSampleRate));
            wholeSampleSolo.store (true);
        }

        const auto auditionRemaining = sampleAuditionSeconds.load();

        if (auditionRemaining > 0.0)
        {
            const auto remaining = juce::jmax (0.0, auditionRemaining - (double) numSamples / hostSampleRate);
            sampleAuditionSeconds.store (remaining);

            if (remaining <= 0.0)
                wholeSampleSolo.store (false);
        }

        if (playing)
        {
            for (int lane = 0; lane < numLanes; ++lane)
            {
                if (state.breakEnabled)
                    scheduleLane (state, sample.get(), lane, numSamples);

                const auto stepPpq = 0.25 / juce::jmax (0.25f, state.laneRate[(size_t) lane]);
                const auto ordinal = (long long) std::floor (ppqStart / stepPpq);
                auto step = (int) (ordinal % juce::jmax (1, state.laneLength[(size_t) lane]));

                if (step < 0)
                    step += state.laneLength[(size_t) lane];

                playheadStep[(size_t) lane].store (step);
            }

            if (state.breakEnabled)
                processPending (state, sample.get(), numSamples);
            else
                for (auto& hit : pendingHits)
                    hit.active = false;
        }

        sampler.render (buffer, sample.get(), 0, numSamples,
                        sample != nullptr ? sample->generation : -1);

        auto bassParams = makeBassParams();
        bassParams.enabled = bassParams.enabled && playing;

        if (songMode && playing)
        {
            const auto section = activeSongSection.load();
            const auto sectionPattern = song.getSectionBassPattern (section);

            if (sectionPattern >= 0)
                bassParams.pattern = sectionPattern;

            bassParams.rootNote = juce::jlimit (21, 48, bassParams.rootNote
                                                         + song.getSectionBassTranspose (section));
            bassParams.enabled = bassParams.enabled && song.isSectionBassOn (section);
        }
        bass.process (buffer, 0, numSamples, bassParams,
                      state.ppqStart, state.ppqPerSample);

        activeVoiceCount.store (sampler.getActiveVoiceCount() + bass.getActiveVoiceCount());

        processMaster (buffer, state, numSamples);

        if (playing && ! useHostClock)
            internalPpq += (double) numSamples * state.ppqPerSample;

        currentPpq.store (ppqStart);
    }

    void ACNABreaksAudioProcessor::processMaster (juce::AudioBuffer<float>& buffer,
                                                  const BlockState& state, int numSamples)
    {
        const auto channels = buffer.getNumChannels();
        const auto outputGain = juce::Decibels::decibelsToGain (readParam ("output"));
        const auto ceiling = juce::jlimit (0.05f, 1.0f,
                                           juce::Decibels::decibelsToGain (readParam ("ceiling")));

        if (processingBypassed.load())
        {
            float peak = 0.0f;

            for (int sample = 0; sample < numSamples; ++sample)
                for (int channel = 0; channel < channels; ++channel)
                {
                    auto value = buffer.getSample (channel, sample) * outputGain;

                    if (std::abs (value) > ceiling)
                        value = std::copysign (ceiling, value);

                    buffer.setSample (channel, sample, value);
                    peak = juce::jmax (peak, std::abs (value));
                }

            const auto previous = outputLevel.load();
            outputLevel.store (juce::jmax (peak, previous * 0.86f));
            return;
        }

        const auto cutoff = juce::jlimit (30.0f, 20000.0f,
                                          readParam ("cutoff") * (1.0f - readParam ("macro2") / 100.0f * 0.85f));
        const auto resonance = juce::jlimit (0.1f, 1.0f, readParam ("resonance"));
        masterFilter.setCutoffFrequency (cutoff);
        masterFilter.setResonance (0.5f + resonance * 3.5f);

        for (int channel = 0; channel < juce::jmin (2, channels); ++channel)
            for (int sample = 0; sample < numSamples; ++sample)
                buffer.setSample (channel, sample,
                                  masterFilter.processSample (channel, buffer.getSample (channel, sample)));

        const auto drive = juce::jlimit (0.0f, 1.0f, readParam ("drive") / 100.0f + readParam ("macro3") / 100.0f * 0.65f);
        const auto driveGain = 1.0f + drive * 7.0f;
        const auto driveNormalise = 1.0f / std::tanh (driveGain);

        if (drive > 0.0001f)
            for (int channel = 0; channel < channels; ++channel)
                for (int sample = 0; sample < numSamples; ++sample)
                    buffer.setSample (channel, sample,
                                      std::tanh (buffer.getSample (channel, sample) * driveGain) * driveNormalise);

        TapeParams tapeParams;
        tapeParams.amount = juce::jlimit (0.0f, 1.0f,
                                          readParam ("tapeAmount") / 100.0f + readParam ("macro1") / 100.0f * 0.65f);
        tapeParams.drive = readParam ("tapeDrive") / 100.0f;
        tapeParams.wow = readParam ("tapeWow") / 100.0f;
        tapeParams.flutter = readParam ("tapeFlutter") / 100.0f;
        tapeParams.hiss = readParam ("tapeHiss") / 100.0f;
        tapeParams.bias = readParam ("tapeBias") / 100.0f;
        tapeParams.headBump = readParam ("tapeHeadBump") / 100.0f;
        tapeParams.dropout = readParam ("tapeDropout") / 100.0f;
        tapeParams.tone = readParam ("tapeTone") / 100.0f;
        tapeParams.generations = (int) readParam ("tapeGenerations");
        tape.process (buffer, tapeParams);

        PerformanceFxParams fx;
        fx.mode = (int) readParam ("fxMode");
        fx.bpm = state.bpm;
        constexpr std::array<float, 5> fxDivisions { 0.25f, 0.5f, 1.0f, 2.0f, 4.0f };
        fx.divisionBeats = fxDivisions[(size_t) juce::jlimit (0, 4, (int) readParam ("fxDivision"))];
        fx.repeats = (int) readParam ("fxRepeats");
        fx.mix = readParam ("fxMix") / 100.0f;
        fx.feedback = readParam ("fxFeedback") / 100.0f;
        fx.tone = readParam ("fxTone") / 100.0f;
        fx.ringHz = readParam ("fxRate");
        fx.gate = readParam ("fxGate") / 100.0f;
        performanceFx.process (buffer, fx);

        SpectralParams spectralParams;
        spectralParams.freeze = readParam ("spectralFreeze") / 100.0f;
        spectralParams.smear = readParam ("spectralSmear") / 100.0f;
        spectralParams.shiftHz = readParam ("spectralShift");
        spectralParams.mix = readParam ("spectralMix") / 100.0f;
        spectral.process (buffer, spectralParams);

        const auto delayMix = juce::jlimit (0.0f, 1.0f, readParam ("delayMix") / 100.0f + readParam ("macro4") / 100.0f * 0.6f);

        if (delayMix > 0.0001f && channels >= 2)
        {
            constexpr std::array<double, 5> divisions { 0.5, 1.0, 0.75, 2.0, 4.0 };
            const auto division = divisions[(size_t) juce::jlimit (0, 4, (int) readParam ("delayDivision"))];
            const auto delaySamples = juce::jlimit (1.0f, (float) hostSampleRate * 2.4f,
                                                    (float) (hostSampleRate * 60.0 / state.bpm * division));
            const auto feedback = juce::jlimit (0.0f, 0.85f, readParam ("delayFeedback") / 100.0f);

            for (int sample = 0; sample < numSamples; ++sample)
            {
                const auto inputLeft = buffer.getSample (0, sample);
                const auto inputRight = buffer.getSample (1, sample);
                const auto delayedLeft = delayLines[0].popSample (0, delaySamples, true);
                const auto delayedRight = delayLines[1].popSample (1, delaySamples, true);

                delayLines[0].pushSample (0, inputLeft + delayedLeft * feedback);
                delayLines[1].pushSample (1, inputRight + delayedRight * feedback);

                buffer.setSample (0, sample, inputLeft * (1.0f - delayMix) + delayedLeft * delayMix);
                buffer.setSample (1, sample, inputRight * (1.0f - delayMix) + delayedRight * delayMix);
            }
        }

        const auto reverbMix = juce::jlimit (0.0f, 1.0f, readParam ("reverbMix") / 100.0f + readParam ("macro4") / 100.0f * 0.35f);

        if (reverbMix > 0.0001f && channels >= 2)
        {
            juce::Reverb::Parameters reverbParams;
            reverbParams.roomSize = juce::jlimit (0.0f, 1.0f, readParam ("reverbSize") / 100.0f);
            reverbParams.damping = juce::jlimit (0.0f, 1.0f, readParam ("reverbDamping") / 100.0f);
            reverbParams.wetLevel = reverbMix * 0.5f;
            reverbParams.dryLevel = 1.0f;
            reverbParams.width = juce::jlimit (0.0f, 1.0f, readParam ("reverbWidth") / 100.0f);
            reverbParams.freezeMode = 0.0f;
            reverb.setParameters (reverbParams);
            reverb.processStereo (buffer.getWritePointer (0), buffer.getWritePointer (1), numSamples);
        }

        const auto width = juce::jlimit (0.0f, 2.0f, readParam ("width") / 100.0f);

        if (channels >= 2 && std::abs (width - 1.0f) > 0.001f)
        {
            for (int sample = 0; sample < numSamples; ++sample)
            {
                const auto left = buffer.getSample (0, sample);
                const auto right = buffer.getSample (1, sample);
                const auto mid = (left + right) * 0.5f;
                const auto side = (left - right) * 0.5f * width;
                buffer.setSample (0, sample, mid + side);
                buffer.setSample (1, sample, mid - side);
            }
        }

        float peak = 0.0f;

        for (int sample = 0; sample < numSamples; ++sample)
        {
            for (int channel = 0; channel < channels; ++channel)
            {
                auto value = buffer.getSample (channel, sample) * outputGain;
                const auto magnitude = std::abs (value);

                if (magnitude > ceiling)
                    value = std::copysign (ceiling, value);

                buffer.setSample (channel, sample, value);
                peak = juce::jmax (peak, std::abs (value));
            }
        }

        const auto previous = outputLevel.load();
        outputLevel.store (juce::jmax (peak, previous * 0.86f));
    }

    //==============================================================================
    juce::AudioBuffer<float> ACNABreaksAudioProcessor::renderSequenceToBuffer (const std::vector<int>& patternOrder,
                                                                               int barsPerPattern,
                                                                               bool includeTail)
    {
        if (heldSample == nullptr || patternOrder.empty())
            return { };

        const auto bpm = juce::jlimit (30.0, 300.0, getCurrentBpm());
        const auto secondsPerBar = 60.0 / bpm * 4.0;
        const auto samplesPerBar = (int) std::llround (hostSampleRate * secondsPerBar);
        const auto segmentSamples = juce::jmax (1, samplesPerBar * juce::jmax (1, barsPerPattern));
        const auto tailSamples = includeTail ? (int) (hostSampleRate * 2.0) : 0;
        const auto totalSamples = segmentSamples * (int) patternOrder.size() + tailSamples;

        ACNABreaksAudioProcessor offline;
        juce::MemoryBlock state;
        getStateInformation (state);
        offline.setStateInformation (state.getData(), (int) state.getSize());
        offline.publishSample (heldSample);
        offline.prepareToPlay (hostSampleRate, 512);

        const auto latency = juce::jmax (0, offline.getLatencySamples());
        juce::AudioBuffer<float> rendered (2, totalSamples + latency);
        rendered.clear();

        const auto setParameter = [&offline] (const char* id, float value)
        {
            if (auto* parameter = offline.parameters.getParameter (id))
                parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
        };

        setParameter ("dawSync", 0.0f);
        setParameter ("tempoSync", 0.0f);
        setParameter ("chainEnabled", 0.0f);
        setParameter ("songMode", 0.0f);
        setParameter ("play", 1.0f);
        setParameter ("tempo", (float) bpm);

        juce::AudioBuffer<float> block (2, 512);
        juce::MidiBuffer emptyMidi;
        int writePosition = 0;

        for (auto pattern : patternOrder)
        {
            offline.patternOverride.store (juce::jlimit (0, numPatterns - 1, pattern));
            int done = 0;

            while (done < segmentSamples)
            {
                const auto chunk = juce::jmin (512, segmentSamples - done);
                block.setSize (2, chunk, false, false, true);
                block.clear();
                emptyMidi.clear();
                offline.processBlock (block, emptyMidi);

                for (int channel = 0; channel < 2; ++channel)
                    rendered.copyFrom (channel, writePosition, block, channel, 0, chunk);

                writePosition += chunk;
                done += chunk;
            }
        }

        if (tailSamples > 0)
        {
            // Stop scheduling new notes; the voices and effects decay naturally.
            setParameter ("play", 0.0f);
            int done = 0;

            while (done < tailSamples)
            {
                const auto chunk = juce::jmin (512, tailSamples - done);
                block.setSize (2, chunk, false, false, true);
                block.clear();
                emptyMidi.clear();
                offline.processBlock (block, emptyMidi);

                for (int channel = 0; channel < 2; ++channel)
                    rendered.copyFrom (channel, writePosition, block, channel, 0, chunk);

                writePosition += chunk;
                done += chunk;
            }
        }

        // Flush the plug-in latency so the rendered file starts at input time zero.
        int flushRemaining = latency;

        while (flushRemaining > 0)
        {
            const auto chunk = juce::jmin (512, flushRemaining);
            block.setSize (2, chunk, false, false, true);
            block.clear();
            emptyMidi.clear();
            offline.processBlock (block, emptyMidi);

            for (int channel = 0; channel < 2; ++channel)
                rendered.copyFrom (channel, writePosition, block, channel, 0, chunk);

            writePosition += chunk;
            flushRemaining -= chunk;
        }

        juce::AudioBuffer<float> output (2, totalSamples);
        output.clear();

        for (int channel = 0; channel < 2; ++channel)
            if (latency < rendered.getNumSamples())
                output.copyFrom (channel, 0, rendered, channel, latency,
                                 juce::jmin (totalSamples, rendered.getNumSamples() - latency));

        return output;
    }

    bool ACNABreaksAudioProcessor::exportPatternWav (const juce::File& file, int bars, bool includeTail)
    {
        auto buffer = renderSequenceToBuffer ({ getActivePattern() }, bars, includeTail);

        if (buffer.getNumSamples() <= 0)
            return false;

        writeWav (file, buffer, hostSampleRate);
        return true;
    }

    bool ACNABreaksAudioProcessor::exportArrangementWav (const juce::File& file,
                                                         const std::array<int, numPatterns>& chain,
                                                         int barsPerPattern)
    {
        std::vector<int> order (chain.begin(), chain.end());
        auto buffer = renderSequenceToBuffer (order, barsPerPattern, true);

        if (buffer.getNumSamples() <= 0)
            return false;

        writeWav (file, buffer, hostSampleRate);
        return true;
    }

    bool ACNABreaksAudioProcessor::exportPatternMidi (const juce::File& file, int bars)
    {
        const auto pattern = getActivePattern();
        const auto bpm = juce::jlimit (30.0, 300.0, getCurrentBpm());
        constexpr double ticksPerQuarter = 960.0;

        juce::MidiMessageSequence sequence;

        for (int lane = 0; lane < numLanes; ++lane)
        {
            const auto length = juce::jmax (1, getLaneLength (pattern, lane));
            const auto rate = laneRateValue ((int) parameters.getRawParameterValue (laneParamId (lane, "rate"))->load());
            const auto stepTicks = ticksPerQuarter * 0.25 / juce::jmax (0.25f, rate);

            for (int step = 0; step < length * bars; ++step)
            {
                const auto event = patterns.getEvent (pattern, lane, step % length);

                if (event.isEmpty())
                    continue;

                const auto note = juce::jlimit (0, 127, event.note + 36);
                const auto when = (double) step * stepTicks
                                + (double) event.micro / 100.0 * stepTicks * 0.25
                                + (step % 2 == 1 ? (double) readParam ("swing") * 0.45 * stepTicks : 0.0);
                const auto velocity = (juce::uint8) juce::jlimit (1, 127, event.velocity);

                sequence.addEvent (juce::MidiMessage::noteOn (1, note, velocity), when);
                sequence.addEvent (juce::MidiMessage::noteOff (1, note), when + stepTicks * 0.7);
            }
        }

        sequence.addEvent (juce::MidiMessage::tempoMetaEvent ((int) (60000000.0 / bpm)), 0.0);
        sequence.addEvent (juce::MidiMessage::timeSignatureMetaEvent (timeSignatureNumerator.load(),
                                                                       timeSignatureDenominator.load()), 0.0);
        sequence.sort();
        sequence.updateMatchedPairs();

        juce::MidiFile midi;
        midi.setTicksPerQuarterNote ((int) ticksPerQuarter);
        midi.addTrack (sequence);

        juce::MemoryOutputStream out;

        if (! midi.writeTo (out))
            return false;

        return file.replaceWithData (out.getData(), out.getDataSize());
    }

    bool ACNABreaksAudioProcessor::exportPatternFile (const juce::File& file)
    {
        juce::MemoryBlock state;
        getStateInformation (state);
        return file.replaceWithData (state.getData(), state.getSize());
    }

    bool ACNABreaksAudioProcessor::exportSlices (const juce::File& directory)
    {
        const auto sample = liveSample.load();

        if (sample == nullptr || ! directory.isDirectory())
            return false;

        for (int index = 0; index < sample->numSlices(); ++index)
        {
            const auto* slice = sample->getSlice (index);
            const auto length = slice->length();

            if (length <= 0)
                continue;

            juce::AudioBuffer<float> buffer (2, length);

            for (int channel = 0; channel < 2; ++channel)
                for (int i = 0; i < length; ++i)
                {
                    const auto sourceIndex = slice->reverse ? slice->end - 1 - i : slice->start + i;
                    buffer.setSample (channel, i, sample->sample (channel, sourceIndex) * slice->gain);
                }

            writeWav (directory.getChildFile ("SLICE_" + juce::String (index + 1).paddedLeft ('0', 2) + ".wav"),
                      buffer, sample->sourceSampleRate);
        }

        return true;
    }

    bool ACNABreaksAudioProcessor::resampleToSampler (int bars)
    {
        if (heldSample == nullptr)
            return false;

        auto buffer = renderSequenceToBuffer ({ getActivePattern() }, juce::jmax (1, bars), false);

        if (buffer.getNumSamples() <= 0)
            return false;

        const auto directory = acna::userpaths::renders ("BREAKS");
        directory.createDirectory();

        const auto file = directory.getChildFile ("RESAMPLE_"
            + juce::Time::getCurrentTime().formatted ("%Y%m%d_%H%M%S") + ".wav");
        writeWav (file, buffer, hostSampleRate);

        const auto generation = (heldSample != nullptr ? heldSample->generation : 0) + 1;
        auto loaded = BreakSample::fromAudioBuffer (buffer, hostSampleRate,
                                                    "RESAMPLE G" + juce::String (generation),
                                                    file.getFullPathName(), sliceSensitivity.load());

        if (loaded == nullptr)
            return false;

        loaded->generation = generation;
        publishSample (loaded);
        schedulerResetRequest.store (true);
        return true;
    }

    //==============================================================================
    // Song arrangement
    //==============================================================================
    void ACNABreaksAudioProcessor::autoArrangeSong()
    {
        song.autoArrange();
        schedulerResetRequest.store (true);
    }

    bool ACNABreaksAudioProcessor::exportSongWav (const juce::File& file)
    {
        std::vector<int> order;

        for (int section = 0; section < song.getLength(); ++section)
            for (int bar = 0; bar < song.getSectionBars (section); ++bar)
                order.push_back (song.getSectionPattern (section));

        if (order.empty())
            return false;

        auto buffer = renderSequenceToBuffer (order, 1, true);

        if (buffer.getNumSamples() <= 0)
            return false;

        writeWav (file, buffer, hostSampleRate);
        return true;
    }

    //==============================================================================
    // Slice workbench
    //==============================================================================
    int ACNABreaksAudioProcessor::getSliceChainLength() const
    {
        const juce::ScopedLock lock (sliceChainLock);
        return (int) sliceChain.size();
    }

    int ACNABreaksAudioProcessor::getSliceChainEntry (int index) const
    {
        const juce::ScopedLock lock (sliceChainLock);

        if (! juce::isPositiveAndBelow (index, (int) sliceChain.size()))
            return -1;

        return sliceChain[(size_t) index];
    }

    juce::String ACNABreaksAudioProcessor::getSliceChainSummary() const
    {
        const juce::ScopedLock lock (sliceChainLock);
        juce::String summary;
        const auto limit = juce::jmin ((int) sliceChain.size(), 24);

        for (int index = 0; index < limit; ++index)
        {
            if (index > 0)
                summary << " ";

            summary << juce::String (sliceChain[(size_t) index] + 1).paddedLeft ('0', 2);
        }

        if ((int) sliceChain.size() > limit)
            summary << " ...";

        return summary;
    }

    void ACNABreaksAudioProcessor::resetSliceChain()
    {
        const juce::ScopedLock lock (sliceChainLock);
        sliceChain.clear();

        if (heldSample != nullptr)
            for (int index = 0; index < heldSample->numSlices(); ++index)
                sliceChain.push_back (index);

        sliceChainRevision.fetch_add (1);
    }

    void ACNABreaksAudioProcessor::clearSliceChain()
    {
        const juce::ScopedLock lock (sliceChainLock);
        sliceChain.clear();
        sliceChainRevision.fetch_add (1);
    }

    void ACNABreaksAudioProcessor::moveSliceChainEntry (int from, int to)
    {
        const juce::ScopedLock lock (sliceChainLock);

        if (! juce::isPositiveAndBelow (from, (int) sliceChain.size()))
            return;

        to = juce::jlimit (0, (int) sliceChain.size() - 1, to);
        const auto value = sliceChain[(size_t) from];
        sliceChain.erase (sliceChain.begin() + from);
        sliceChain.insert (sliceChain.begin() + to, value);
        sliceChainRevision.fetch_add (1);
    }

    void ACNABreaksAudioProcessor::duplicateSliceChainEntry (int index)
    {
        const juce::ScopedLock lock (sliceChainLock);

        if (! juce::isPositiveAndBelow (index, (int) sliceChain.size()))
            return;

        if (sliceChain.size() >= 512)
            return;

        const auto value = sliceChain[(size_t) index];
        sliceChain.insert (sliceChain.begin() + index + 1, value);
        sliceChainRevision.fetch_add (1);
    }

    void ACNABreaksAudioProcessor::removeSliceChainEntry (int index)
    {
        const juce::ScopedLock lock (sliceChainLock);

        if (sliceChain.size() <= 1 || ! juce::isPositiveAndBelow (index, (int) sliceChain.size()))
            return;

        sliceChain.erase (sliceChain.begin() + index);
        sliceChainRevision.fetch_add (1);
    }

    void ACNABreaksAudioProcessor::shuffleSliceChain()
    {
        const juce::ScopedLock lock (sliceChainLock);

        if (sliceChain.size() < 2)
            return;

        juce::Random random ((juce::int64) juce::Time::getMillisecondCounterHiRes());

        for (int index = (int) sliceChain.size() - 1; index > 0; --index)
            std::swap (sliceChain[(size_t) index], sliceChain[(size_t) random.nextInt (index + 1)]);

        sliceChainRevision.fetch_add (1);
    }

    void ACNABreaksAudioProcessor::reverseSliceChain()
    {
        const juce::ScopedLock lock (sliceChainLock);
        std::reverse (sliceChain.begin(), sliceChain.end());
        sliceChainRevision.fetch_add (1);
    }

    bool ACNABreaksAudioProcessor::renderSliceChain (const juce::String& name)
    {
        const auto sample = liveSample.load();

        if (sample == nullptr || sample->audio == nullptr)
            return false;

        std::vector<int> chain;

        {
            const juce::ScopedLock lock (sliceChainLock);
            chain = sliceChain;
        }

        if (chain.empty())
            return false;

        constexpr float fadeSamples = 24.0f;
        double totalSamples = 0.0;

        for (auto index : chain)
        {
            const auto* slice = sample->getSlice (index);

            if (slice == nullptr || slice->mute || slice->length() <= 0)
                continue;

            const auto ratio = std::pow (2.0, (double) slice->pitch / 12.0);
            totalSamples += (double) slice->length() / juce::jmax (0.25, ratio);
        }

        const auto outputLength = juce::jlimit (64, (int) (hostSampleRate * 60.0), (int) std::ceil (totalSamples));

        if (outputLength <= 64)
            return false;

        juce::AudioBuffer<float> output (2, outputLength);
        output.clear();
        int writePosition = 0;

        for (auto index : chain)
        {
            const auto* slice = sample->getSlice (index);

            if (slice == nullptr || slice->mute || slice->length() <= 0 || writePosition >= outputLength)
                continue;

            const auto ratio = juce::jmax (0.25, std::pow (2.0, (double) slice->pitch / 12.0));
            const auto segmentLength = juce::jmax (1, (int) std::floor ((double) slice->length() / ratio));

            for (int i = 0; i < segmentLength && writePosition + i < outputLength; ++i)
            {
                auto position = (double) i * ratio;

                if (slice->reverse)
                    position = (double) juce::jmax (0, slice->length() - 1) - position;

                const auto lower = (int) std::floor (position);
                const auto upper = juce::jmin (slice->length() - 1, lower + 1);
                const auto fraction = (float) (position - (double) lower);
                auto fade = 1.0f;

                if ((float) i < fadeSamples)
                    fade *= (float) i / fadeSamples;

                if ((float) (segmentLength - 1 - i) < fadeSamples)
                    fade *= (float) (segmentLength - 1 - i) / fadeSamples;

                for (int channel = 0; channel < 2; ++channel)
                {
                    const auto a = sample->sample (channel, slice->start + lower);
                    const auto b = sample->sample (channel, slice->start + upper);
                    output.setSample (channel, writePosition + i,
                                      (a + (b - a) * fraction) * slice->gain * fade);
                }
            }

            writePosition += segmentLength;
        }

        if (writePosition <= 64)
            return false;

        output.setSize (2, writePosition, true, true, true);

        const auto directory = acna::userpaths::renders ("BREAKS");
        directory.createDirectory();
        const auto label = name.isNotEmpty() ? name : "SLICE CHAIN";
        const auto file = directory.getChildFile ("CHAIN_"
            + juce::Time::getCurrentTime().formatted ("%Y%m%d_%H%M%S") + ".wav");
        writeWav (file, output, sample->sourceSampleRate);

        const auto generation = (heldSample != nullptr ? heldSample->generation : 0) + 1;
        auto loaded = BreakSample::fromAudioBuffer (output, sample->sourceSampleRate,
                                                    label + "  /  G" + juce::String (generation),
                                                    file.getFullPathName(), sliceSensitivity.load());

        if (loaded == nullptr)
            return false;

        loaded->generation = generation;
        publishSample (loaded);
        schedulerResetRequest.store (true);
        return true;
    }

    bool ACNABreaksAudioProcessor::printVintageModelToSample()
    {
        const auto sample = liveSample.load();
        const auto model = (int) readParam ("samplerModel");
        const auto amount = readParam ("vintageAmount") / 100.0f;

        if (sample == nullptr || sample->audio == nullptr || model <= 0 || amount <= 0.0001f)
            return false;

        juce::AudioBuffer<float> output (*sample->audio);
        printVintageModel (output, sample->sourceSampleRate, model, amount);

        const auto directory = acna::userpaths::renders ("BREAKS");
        directory.createDirectory();
        const auto file = directory.getChildFile ("MODEL_"
            + juce::String (vintageModelShortName (model)) + "_"
            + juce::Time::getCurrentTime().formatted ("%Y%m%d_%H%M%S") + ".wav");
        writeWav (file, output, sample->sourceSampleRate);

        const auto generation = (heldSample != nullptr ? heldSample->generation : 0) + 1;
        auto loaded = BreakSample::fromAudioBuffer (output, sample->sourceSampleRate,
                                                    sample->name + "  /  " + vintageModelShortName (model),
                                                    file.getFullPathName(), sliceSensitivity.load());

        if (loaded == nullptr)
            return false;

        loaded->generation = generation;
        publishSample (loaded);
        schedulerResetRequest.store (true);
        return true;
    }

    int ACNABreaksAudioProcessor::getBassPatternSemitone (int step) const
    {
        return getBassStep ((int) readParam ("bassPattern"), (int) readParam ("bassSeed"), step).semitone;
    }

    bool ACNABreaksAudioProcessor::stretchCurrentSample (float ratio)
    {        const auto current = liveSample.load();

        if (current == nullptr || current->audio == nullptr || current->length() < 64)
            return false;

        const auto bounded = juce::jlimit (0.5f, 2.0f, ratio);

        if (std::abs (bounded - 1.0f) < 0.001f)
            return true;

        const auto& input = *current->audio;
        const auto inputLength = input.getNumSamples();
        const auto outputLength = juce::jmax (64, (int) std::llround ((double) inputLength * (double) bounded));

        juce::AudioBuffer<float> output (2, outputLength);
        output.clear();

        auto grain = juce::jmax (128, (int) (current->sourceSampleRate * 0.06));
        grain &= ~1;
        const auto hopOut = juce::jmax (32, grain / 2);
        const auto hopIn = juce::jmax (1, (int) std::llround ((double) hopOut / (double) bounded));

        std::vector<float> window ((size_t) grain, 0.0f);

        for (int i = 0; i < grain; ++i)
            window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi
                                                        * (float) i / (float) (grain - 1));

        double inputPosition = 0.0;

        for (int outputPosition = 0; outputPosition < outputLength; outputPosition += hopOut)
        {
            const auto sourceStart = (int) inputPosition;

            for (int i = 0; i < grain; ++i)
            {
                const auto sourceIndex = sourceStart + i;
                const auto destinationIndex = outputPosition + i;

                if (sourceIndex >= inputLength || destinationIndex >= outputLength)
                    break;

                for (int channel = 0; channel < 2; ++channel)
                    output.addSample (channel, destinationIndex,
                                      input.getSample (juce::jmin (channel, input.getNumChannels() - 1), sourceIndex)
                                          * window[(size_t) i]);
            }

            inputPosition += (double) hopIn;
        }

        const auto directory = acna::userpaths::renders ("BREAKS");
        directory.createDirectory();

        const auto file = directory.getChildFile ("STRETCH_"
            + juce::String (bounded, 2).replaceCharacter ('.', '_') + "_"
            + juce::Time::getCurrentTime().formatted ("%Y%m%d_%H%M%S") + ".wav");
        writeWav (file, output, current->sourceSampleRate);

        auto loaded = BreakSample::fromAudioBuffer (output, current->sourceSampleRate,
                                                    current->name + "  /  STRETCH x" + juce::String (bounded, 2),
                                                    file.getFullPathName(), sliceSensitivity.load());

        if (loaded == nullptr)
            return false;

        loaded->generation = current->generation + 1;
        publishSample (loaded);
        schedulerResetRequest.store (true);
        return true;
    }

    //==============================================================================
    void ACNABreaksAudioProcessor::getStateInformation (juce::MemoryBlock& destination)
    {
        juce::ValueTree root ("ACNA_BREAKS");

        {
            const juce::ScopedLock lock (historyLock);

            root.addChild (parameters.copyState(), -1, nullptr);

            if (heldSample != nullptr)
                root.addChild (heldSample->toValueTree(), -1, nullptr);

            for (int pattern = 0; pattern < numPatterns; ++pattern)
                syncPatternLaneLengths (pattern);

            root.addChild (patterns.toValueTree(), -1, nullptr);

            juce::ValueTree chain ("CHAIN");

            for (int index = 0; index < numPatterns; ++index)
            {
                juce::ValueTree slot ("SLOT");
                slot.setProperty ("index", index, nullptr);
                slot.setProperty ("pattern", chainPatterns[(size_t) index].load(), nullptr);
                chain.addChild (slot, -1, nullptr);
            }

            root.addChild (chain, -1, nullptr);
            root.addChild (song.toValueTree(), -1, nullptr);

            {
                const juce::ScopedLock chainLock (sliceChainLock);
                juce::ValueTree sliceChainTree ("SLICECHAIN");
                sliceChainTree.setProperty ("count", (int) sliceChain.size(), nullptr);

                for (int index = 0; index < (int) sliceChain.size(); ++index)
                {
                    juce::ValueTree entry ("ENTRY");
                    entry.setProperty ("index", index, nullptr);
                    entry.setProperty ("slice", sliceChain[(size_t) index], nullptr);
                    sliceChainTree.addChild (entry, -1, nullptr);
                }

                root.addChild (sliceChainTree, -1, nullptr);
            }

            juce::ValueTree historyTree ("HISTORY");

            for (const auto& entry : history)
            {
                juce::ValueTree entryTree ("ENTRY");
                entryTree.setProperty ("label", entry.label, nullptr);
                entryTree.setProperty ("pattern", entry.pattern, nullptr);
                entryTree.setProperty ("seed", entry.seed, nullptr);
                entryTree.setProperty ("mode", entry.mode, nullptr);
                entryTree.setProperty ("favourite", entry.favourite, nullptr);
                writePatternData (entryTree, entry.data);
                historyTree.addChild (entryTree, -1, nullptr);
            }

            root.addChild (historyTree, -1, nullptr);
            root.setProperty ("sliceSensitivity", sliceSensitivity.load(), nullptr);
        }

        juce::MemoryOutputStream stream (destination, false);
        root.writeToStream (stream);
    }

    void ACNABreaksAudioProcessor::setStateInformation (const void* data, int size)
    {
        auto root = juce::ValueTree::readFromData (data, (size_t) size);

        if (! root.isValid())
            return;

        sessionHasPatternEdits = true;

        const juce::ScopedLock lock (historyLock);

        if (auto state = root.getChildWithName ("ACNA_BREAKS_STATE"); state.isValid())
            parameters.replaceState (state);

        patterns.fromValueTree (root.getChildWithName ("TRACKER"));

        if (auto chain = root.getChildWithName ("CHAIN"); chain.isValid())
            for (int index = 0; index < chain.getNumChildren(); ++index)
            {
                const auto slot = chain.getChild (index);
                const auto slotIndex = (int) slot.getProperty ("index", -1);

                if (juce::isPositiveAndBelow (slotIndex, numPatterns))
                    chainPatterns[(size_t) slotIndex].store (juce::jlimit (0, numPatterns - 1,
                                                                           (int) slot.getProperty ("pattern", slotIndex)));
            }

        song.fromValueTree (root.getChildWithName ("SONG"));

        history.clear();

        if (auto historyTree = root.getChildWithName ("HISTORY"); historyTree.isValid())
        {
            for (int index = 0; index < historyTree.getNumChildren(); ++index)
            {
                const auto entryTree = historyTree.getChild (index);
                HistoryEntry entry;
                entry.label = entryTree.getProperty ("label").toString();
                entry.pattern = (int) entryTree.getProperty ("pattern", 0);
                entry.seed = (int) entryTree.getProperty ("seed", 0);
                entry.mode = (int) entryTree.getProperty ("mode", 0);
                entry.favourite = (bool) entryTree.getProperty ("favourite", false);
                entry.data = readPatternData (entryTree);
                history.push_back (std::move (entry));
            }
        }

        sliceSensitivity.store ((int) root.getProperty ("sliceSensitivity", 55));
        patternOverride.store (-1);
        lastParamPattern = getPatternSlotParameter();
        schedulerResetRequest.store (true);

        const auto sampleTree = root.getChildWithName ("SAMPLE");

        if (sampleTree.isValid())
        {
            const auto path = sampleTree.getProperty ("path").toString();
            const juce::File file (path);

            if (path.isNotEmpty() && file.existsAsFile())
            {
                if (loadSample (file))
                {
                    const auto base = liveSample.load();

                    if (base != nullptr)
                    {
                        auto restored = std::make_shared<BreakSample> (*base);
                        restored->applyMetadata (sampleTree);
                        publishSample (restored);
                    }
                }
            }
            else if (heldSample != nullptr)
            {
                auto restored = std::make_shared<BreakSample> (*heldSample);
                restored->applyMetadata (sampleTree);
                publishSample (restored);
            }
        }

        if (auto chainTree = root.getChildWithName ("SLICECHAIN"); chainTree.isValid())
        {
            const juce::ScopedLock chainLock (sliceChainLock);
            sliceChain.clear();
            const auto sliceCount = heldSample != nullptr ? heldSample->numSlices() : 0;

            for (int index = 0; index < chainTree.getNumChildren(); ++index)
            {
                const auto entry = chainTree.getChild (index);
                const auto slice = (int) entry.getProperty ("slice", -1);

                if (juce::isPositiveAndBelow (slice, sliceCount))
                    sliceChain.push_back (slice);
            }

            if (sliceChain.empty())
                for (int index = 0; index < sliceCount; ++index)
                    sliceChain.push_back (index);

            sliceChainRevision.fetch_add (1);
        }
    }

    juce::AudioProcessorEditor* ACNABreaksAudioProcessor::createEditor()
    {
        return new ACNABreaksAudioProcessorEditor (*this);
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new acna::breaks::ACNABreaksAudioProcessor();
}
