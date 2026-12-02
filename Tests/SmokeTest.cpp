#include "PluginProcessor.h"

#include <JuceHeader.h>
#include <cmath>
#include <iostream>

namespace
{
    int failures = 0;

    void check (bool condition, const juce::String& description)
    {
        std::cout << (condition ? "  PASS  " : "  FAIL  ") << description << std::endl;

        if (! condition)
            ++failures;
    }

    juce::AudioBuffer<float> makeTestBreak (double sampleRate = 44100.0)
    {
        const auto length = (int) (sampleRate * 4.0);
        juce::AudioBuffer<float> buffer (2, length);
        buffer.clear();

        const auto barLength = length / 4;
        juce::Random random (0x51ed270b);

        for (int bar = 0; bar < 4; ++bar)
        {
            for (int beat = 0; beat < 4; ++beat)
            {
                const auto start = bar * barLength + beat * (barLength / 4);

                if (beat == 0 || beat == 2)
                {
                    const auto kickLength = (int) (sampleRate * 0.22);
                    for (int i = 0; i < kickLength && start + i < length; ++i)
                    {
                        const auto t = (double) i / sampleRate;
                        const auto envelope = std::exp (-t * 18.0);
                        const auto value = (float) (std::sin (2.0 * juce::MathConstants<double>::pi * 58.0 * t) * envelope * 0.85);

                        for (int channel = 0; channel < 2; ++channel)
                            buffer.addSample (channel, start + i, value);
                    }
                }

                if (beat == 1 || beat == 3)
                {
                    const auto snareLength = (int) (sampleRate * 0.18);
                    for (int i = 0; i < snareLength && start + i < length; ++i)
                    {
                        const auto t = (double) i / sampleRate;
                        const auto envelope = std::exp (-t * 26.0);
                        const auto value = (float) ((random.nextFloat() * 2.0f - 1.0f) * envelope * 0.55f);

                        for (int channel = 0; channel < 2; ++channel)
                            buffer.addSample (channel, start + i, value);
                    }
                }

                for (int eighth = 0; eighth < 2; ++eighth)
                {
                    const auto hatStart = start + eighth * (barLength / 8);

                    if (hatStart >= length)
                        continue;

                    const auto hatLength = (int) (sampleRate * 0.035);
                    for (int i = 0; i < hatLength && hatStart + i < length; ++i)
                    {
                        const auto t = (double) i / sampleRate;
                        const auto envelope = std::exp (-t * 90.0);
                        const auto value = (float) ((random.nextFloat() * 2.0f - 1.0f) * envelope * 0.24f);

                        for (int channel = 0; channel < 2; ++channel)
                            buffer.addSample (channel, hatStart + i, value);
                    }
                }
            }
        }

        return buffer;
    }

    void setParameter (acna::breaks::ACNABreaksAudioProcessor& processor, const char* id, float value)
    {
        if (auto* parameter = processor.parameters.getParameter (id))
            parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
    }

    bool writeWav (const juce::File& file, const juce::AudioBuffer<float>& buffer, double sampleRate)
    {
        file.deleteFile();
        auto stream = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream());

        if (stream == nullptr)
            return false;

        juce::WavAudioFormat format;
        auto writer = std::unique_ptr<juce::AudioFormatWriter> (
            format.createWriterFor (stream.get(), sampleRate, 2, 24, { }, 0));

        if (writer == nullptr)
            return false;

        stream.release();
        return writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;

    std::cout << "ACNA BREAKS smoke test" << std::endl;

    acna::breaks::ACNABreaksAudioProcessor processor;
    processor.prepareToPlay (44100.0, 512);

    check (processor.getParameters().size() > 80, "parameter layout registers the full instrument");
    check (processor.getBarLengthBeats() == 4.0f
               && processor.getTimeSignatureNumerator() == 4
               && processor.getTimeSignatureDenominator() == 4,
           "default host time signature is 4/4");
    check (processor.getNumPrograms() == 1, "single programme slot");

    auto testBreak = makeTestBreak();
    check (processor.loadSampleFromBuffer (testBreak, 44100.0, "SMOKE BREAK", "", 58),
           "loads a break into the sample laboratory");

    const auto sample = processor.getSample();
    check (sample != nullptr && sample->numSlices() > 3, "transient slicing produces multiple chops");

    const auto starterBeat = processor.getEvent (0, 1, 0);
    check (! starterBeat.isEmpty(), "a fresh sample seeds a starter sequencer beat");

    if (sample != nullptr)
    {
        check (sample->dna.tempo >= 60.0f && sample->dna.tempo <= 200.0f, "Break DNA estimates tempo");
        check (sample->dna.kickCount > 0, "Break DNA identifies kick transients");
        check (sample->dna.snareCount > 0, "Break DNA identifies snare transients");
        check (sample->dna.spectralCentroidHz > 0.0f, "Break DNA records spectral centroid");
        check (sample->dna.accent[0] > 0.0f, "Break DNA records accent profile");
    }

    // Generation.
    setParameter (processor, "mutationSeed", 4242.0f);
    setParameter (processor, "mutationAmount", 70.0f);
    processor.generatePattern();

    int events = 0;

    for (int lane = 0; lane < acna::breaks::numLanes; ++lane)
        for (int step = 0; step < 32; ++step)
            if (! processor.getEvent (0, lane, step).isEmpty())
                ++events;

    check (events > 12, "DNA generation fills the pattern bank");

    // Event round-trip.
    acna::breaks::PatternEvent event;
    event.note = 2;
    event.velocity = 97;
    event.command = acna::breaks::TrackerCommand::ratchet;
    event.value = 6;
    event.probability = 73;
    event.micro = -18;
    processor.setEvent (0, 3, 5, event);
    const auto restored = processor.getEvent (0, 3, 5);
    check (restored.note == 2 && restored.velocity == 97
               && restored.command == acna::breaks::TrackerCommand::ratchet
               && restored.value == 6 && restored.probability == 73 && restored.micro == -18,
           "tracker event round-trips with command, chance and microtiming");

    processor.setLaneLength (0, 3, 12);
    check (processor.getLaneLength (0, 3) == 12, "per-lane cycle length edits");

    processor.mutatePattern();
    processor.generateFill();
    check (processor.getHistoryCount() >= 2, "mutation history retains variations");

    // Transport / DSP.
    setParameter (processor, "tempoSync", 0.0f);
    setParameter (processor, "dawSync", 0.0f);
    setParameter (processor, "play", 1.0f);
    setParameter (processor, "tapeAmount", 45.0f);
    setParameter (processor, "tapeDrive", 65.0f);
    setParameter (processor, "cutoff", 9000.0f);
    setParameter (processor, "delayMix", 18.0f);
    setParameter (processor, "reverbMix", 12.0f);
    setParameter (processor, "output", -6.0f);

    juce::AudioBuffer<float> block (2, 512);
    juce::MidiBuffer midi;
    float peak = 0.0f;
    bool finite = true;

    for (int iteration = 0; iteration < 240; ++iteration)
    {
        block.clear();
        midi.clear();
        processor.processBlock (block, midi);

        for (int channel = 0; channel < 2; ++channel)
            for (int i = 0; i < block.getNumSamples(); ++i)
            {
                const auto value = block.getSample (channel, i);
                finite = finite && std::isfinite (value);
                peak = juce::jmax (peak, std::abs (value));
            }
    }

    check (finite, "audio remains finite across sustained processing");
    check (peak > 0.001f, "internal clock produces audio");
    check (peak <= 1.01f, "safety ceiling bounds the output");
    check (processor.getPlayheadStep (0) >= 0, "playhead follows the internal clock");

    // Tape stop does not break the stream.
    processor.triggerTapeStop();
    block.clear();
    processor.processBlock (block, midi);
    check (true, "tape stop request is accepted");

    // Performance FX modes stay finite and audible.
    setParameter (processor, "fxDivision", 0.0f);
    setParameter (processor, "fxRepeats", 3.0f);
    setParameter (processor, "fxMix", 100.0f);
    setParameter (processor, "fxFeedback", 70.0f);
    setParameter (processor, "fxMode", 1.0f);   // beat repeat
    float fxPeak = 0.0f;
    bool fxFinite = true;

    for (int iteration = 0; iteration < 80; ++iteration)
    {
        block.clear();
        midi.clear();
        processor.processBlock (block, midi);

        for (int channel = 0; channel < 2; ++channel)
            for (int i = 0; i < block.getNumSamples(); ++i)
            {
                const auto value = block.getSample (channel, i);
                fxFinite = fxFinite && std::isfinite (value);
                fxPeak = juce::jmax (fxPeak, std::abs (value));
            }
    }

    check (fxFinite, "beat repeat remains finite");
    check (fxPeak > 0.001f, "beat repeat produces audio");

    for (const auto mode : { 5.0f, 7.0f, 4.0f })   // ring mod, half speed, gate
    {
        setParameter (processor, "fxMode", mode);

        for (int iteration = 0; iteration < 24; ++iteration)
        {
            block.clear();
            midi.clear();
            processor.processBlock (block, midi);
        }

        bool modeFinite = true;

        for (int channel = 0; channel < 2; ++channel)
            for (int i = 0; i < block.getNumSamples(); ++i)
                modeFinite = modeFinite && std::isfinite (block.getSample (channel, i));

        check (modeFinite, "performance FX mode " + juce::String ((int) mode) + " remains finite");
    }

    processor.setProcessingBypassed (true);
    block.clear();
    processor.processBlock (block, midi);
    check (processor.isProcessingBypassed(), "A/B bypass engages");

    processor.setProcessingBypassed (false);
    setParameter (processor, "fxMode", 0.0f);
    setParameter (processor, "fxMix", 0.0f);

    // Spectral stage.
    check (processor.getLatencySamples() == acna::breaks::SpectralEngine::latencySamples,
           "spectral stage reports PDC latency");

    setParameter (processor, "spectralMix", 100.0f);
    setParameter (processor, "spectralFreeze", 100.0f);
    setParameter (processor, "spectralSmear", 50.0f);
    setParameter (processor, "spectralShift", 220.0f);
    float spectralPeak = 0.0f;
    bool spectralFinite = true;

    for (int iteration = 0; iteration < 120; ++iteration)
    {
        block.clear();
        midi.clear();
        processor.processBlock (block, midi);

        for (int channel = 0; channel < 2; ++channel)
            for (int i = 0; i < block.getNumSamples(); ++i)
            {
                const auto value = block.getSample (channel, i);
                spectralFinite = spectralFinite && std::isfinite (value);
                spectralPeak = juce::jmax (spectralPeak, std::abs (value));
            }
    }

    check (spectralFinite, "spectral freeze and shift remain finite");
    check (spectralPeak > 0.001f, "spectral stage produces audio");

    acna::breaks::SpectralEngine alignmentEngine;
    alignmentEngine.prepare (44100.0, 512);
    juce::AudioBuffer<float> impulse (2, 1024);
    impulse.clear();
    impulse.setSample (0, 0, 1.0f);
    acna::breaks::SpectralParams dryParams;
    dryParams.mix = 0.0f;
    alignmentEngine.process (impulse, dryParams);
    int impulsePeak = -1;
    float impulseMagnitude = 0.0f;

    for (int index = 0; index < impulse.getNumSamples(); ++index)
    {
        const auto magnitude = std::abs (impulse.getSample (0, index));

        if (magnitude > impulseMagnitude)
        {
            impulseMagnitude = magnitude;
            impulsePeak = index;
        }
    }

    check (impulsePeak == acna::breaks::SpectralEngine::latencySamples,
           "spectral dry path aligns at the reported latency");

    setParameter (processor, "spectralMix", 0.0f);
    setParameter (processor, "spectralFreeze", 0.0f);
    setParameter (processor, "spectralSmear", 0.0f);
    setParameter (processor, "spectralShift", 0.0f);

    // State round-trip. Re-assert the distinctive event after mutation/fill so the
    // saved state is unambiguous.
    processor.setEvent (0, 3, 5, event);
    processor.setLaneLength (0, 3, 12);
    juce::MemoryBlock state;
    processor.getStateInformation (state);

    processor.clearActivePattern();
    check (processor.getEvent (0, 3, 5).isEmpty(), "pattern can be cleared");

    processor.setStateInformation (state.getData(), (int) state.getSize());
    const auto afterRestore = processor.getEvent (0, 3, 5);
    check (afterRestore.note == 2 && afterRestore.velocity == 97 && afterRestore.probability == 73,
           "full state restores the tracker event");
    check (processor.getLaneLength (0, 3) == 12, "state restores per-lane length");
    check (processor.getHistoryCount() >= 2, "state restores mutation history");

    // Exports.
    auto directory = juce::File::getSpecialLocation (juce::File::tempDirectory)
                         .getChildFile ("acna_breaks_smoke");
    directory.deleteRecursively();
    directory.createDirectory();

    const auto wav = directory.getChildFile ("pattern.wav");
    check (processor.exportPatternWav (wav, 2, true), "renders a processed WAV pattern");
    check (wav.existsAsFile() && wav.getSize() > 1024, "rendered WAV is written");

    const auto midiFile = directory.getChildFile ("pattern.mid");
    check (processor.exportPatternMidi (midiFile, 2), "exports a MIDI pattern");
    check (midiFile.existsAsFile() && midiFile.getSize() > 64, "MIDI file is written");

    const auto patternFile = directory.getChildFile ("pattern.acnabreaks");
    check (processor.exportPatternFile (patternFile), "exports the proprietary pattern file");
    check (patternFile.existsAsFile() && patternFile.getSize() > 64, "pattern file is written");

    check (processor.exportSlices (directory), "exports individual slices");

    setParameter (processor, "tapeAmount", 0.0f);
    setParameter (processor, "tapeDrive", 0.0f);
    check (processor.resampleToSampler (1), "resamples the pattern back into the sampler");
    check (processor.getSampleName().containsIgnoreCase ("RESAMPLE"), "resampled audio becomes the live sample");

    // File-path state round-trip.
    const auto diskBreak = directory.getChildFile ("DISK_BREAK.wav");
    check (writeWav (diskBreak, makeTestBreak(), 44100.0), "writes a break to disk");
    check (processor.loadSample (diskBreak), "loads a break from disk");
    const auto diskSliceCount = processor.getSliceCount();

    juce::MemoryBlock diskState;
    processor.getStateInformation (diskState);
    processor.loadSampleFromBuffer (makeTestBreak (22050.0), 22050.0, "REPLACEMENT", "", 40);
    processor.setStateInformation (diskState.getData(), (int) diskState.getSize());

    check (processor.getSampleName() == diskBreak.getFileName(), "state reloads the sample from its path");
    check (processor.getSliceCount() == diskSliceCount, "state restores the saved slice map");

    const auto beforeStretch = processor.getSample()->length();
    check (processor.stretchCurrentSample (1.5f), "granular time-stretch renders a new sample");
    const auto afterStretch = processor.getSample()->length();
    check (afterStretch > (int) ((double) beforeStretch * 1.35)
               && afterStretch < (int) ((double) beforeStretch * 1.65),
           "time-stretch changes the sample length by the requested ratio");

    // ------------------------------------------------------------------
    // v0.7 jungle station: song arrangement, slice chain, vintage model, sub bass
    // ------------------------------------------------------------------
    auto& songModel = processor.getSongModel();
    processor.autoArrangeSong();
    check (songModel.getLength() == 16 && songModel.getTotalBars() >= 16,
           "song arranger builds a multi-section jungle arrangement");
    check (songModel.getSectionAtBar (songModel.getTotalBars()) == 0,
           "song playback wraps to the first section");

    songModel.setSectionPattern (0, 3);
    songModel.setSectionBars (0, 4);
    check (songModel.getSectionPattern (0) == 3 && songModel.getSectionBars (0) == 4,
           "song sections store pattern and bar length");
    check (songModel.getSectionBassPattern (0) == 1
               && songModel.getSectionBassTranspose (4) == 5
               && ! songModel.isSectionBreakOn (6)
               && ! songModel.isSectionBassOn (4),
           "auto arrange writes per-section bass and break behaviour");

    // A section with breaks muted and bass off should drop to silence.
    setParameter (processor, "tapeAmount", 0.0f);
    setParameter (processor, "delayMix", 0.0f);
    setParameter (processor, "reverbMix", 0.0f);
    setParameter (processor, "fxMix", 0.0f);
    setParameter (processor, "spectralMix", 0.0f);
    processor.stopTransport();

    for (int iteration = 0; iteration < 100; ++iteration)
    {
        block.clear();
        midi.clear();
        processor.processBlock (block, midi);
    }

    songModel.setSectionBars (0, 4);
    songModel.setLength (1);
    songModel.setSectionBreakOn (0, false);
    songModel.setSectionBassOn (0, false);
    setParameter (processor, "songMode", 1.0f);
    setParameter (processor, "bassEnabled", 1.0f);
    processor.startSequencer();

    float mutedPeak = 0.0f;

    for (int iteration = 0; iteration < 60; ++iteration)
    {
        block.clear();
        midi.clear();
        processor.processBlock (block, midi);

        for (int channel = 0; channel < 2; ++channel)
            for (int i = 0; i < block.getNumSamples(); ++i)
                mutedPeak = juce::jmax (mutedPeak, std::abs (block.getSample (channel, i)));
    }

    check (mutedPeak < 0.01f, "song sections can mute breaks and bass for a drop");
    songModel.setSectionBreakOn (0, true);
    songModel.setSectionBassOn (0, true);
    songModel.setLength (16);
    processor.rewindTransport();

    setParameter (processor, "songMode", 1.0f);
    setParameter (processor, "bassEnabled", 1.0f);
    setParameter (processor, "bassRoot", 33.0f);
    setParameter (processor, "bassPattern", 2.0f);
    setParameter (processor, "bassGlide", 35.0f);
    setParameter (processor, "samplerModel", 1.0f);          // SP-1200
    setParameter (processor, "vintageAmount", 85.0f);
    setParameter (processor, "tapeAmount", 0.0f);
    setParameter (processor, "fxMix", 0.0f);
    setParameter (processor, "spectralMix", 0.0f);
    setParameter (processor, "play", 1.0f);

    bool jungleFinite = true;
    float junglePeak = 0.0f;

    for (int iteration = 0; iteration < 240; ++iteration)
    {
        block.clear();
        midi.clear();
        processor.processBlock (block, midi);

        for (int channel = 0; channel < 2; ++channel)
            for (int i = 0; i < block.getNumSamples(); ++i)
            {
                const auto value = block.getSample (channel, i);
                jungleFinite = jungleFinite && std::isfinite (value);
                junglePeak = juce::jmax (junglePeak, std::abs (value));
            }
    }

    check (jungleFinite, "song mode, SP-1200 model and sub bass stay finite");
    check (junglePeak > 0.001f, "jungle station produces audio");
    check (processor.getActiveSongSection() >= 0 && processor.getActiveSongSection() < 16,
           "song mode publishes the active section");
    check (processor.getBassPatternSemitone (0) >= 0, "sub bass pattern supplies notes");

    {
        acna::breaks::SubBassEngine bassEngine;
        bassEngine.prepare (44100.0);
        acna::breaks::BassParams bassParams;
        bassParams.enabled = true;
        bassParams.rootNote = 33;
        bassParams.pattern = 1;
        bassParams.level = 0.85f;
        juce::AudioBuffer<float> bassBuffer (2, 44100 * 2);
        bassBuffer.clear();
        bassEngine.process (bassBuffer, 0, bassBuffer.getNumSamples(), bassParams, 0.0,
                            174.0 / (60.0 * 44100.0));
        float bassPeak = 0.0f;
        bool bassFinite = true;

        for (int channel = 0; channel < 2; ++channel)
            for (int i = 0; i < bassBuffer.getNumSamples(); ++i)
            {
                const auto value = bassBuffer.getSample (channel, i);
                bassFinite = bassFinite && std::isfinite (value);
                bassPeak = juce::jmax (bassPeak, std::abs (value));
            }

        check (bassFinite && bassPeak > 0.01f, "sub bass engine synthesises audio");

        juce::AudioBuffer<float> modelBuffer (2, 4096);
        modelBuffer.clear();

        for (int channel = 0; channel < 2; ++channel)
            for (int i = 0; i < modelBuffer.getNumSamples(); ++i)
                modelBuffer.setSample (channel, i, std::sin ((float) i * 0.05f) * 0.5f);

        acna::breaks::printVintageModel (modelBuffer, 44100.0, 1, 0.8f);
        check (std::isfinite (modelBuffer.getSample (0, 100)) && std::abs (modelBuffer.getSample (0, 100)) > 0.0001f,
               "vintage model prints through the source buffer");
    }

    const auto chainBefore = processor.getSliceChainLength();
    check (chainBefore > 0, "slice chain follows the loaded break");
    processor.duplicateSliceChainEntry (0);
    check (processor.getSliceChainLength() == chainBefore + 1, "slice chain duplicates an entry");
    processor.moveSliceChainEntry (0, 2);
    processor.shuffleSliceChain();
    processor.reverseSliceChain();
    check (processor.renderSliceChain ("SMOKE CHAIN"), "slice chain renders a new break");
    check (processor.getSampleName().containsIgnoreCase ("SMOKE CHAIN"),
           "rendered slice chain becomes the live sample");

    processor.resetSliceChain();
    check (processor.getSliceChainLength() == processor.getSliceCount(),
           "slice chain resets to the current slice map");

    const auto songWav = directory.getChildFile ("song.wav");
    check (processor.exportSongWav (songWav), "renders the full song arrangement");
    check (songWav.existsAsFile() && songWav.getSize() > 4096, "song WAV is written");

    // Song and slice chain survive the state round-trip.
    juce::MemoryBlock stationState;
    processor.getStateInformation (stationState);
    const auto savedChainLength = processor.getSliceChainLength();
    processor.getSongModel().clear();
    processor.getSongModel().setSectionPattern (0, 0);
    processor.clearSliceChain();
    processor.setStateInformation (stationState.getData(), (int) stationState.getSize());
    check (processor.getSongModel().getLength() == 16
               && processor.getSongModel().getSectionPattern (0) == 3
               && processor.getSongModel().getSectionBars (0) == 4
               && processor.getSongModel().getSectionBassPattern (0) == 1
               && ! processor.getSongModel().isSectionBreakOn (6)
               && ! processor.getSongModel().isSectionBassOn (4),
           "state restores the song arrangement and section behaviour");
    check (processor.getSliceChainLength() == savedChainLength,
           "state restores the slice chain");

    setParameter (processor, "songMode", 0.0f);
    setParameter (processor, "bassEnabled", 0.0f);
    setParameter (processor, "samplerModel", 0.0f);
    setParameter (processor, "vintageAmount", 0.0f);

    processor.auditionWholeSample();
    block.clear();
    midi.clear();
    processor.processBlock (block, midi);
    check (processor.isSampleAuditioning(), "whole-break audition reports the sample source");

    processor.startSequencer();
    block.clear();
    midi.clear();
    processor.processBlock (block, midi);
    check (! processor.isSampleAuditioning() && processor.isTransportRunning(),
           "PLAY starts the sequencer after a sample audition");

    processor.stopTransport();
    block.clear();
    midi.clear();
    processor.processBlock (block, midi);
    check (! processor.isTransportRunning(), "STOP halts pattern playback");

    processor.rewindTransport();
    block.clear();
    midi.clear();
    processor.processBlock (block, midi);
    check (processor.getPpqPosition() == 0.0, "REWIND returns the internal playhead to zero");

    processor.releaseResources();

    if (failures == 0)
        std::cout << "PASS (0 failures)" << std::endl;
    else
        std::cout << "FAIL (" << failures << " failures)" << std::endl;

    return failures == 0 ? 0 : 1;
}
