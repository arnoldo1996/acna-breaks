#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <JuceHeader.h>
#include <cmath>
#include <iostream>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;

    acna::breaks::ACNABreaksAudioProcessor processor;
    processor.prepareToPlay (44100.0, 512);

    const auto sampleRate = 44100.0;
    const auto length = (int) (sampleRate * 2.0);
    juce::AudioBuffer<float> buffer (2, length);
    buffer.clear();
    juce::Random random (0x51ed270b);

    for (int hit = 0; hit < 8; ++hit)
    {
        const auto start = hit * (length / 8);
        const auto hitLength = (int) (sampleRate * (hit % 2 == 0 ? 0.20 : 0.12));

        for (int i = 0; i < hitLength && start + i < length; ++i)
        {
            const auto t = (double) i / sampleRate;
            const auto envelope = std::exp (-t * (hit % 2 == 0 ? 16.0 : 30.0));
            const auto tone = hit % 2 == 0
                                  ? std::sin (2.0 * juce::MathConstants<double>::pi * 58.0 * t)
                                  : (random.nextFloat() * 2.0 - 1.0);
            const auto value = (float) (tone * envelope * 0.7);

            for (int channel = 0; channel < 2; ++channel)
                buffer.addSample (channel, start + i, value);
        }
    }

    processor.loadSampleFromBuffer (buffer, sampleRate, "AMEN_165_EDIT.wav", "", 58);
    processor.setPatternSlot (1);
    processor.generatePattern();

    auto* editor = static_cast<ACNABreaksAudioProcessorEditor*> (processor.createEditor());
    editor->setSize (1500, 960);

    const auto base = argc > 1 ? juce::File (juce::String (argv[1]))
                               : juce::File::getCurrentWorkingDirectory().getChildFile ("acna-breaks-preview.png");

    for (int page = 0; page < 7; ++page)
    {
        editor->showPageForPreview (page);
        auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        auto file = base.getSiblingFile (base.getFileNameWithoutExtension()
                                         + "-p" + juce::String (page + 1) + ".png");
        file.deleteFile();
        auto stream = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream());

        if (stream != nullptr)
        {
            juce::PNGImageFormat format;
            format.writeImageToStream (image, *stream);
            stream->flush();
            std::cout << "Wrote " << file.getFullPathName() << std::endl;
        }
    }

    // Spectral view check.
    editor->showSpectrumForPreview();
    auto spectralImage = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    auto spectralFile = base.getSiblingFile ("acna-breaks-spectrum.png");
    spectralFile.deleteFile();
    auto spectralStream = std::unique_ptr<juce::FileOutputStream> (spectralFile.createOutputStream());

    if (spectralStream != nullptr)
    {
        juce::PNGImageFormat format;
        format.writeImageToStream (spectralImage, *spectralStream);
        spectralStream->flush();
        std::cout << "Wrote " << spectralFile.getFullPathName() << std::endl;
    }

    // Compact layout check.
    editor->setSize (1200, 760);

    for (int page = 0; page < 7; ++page)
    {
        editor->showPageForPreview (page);
        auto compact = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        auto compactFile = base.getSiblingFile ("acna-breaks-compact-p" + juce::String (page + 1) + ".png");
        compactFile.deleteFile();
        auto compactStream = std::unique_ptr<juce::FileOutputStream> (compactFile.createOutputStream());

        if (compactStream != nullptr)
        {
            juce::PNGImageFormat format;
            format.writeImageToStream (compact, *compactStream);
            compactStream->flush();
            std::cout << "Wrote " << compactFile.getFullPathName() << std::endl;
        }
    }

    delete editor;
    processor.releaseResources();
    return 0;
}
