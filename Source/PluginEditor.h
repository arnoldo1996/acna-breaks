#pragma once

#include "PluginProcessor.h"
#include "ui/LookAndFeel.h"
#include "ui/TrackerGrid.h"
#include "ui/WaveformLab.h"

#include <array>
#include <memory>

class ACNABreaksAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                              private juce::Timer
{
public:
    explicit ACNABreaksAudioProcessorEditor (acna::breaks::ACNABreaksAudioProcessor&);
    ~ACNABreaksAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    void setStatus (const juce::String&);
    void loadSampleFile (const juce::File&);
    void autoSlice();
    void resampleCurrentPattern();
    void renderWav (int bars);
    void renderMidi();
    void savePatternFile();
    void renderSlices();
    void generatePattern();
    void mutatePattern();
    void generateFill();
    void refreshAll();
    float getScale() const noexcept { return uiScale; }
    void showPageForPreview (int index) { setPage (index); }
    void showSpectrumForPreview();

private:
    class SamplePage;
    class TrackerPage;
    class TapePage;
    class MutatePage;
    class PerformPage;
    class FxPage;
    class SongPage;

    void timerCallback() override;
    void setPage (int index);
    void updatePageVisibility();
    void updatePalette();
    void applyFonts();
    void configureHeaderButton (juce::TextButton&, bool accent = false);
    void chooseSample();
    void panic();
    void beginFileExport (int kind, int bars = 4);
    void showExportMenu();

    acna::breaks::ACNABreaksAudioProcessor& processor;
    BreaksLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltipWindow { this, 500 };

    acna::breaks::ui::WaveformLab waveform;
    std::unique_ptr<SamplePage> samplePage;
    std::unique_ptr<TrackerPage> trackerPage;
    std::unique_ptr<TapePage> tapePage;
    std::unique_ptr<MutatePage> mutatePage;
    std::unique_ptr<PerformPage> performPage;
    std::unique_ptr<FxPage> fxPage;
    std::unique_ptr<SongPage> songPage;

    juce::Label logo;
    juce::Label brand;
    juce::Label wordmark;
    juce::Label subtitle;
    juce::Label version;
    juce::Label sampleName;
    juce::Label tempoReadout;
    juce::Label syncReadout;
    juce::Label positionReadout;
    juce::Label sourceReadout;
    juce::Label statusReadout;
    juce::Label footerLeft;
    juce::Label footerRight;

    juce::TextButton loadButton { "LOAD BREAK" };
    juce::TextButton detectButton { "AUTO SLICE" };
    juce::TextButton runButton { "PLAY" };
    juce::TextButton stopButton { "STOP" };
    juce::TextButton rewindButton { "REWIND" };
    juce::TextButton auditionBreakButton { "AUDITION BREAK" };
    juce::TextButton tempoSyncButton { "TEMPO SYNC" };
    juce::TextButton dawSyncButton { "DAW SYNC" };
    juce::Slider internalTempo;
    juce::Label bpmLabel;
    juce::TextButton exportButton { "EXPORT" };
    juce::TextButton newSessionButton { "NEW SESSION" };
    juce::TextButton tapeStopButton { "TAPE STOP" };
    juce::TextButton panicButton { "PANIC" };
    std::array<juce::TextButton, 7> pageTabs;
    juce::ComboBox paletteChooser;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> tempoSyncAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> dawSyncAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> tempoAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> paletteAttachment;
    std::unique_ptr<juce::FileChooser> fileChooser;

    int pageIndex = 0;
    int selectedSlice = 0;
    int paletteIndex = -1;
    int paramPaletteSeen = -1;
    int appliedBrandMode = -1;
    bool brandModeActive = true;
    float uiScale = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ACNABreaksAudioProcessorEditor)
};
