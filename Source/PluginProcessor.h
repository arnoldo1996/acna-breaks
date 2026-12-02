#pragma once

#include <JuceHeader.h>

#include "Parameters.h"
#include "dsp/BreakSample.h"
#include "dsp/PerformanceFx.h"
#include "dsp/SamplerEngine.h"
#include "dsp/SongModel.h"
#include "dsp/SpectralEngine.h"
#include "dsp/SubBass.h"
#include "dsp/TapeEngine.h"
#include "dsp/TrackerModel.h"

#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace acna::breaks
{
    struct HistoryEntry
    {
        juce::String label;
        int pattern = 0;
        int seed = 0;
        int mode = 0;
        bool favourite = false;
        PatternData data;
    };

    class ACNABreaksAudioProcessor final : public juce::AudioProcessor
    {
    public:
        static constexpr int laneCount = numLanes;
        static constexpr int patternCount = numPatterns;
        static constexpr int maxHistory = 16;

        ACNABreaksAudioProcessor();
        ~ACNABreaksAudioProcessor() override = default;

        void prepareToPlay (double sampleRate, int samplesPerBlock) override;
        void releaseResources() override;
        bool isBusesLayoutSupported (const BusesLayout&) const override;
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

        juce::AudioProcessorEditor* createEditor() override;
        bool hasEditor() const override { return true; }
        const juce::String getName() const override { return JucePlugin_Name; }
        bool acceptsMidi() const override { return true; }
        bool producesMidi() const override { return false; }
        bool isMidiEffect() const override { return false; }
        double getTailLengthSeconds() const override { return 3.0; }
        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override { }
        const juce::String getProgramName (int) override { return { }; }
        void changeProgramName (int, const juce::String&) override { }
        void getStateInformation (juce::MemoryBlock&) override;
        void setStateInformation (const void*, int) override;

        juce::AudioProcessorValueTreeState parameters;

        // ------------------------------------------------------------------
        // Sample laboratory
        // ------------------------------------------------------------------
        bool loadSample (const juce::File&);
        bool loadSampleFromBuffer (const juce::AudioBuffer<float>&, double sourceRate,
                                   const juce::String& displayName, const juce::String& filePath,
                                   int sensitivity = 55);
        std::shared_ptr<const BreakSample> getSample() const { return liveSample.load(); }
        juce::String getSampleName() const;
        int getSliceCount() const;
        std::vector<int> getSliceMarkers() const;
        void setSliceMarkers (const std::vector<int>&);
        void detectSlices (int sensitivity);
        void updateSlice (int index, const Slice&);
        void auditionSlice (int index, float velocity = 0.9f);
        void setSliceSensitivity (int value) { sliceSensitivity.store (juce::jlimit (0, 100, value)); }
        int getSliceSensitivity() const { return sliceSensitivity.load(); }

        // ------------------------------------------------------------------
        // Tracker
        // ------------------------------------------------------------------
        PatternEvent getEvent (int pattern, int lane, int step) const;
        void setEvent (int pattern, int lane, int step, const PatternEvent&);
        int getLaneLength (int pattern, int lane) const;
        void setLaneLength (int pattern, int lane, int length);
        void generatePattern();
        void mutatePattern();
        void generateFill();
        void clearActivePattern();
        int getActivePattern() const;
        int getPatternSlotParameter() const;
        void setPatternSlot (int slot);
        int getPlayheadStep (int lane) const;

        // ------------------------------------------------------------------
        // Performance
        // ------------------------------------------------------------------
        int getChainSlot (int index) const;
        void setChainSlot (int index, int pattern);
        int getPatternOverride() const { return patternOverride.load(); }
        void clearPatternOverride() { patternOverride.store (-1); }

        // ------------------------------------------------------------------
        // Song arrangement
        // ------------------------------------------------------------------
        SongModel& getSongModel() noexcept { return song; }
        const SongModel& getSongModel() const noexcept { return song; }
        int getActiveSongSection() const { return activeSongSection.load(); }
        bool isSongMode() const { return readParam ("songMode") > 0.5f; }
        bool exportSongWav (const juce::File&);
        void autoArrangeSong();

        // ------------------------------------------------------------------
        // Slice workbench
        // ------------------------------------------------------------------
        int getSliceChainLength() const;
        int getSliceChainEntry (int index) const;
        juce::String getSliceChainSummary() const;
        void resetSliceChain();
        void clearSliceChain();
        void moveSliceChainEntry (int from, int to);
        void duplicateSliceChainEntry (int index);
        void removeSliceChainEntry (int index);
        void shuffleSliceChain();
        void reverseSliceChain();
        bool renderSliceChain (const juce::String& name = { });
        bool printVintageModelToSample();

        // ------------------------------------------------------------------
        // Sub bass
        // ------------------------------------------------------------------
        int getBassPatternSemitone (int step) const;
        int getActiveBassVoiceCount() const { return bass.getActiveVoiceCount(); }

        // ------------------------------------------------------------------
        // Mutation history
        // ------------------------------------------------------------------
        int getHistoryCount() const;
        HistoryEntry getHistoryEntry (int index) const;
        void recallHistory (int index);
        void toggleHistoryFavourite (int index);
        void clearHistory();

        // ------------------------------------------------------------------
        // Transport / monitoring
        // ------------------------------------------------------------------
        double getCurrentBpm() const { return currentBpm.load(); }
        bool isHostPlaying() const { return hostPlaying.load(); }
        bool isTransportRunning() const { return transportRunning.load(); }
        double getPpqPosition() const { return currentPpq.load(); }
        float getBarLengthBeats() const { return barLengthBeats.load(); }
        int getTimeSignatureNumerator() const { return timeSignatureNumerator.load(); }
        int getTimeSignatureDenominator() const { return timeSignatureDenominator.load(); }
        bool isPreviewEnabled() const { return previewEnabled.load(); }
        void setPreviewEnabled (bool enabled) { previewEnabled.store (enabled); }
        void auditionWholeSample (float velocity = 0.9f);
        bool isSampleAuditioning() const { return sampleAuditionSeconds.load() > 0.0; }
        bool isHostTempoActive() const { return hostTempoActive.load(); }
        void stopTransport();
        void rewindTransport();
        void startSequencer();
        void initializeSession();
        int getActiveVoiceCount() const { return activeVoiceCount.load(); }
        float getOutputLevel() const { return outputLevel.load(); }
        juce::String getTransportStatus() const;
        void triggerTapeStop() { tape.requestTapeStop(); }
        bool isTapeStopping() const { return tape.isStopping(); }
        void setProcessingBypassed (bool shouldBypass) { processingBypassed.store (shouldBypass); }
        bool isProcessingBypassed() const { return processingBypassed.load(); }
        void panic();

        // ------------------------------------------------------------------
        // Export station
        // ------------------------------------------------------------------
        bool exportPatternWav (const juce::File&, int bars = 4, bool includeTail = true);
        bool exportArrangementWav (const juce::File&, const std::array<int, numPatterns>& chain,
                                   int barsPerPattern = 2);
        bool exportPatternMidi (const juce::File&, int bars = 4);
        bool exportPatternFile (const juce::File&);
        bool exportSlices (const juce::File& directory);
        bool resampleToSampler (int bars = 2);
        bool stretchCurrentSample (float ratio);
        juce::AudioBuffer<float> renderSequenceToBuffer (const std::vector<int>& patternOrder,
                                                         int barsPerPattern, bool includeTail);

    private:
        struct PendingHit
        {
            bool active = false;
            double ppq = 0.0;
            int lane = 0;
            int note = -1;
            float velocity = 1.0f;
            int command = 0;
            int value = 0;
            bool cut = false;
        };

        struct BlockState
        {
            double bpm = 174.0;
            double ppqStart = 0.0;
            double ppqPerSample = 1.0 / 44100.0;
            int pattern = 0;
            int seed = 174;
            float swing = 0.06f;
            float humanise = 0.0f;
            std::array<float, numLanes> laneGain { };
            std::array<float, numLanes> lanePan { };
            std::array<bool, numLanes> laneMute { };
            std::array<int, numLanes> laneLength { };
            std::array<float, numLanes> laneRate { };
            bool breakEnabled = true;
            PlaybackSettings baseSettings;
        };

        struct LaneParameterPointers
        {
            std::atomic<float>* length = nullptr;
            std::atomic<float>* level = nullptr;
            std::atomic<float>* pan = nullptr;
            std::atomic<float>* rate = nullptr;
            std::atomic<float>* mute = nullptr;
        };

        void handleMidi (const juce::MidiBuffer&, const BlockState&, const BreakSample*, int numSamples);
        void scheduleLane (const BlockState&, const BreakSample*, int lane, int numSamples);
        void addHit (const BlockState&, int lane, int note, float velocity,
                     int command, int value, double ppq, bool cut = false);
        void triggerHit (const BlockState&, const BreakSample*, const PendingHit&, int delaySamples);
        void processPending (const BlockState&, const BreakSample*, int numSamples);
        void processMaster (juce::AudioBuffer<float>&, const BlockState&, int numSamples);
        void resetScheduler();

        PlaybackSettings makePlaybackSettings() const;
        BassParams makeBassParams() const;
        float readParam (const char* id) const;

        void publishSample (std::shared_ptr<const BreakSample>);
        void pushHistory (const juce::String& label);
        void syncPatternLaneLengths (int pattern);

        std::atomic<std::shared_ptr<const BreakSample>> liveSample;
        std::shared_ptr<const BreakSample> heldSample;
        std::atomic<int> sliceSensitivity { 55 };

        std::array<LaneParameterPointers, numLanes> laneParameterPointers;

        PatternBank patterns;
        SongModel song;
        SamplerEngine sampler;
        SubBassEngine bass;
        TapeEngine tape;
        PerformanceFx performanceFx;
        SpectralEngine spectral;
        std::atomic<bool> processingBypassed { false };

        juce::dsp::StateVariableTPTFilter<float> masterFilter;
        std::array<juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear>, 2> delayLines;
        juce::Reverb reverb;

        std::array<PendingHit, 512> pendingHits;
        std::array<long long, numLanes> lastOrdinal { };
        std::array<std::atomic<int>, numLanes> playheadStep { };

        std::atomic<double> currentBpm { 174.0 };
        std::atomic<double> currentPpq { 0.0 };
        std::atomic<float> barLengthBeats { 4.0f };
        std::atomic<int> timeSignatureNumerator { 4 };
        std::atomic<int> timeSignatureDenominator { 4 };
        std::atomic<bool> hostPlaying { false };
        std::atomic<bool> transportRunning { false };
        std::atomic<bool> previewEnabled { false };
        std::atomic<int> patternOverride { -1 };
        std::atomic<int> activeVoiceCount { 0 };
        std::atomic<float> outputLevel { 0.0f };
        std::atomic<int> auditionRequest { -1 };
        std::atomic<float> auditionVelocity { 0.9f };
        std::atomic<bool> panicRequest { false };
        std::atomic<bool> schedulerResetRequest { false };
        std::atomic<bool> wholeSampleAuditionRequest { false };
        std::atomic<bool> wholeSampleSolo { false };
        std::atomic<bool> transportStopRequest { false };
        std::atomic<bool> stopVoicesRequest { false };
        std::atomic<bool> rewindRequest { false };
        std::atomic<bool> transportMuted { false };
        std::atomic<double> sampleAuditionSeconds { 0.0 };
        std::atomic<bool> hostTempoActive { false };

        double hostSampleRate = 44100.0;
        int hostBlockSize = 512;
        double internalPpq = 0.0;
        int lastParamPattern = 0;
        bool sessionHasPatternEdits = false;
        bool songModeWasActive = false;
        bool breakEnabledWasOn = true;
        int chainIndex = 0;
        double lastChainBar = -1.0;

        std::array<std::atomic<int>, numPatterns> chainPatterns;
        std::atomic<int> activeSongSection { 0 };
        std::vector<int> sliceChain;
        mutable juce::CriticalSection sliceChainLock;
        std::atomic<long long> sliceChainRevision { 0 };
        mutable juce::CriticalSection historyLock;
        std::vector<HistoryEntry> history;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ACNABreaksAudioProcessor)
    };
}
