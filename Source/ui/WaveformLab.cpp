#include "WaveformLab.h"
#include "LookAndFeel.h"
#include "Theme.h"

#include <cmath>

namespace acna::breaks::ui
{
    namespace
    {
        constexpr float dnaHeight = 22.0f;
        constexpr float sidePadding = 10.0f;
    }

    WaveformLab::WaveformLab (ACNABreaksAudioProcessor& p)
        : processor (p)
    {
        setMouseCursor (juce::MouseCursor::CrosshairCursor);
    }

    void WaveformLab::setSpectralView (bool active, juce::Image image)
    {
        spectralView = active;
        spectralCells.clear();
        spectralColumns = 0;
        spectralRows = 0;

        if (active && image.isValid())
        {
            spectralColumns = 220;
            spectralRows = 64;
            spectralCells.reserve ((size_t) spectralColumns * (size_t) spectralRows);

            for (int y = 0; y < spectralRows; ++y)
                for (int x = 0; x < spectralColumns; ++x)
                {
                    const auto sourceX = (int) ((juce::int64) x * image.getWidth() / spectralColumns);
                    const auto sourceY = (int) ((juce::int64) y * image.getHeight() / spectralRows);
                    spectralCells.push_back (image.getPixelAt (juce::jlimit (0, image.getWidth() - 1, sourceX),
                                                               juce::jlimit (0, image.getHeight() - 1, sourceY)));
                }
        }

        repaint();
    }

    juce::Rectangle<float> WaveformLab::waveformArea() const
    {
        auto area = getLocalBounds().toFloat().reduced (sidePadding, 6.0f);
        area.removeFromTop (dnaHeight + 4.0f);
        area.removeFromBottom (14.0f);
        return area;
    }

    WaveformLab::View WaveformLab::getView() const
    {
        View view;
        view.length = 1.0 / juce::jlimit (1.0, 32.0, zoom);
        view.start = juce::jlimit (0.0, juce::jmax (0.0, 1.0 - view.length), viewStart);
        return view;
    }

    void WaveformLab::clampView()
    {
        zoom = juce::jlimit (1.0, 32.0, zoom);
        viewStart = juce::jlimit (0.0, juce::jmax (0.0, 1.0 - 1.0 / zoom), viewStart);
    }

    double WaveformLab::xToSample (float x) const
    {
        const auto sample = processor.getSample();
        const auto area = waveformArea();

        if (sample == nullptr || area.getWidth() <= 0.0f)
            return 0.0;

        const auto view = getView();
        const auto fraction = juce::jlimit (0.0, 1.0, (double) (x - area.getX()) / (double) area.getWidth());
        return (view.start + fraction * view.length) * (double) sample->length();
    }

    float WaveformLab::sampleToX (int sampleIndex) const
    {
        const auto sample = processor.getSample();
        const auto area = waveformArea();

        if (sample == nullptr || sample->length() <= 0)
            return area.getX();

        const auto view = getView();
        const auto normalised = (double) sampleIndex / (double) sample->length();
        return area.getX() + (float) (((normalised - view.start) / view.length) * (double) area.getWidth());
    }

    int WaveformLab::findMarker (float x) const
    {
        const auto markers = processor.getSliceMarkers();
        int best = -1;
        float bestDistance = 6.0f;

        for (int index = 1; index + 1 < (int) markers.size(); ++index)
        {
            const auto markerX = sampleToX (markers[(size_t) index]);
            const auto distance = std::abs (markerX - x);

            if (distance < bestDistance)
            {
                bestDistance = distance;
                best = index;
            }
        }

        return best;
    }

    int WaveformLab::sliceAt (float x) const
    {
        const auto sample = processor.getSample();

        if (sample == nullptr || sample->slices.empty())
            return 0;

        const auto sampleIndex = (int) xToSample (x);

        for (int index = 0; index < sample->numSlices(); ++index)
        {
            const auto& slice = sample->slices[(size_t) index];

            if (sampleIndex >= slice.start && sampleIndex < slice.end)
                return index;
        }

        return sampleIndex < sample->slices.front().start ? 0 : sample->numSlices() - 1;
    }

    void WaveformLab::setSelectedSlice (int index)
    {
        const auto sample = processor.getSample();
        const auto count = sample != nullptr ? sample->numSlices() : 0;
        selectedSlice = juce::jlimit (0, juce::jmax (0, count - 1), index);
        repaint();
    }

    void WaveformLab::paint (juce::Graphics& g)
    {
        const auto* look = dynamic_cast<BreaksLookAndFeel*> (&getLookAndFeel());
        const auto colours = look != nullptr ? look->getPalette() : palettePresets()[0];

        ui::drawPanel (g, getLocalBounds().toFloat(), colours.panel, colours.grid, 7.0f);

        const auto sample = processor.getSample();
        const auto area = waveformArea();

        // Break DNA strip.
        auto dnaArea = getLocalBounds().toFloat().reduced (sidePadding, 6.0f).removeFromTop (dnaHeight);
        g.setColour (colours.raised.withAlpha (0.7f));
        g.fillRoundedRectangle (dnaArea, 3.0f);
        g.setColour (colours.muted);
        g.setFont (monoFont (8.0f, juce::Font::bold));
        g.drawText ("BREAK DNA", dnaArea.removeFromLeft (72.0f).toNearestInt(),
                    juce::Justification::centredLeft, false);

        if (sample != nullptr)
        {
            const auto cellWidth = dnaArea.getWidth() / 16.0f;

            for (int step = 0; step < 16; ++step)
            {
                auto cell = juce::Rectangle<float> (dnaArea.getX() + cellWidth * (float) step,
                                                    dnaArea.getY(), cellWidth - 1.0f, dnaArea.getHeight())
                                .reduced (1.0f, 2.0f);
                const auto accent = juce::jlimit (0.0f, 1.0f, sample->dna.accent[(size_t) step]);

                g.setColour (step % 4 == 0 ? colours.grid : colours.grid.withAlpha (0.45f));
                g.fillRect (cell.withHeight (1.0f).withY (cell.getBottom() - 1.0f));
                g.setColour (colours.secondary.withAlpha (0.28f + accent * 0.6f));
                g.fillRect (cell.withTrimmedTop (cell.getHeight() * (1.0f - accent)));

                if (sample->dna.kickMask[(size_t) step] != 0)
                {
                    g.setColour (colours.accent);
                    g.fillRect (cell.getX(), cell.getY() + 1.0f, 3.0f, 2.0f);
                }

                if (sample->dna.snareMask[(size_t) step] != 0)
                {
                    g.setColour (juce::Colour (0xffff5b3d));
                    g.fillRect (cell.getX() + 4.0f, cell.getY() + 1.0f, 3.0f, 2.0f);
                }

                if (step % 2 == 1)
                {
                    g.setColour (colours.muted.withAlpha (0.25f));
                    g.drawVerticalLine ((int) cell.getX(), cell.getY(), cell.getBottom());
                }
            }
        }

        if (sample == nullptr || sample->length() <= 0)
        {
            g.setColour (colours.muted);
            g.setFont (labelFont (15.0f));
            g.drawText ("DROP A BREAK OR LOAD FROM THE SAMPLE LAB", getLocalBounds(),
                        juce::Justification::centred, false);
            return;
        }

        const auto total = sample->length();
        const auto view = getView();
        const auto mid = area.getCentreY();
        const auto height = area.getHeight() * 0.44f;

        // Bar grid.
        for (int bar = 0; bar <= 16; ++bar)
        {
            const auto x = area.getX() + area.getWidth() * (float) bar / 16.0f;
            g.setColour (colours.grid.withAlpha (bar % 4 == 0 ? 0.55f : 0.20f));
            g.drawVerticalLine ((int) x, area.getY(), area.getBottom());
        }

        g.setColour (colours.grid.withAlpha (0.8f));
        g.drawHorizontalLine ((int) mid, area.getX(), area.getRight());

        const auto spectral = spectralView && ! spectralCells.empty();

        if (spectral && spectralColumns > 0 && spectralRows > 0)
        {
            const auto cellWidth = area.getWidth() / (float) spectralColumns;
            const auto cellHeight = area.getHeight() / (float) spectralRows;

            for (int row = 0; row < spectralRows; ++row)
                for (int column = 0; column < spectralColumns; ++column)
                {
                    const auto colour = spectralCells[(size_t) (row * spectralColumns + column)];
                    g.setColour (colour);
                    g.fillRect (area.getX() + cellWidth * (float) column,
                                area.getY() + cellHeight * (float) row,
                                cellWidth + 1.0f, cellHeight + 1.0f);
                }
        }

        // Slice tint and reverse indicators.
        for (int index = 0; index < sample->numSlices(); ++index)
        {
            const auto& slice = sample->slices[(size_t) index];
            const auto x0 = sampleToX (slice.start);
            const auto x1 = sampleToX (slice.end);

            if (x1 < area.getX() || x0 > area.getRight())
                continue;

            auto region = juce::Rectangle<float> (x0, area.getY(), juce::jmax (1.0f, x1 - x0), area.getHeight());
            const auto colour = laneColour (colours, (int) slice.role);

            g.setColour (colour.withAlpha (index == selectedSlice ? 0.17f : 0.055f));
            g.fillRect (region);

            if (slice.mute)
            {
                g.setColour (colours.background.withAlpha (0.55f));
                g.fillRect (region);
            }

            if (slice.reverse)
            {
                g.setColour (colour.withAlpha (0.55f));

                for (float x = region.getX() + 6.0f; x < region.getRight() - 4.0f; x += 12.0f)
                {
                    g.drawLine (x, mid - 4.0f, x + 5.0f, mid, 1.0f);
                    g.drawLine (x + 5.0f, mid, x, mid + 4.0f, 1.0f);
                }
            }

            if (region.getWidth() > 46.0f)
            {
                juce::String flags;

                if (slice.reverse)
                    flags << "REV ";

                if (std::abs (slice.pitch) > 0.01f)
                    flags << (slice.pitch > 0.0f ? "+" : "") << juce::String (slice.pitch, 1) << "st ";

                if (std::abs (slice.gain - 1.0f) > 0.01f)
                    flags << "x" << juce::String (slice.gain, 2) << " ";

                if (slice.loop)
                    flags << "LOOP ";

                if (slice.mute)
                    flags << "MUTE";

                if (flags.isNotEmpty())
                {
                    g.setColour (colour.withAlpha (0.9f));
                    g.setFont (monoFont (7.0f, juce::Font::bold));
                    g.drawFittedText (flags, juce::Rectangle<int> ((int) region.getX() + 4, (int) region.getY() + 2,
                                                                  (int) region.getWidth() - 6, 10),
                                      juce::Justification::centredLeft, 1);
                }
            }

            if (index == selectedSlice)
            {
                g.setColour (colour.withAlpha (0.8f));
                g.drawRect (region.reduced (0.5f), 1.0f);
            }
        }

        if (! spectral)
        {
            // Ghost original.
            const auto firstSample = (int) (view.start * (double) total);
            const auto lastSample = (int) ((view.start + view.length) * (double) total);
            const auto pixelWidth = juce::jmax (1, (int) area.getWidth());
            juce::Path ghost, wave;

            for (int pixel = 0; pixel < pixelWidth; ++pixel)
            {
                const auto a = firstSample + (int) ((juce::int64) pixel * (lastSample - firstSample) / pixelWidth);
                const auto b = firstSample + (int) ((juce::int64) (pixel + 1) * (lastSample - firstSample) / pixelWidth);
                float peak = 0.0f;

                for (int index = a; index < juce::jmin (total, juce::jmax (a + 1, b)); ++index)
                    for (int channel = 0; channel < 2; ++channel)
                        peak = juce::jmax (peak, std::abs (sample->sample (channel, index)));

                const auto h = peak * height;
                const auto x = area.getX() + (float) pixel;
                ghost.startNewSubPath (x, mid - h);
                ghost.lineTo (x, mid + h);
            }

            g.setColour (colours.muted.withAlpha (0.35f));
            g.strokePath (ghost, juce::PathStrokeType (1.0f));

            // Processed waveform overlay, dimmed for muted slices.
            for (int pixel = 0; pixel < pixelWidth; ++pixel)
            {
                const auto a = firstSample + (int) ((juce::int64) pixel * (lastSample - firstSample) / pixelWidth);
                const auto b = firstSample + (int) ((juce::int64) (pixel + 1) * (lastSample - firstSample) / pixelWidth);
                float peak = 0.0f;

                for (int index = a; index < juce::jmin (total, juce::jmax (a + 1, b)); ++index)
                    for (int channel = 0; channel < 2; ++channel)
                        peak = juce::jmax (peak, std::abs (sample->sample (channel, index)));

                const auto h = peak * height;
                const auto x = area.getX() + (float) pixel;
                g.setColour (colours.text.withAlpha (0.72f));
                g.drawVerticalLine ((int) x, mid - h, mid + h);
            }
        }

        // Slice markers.
        const auto markers = processor.getSliceMarkers();

        for (int index = 1; index + 1 < (int) markers.size(); ++index)
        {
            const auto x = sampleToX (markers[(size_t) index]);
            g.setColour (colours.accent.withAlpha (index == selectedSlice || index == selectedSlice + 1 ? 0.95f : 0.55f));
            g.drawVerticalLine ((int) x, area.getY(), area.getBottom());
            g.fillEllipse (x - 2.5f, area.getY() + 2.0f, 5.0f, 5.0f);
        }

        // Playhead.
        if (processor.isTransportRunning())
        {
            const auto ppq = processor.getPpqPosition();
            const auto barLength = (double) juce::jmax (0.25f, processor.getBarLengthBeats());
            const auto position = std::fmod (juce::jmax (0.0, ppq), barLength) / barLength;
            const auto x = sampleToX ((int) (position * (double) total));
            g.setColour (colours.secondary.withAlpha (0.9f));
            g.drawVerticalLine ((int) x, area.getY(), area.getBottom());
        }

        // Footer readouts.
        g.setColour (colours.muted);
        g.setFont (monoFont (8.5f, juce::Font::bold));
        g.drawText ((spectral ? "SPECTRUM  /  " : "")
                        + juce::String (sample->numSlices()) + " SLICES   /   "
                        + juce::String (sample->dna.summary()),
                    area.getX(), area.getBottom() + 2.0f, area.getWidth() * 0.7f, 12.0f,
                    juce::Justification::centredLeft, false);
        g.drawText ("ZOOM x" + juce::String (zoom, 1),
                    area.getRight() - 100.0f, area.getBottom() + 2.0f, 100.0f, 12.0f,
                    juce::Justification::centredRight, false);
    }

    void WaveformLab::mouseDown (const juce::MouseEvent& event)
    {
        const auto sample = processor.getSample();

        if (sample == nullptr)
            return;

        const auto marker = findMarker ((float) event.x);

        if (event.mods.isPopupMenu())
        {
            if (marker >= 0)
            {
                auto markers = processor.getSliceMarkers();
                markers.erase (markers.begin() + marker);
                processor.setSliceMarkers (markers);
                setSelectedSlice (juce::jmax (0, marker - 1));

                if (onSlicesChanged)
                    onSlicesChanged();

                repaint();
            }

            return;
        }

        if (event.mods.isShiftDown())
        {
            panning = true;
            panAnchorX = (float) event.x;
            panAnchorStart = viewStart;
            return;
        }

        if (event.mods.isAltDown())
        {
            const auto position = (int) xToSample ((float) event.x);
            auto markers = processor.getSliceMarkers();
            markers.push_back (position);
            processor.setSliceMarkers (markers);
            setSelectedSlice (sliceAt ((float) event.x));

            if (onSliceSelected)
                onSliceSelected (selectedSlice);

            if (onSlicesChanged)
                onSlicesChanged();

            repaint();
            return;
        }

        if (marker >= 0)
        {
            draggingMarker = marker;
            setSelectedSlice (juce::jmax (0, marker - 1));

            if (onSliceSelected)
                onSliceSelected (selectedSlice);

            return;
        }

        setSelectedSlice (sliceAt ((float) event.x));
        draggingSelection = true;

        if (onSliceSelected)
            onSliceSelected (selectedSlice);
    }

    void WaveformLab::mouseDrag (const juce::MouseEvent& event)
    {
        if (draggingMarker >= 0)
        {
            auto markers = processor.getSliceMarkers();

            if (juce::isPositiveAndBelow (draggingMarker, (int) markers.size()))
            {
                markers[(size_t) draggingMarker] = (int) xToSample ((float) event.x);
                processor.setSliceMarkers (markers);

                if (onSlicesChanged)
                    onSlicesChanged();

                repaint();
            }

            return;
        }

        if (panning)
        {
            const auto area = waveformArea();
            const auto delta = (float) event.x - panAnchorX;
            viewStart = panAnchorStart - (double) delta / (double) juce::jmax (1.0f, area.getWidth()) / zoom;
            clampView();
            repaint();
            return;
        }

        if (draggingSelection)
        {
            setSelectedSlice (sliceAt ((float) event.x));

            if (onSliceSelected)
                onSliceSelected (selectedSlice);
        }
    }

    void WaveformLab::mouseUp (const juce::MouseEvent&)
    {
        draggingMarker = -1;
        panning = false;
        draggingSelection = false;
    }

    void WaveformLab::mouseDoubleClick (const juce::MouseEvent& event)
    {
        const auto marker = findMarker ((float) event.x);

        if (marker >= 0)
        {
            auto markers = processor.getSliceMarkers();
            markers.erase (markers.begin() + marker);
            processor.setSliceMarkers (markers);
        }
        else
        {
            processor.detectSlices (processor.getSliceSensitivity());
        }

        setSelectedSlice (juce::jlimit (0, juce::jmax (0, processor.getSliceCount() - 1), selectedSlice));

        if (onSlicesChanged)
            onSlicesChanged();

        repaint();
    }

    void WaveformLab::mouseWheelMove (const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
    {
        const auto sample = processor.getSample();

        if (sample == nullptr)
            return;

        const auto area = waveformArea();
        const auto anchor = xToSample ((float) event.x);
        const auto fraction = juce::jlimit (0.0, 1.0,
                                            (double) ((float) event.x - area.getX()) / (double) juce::jmax (1.0f, area.getWidth()));

        if (event.mods.isShiftDown())
        {
            viewStart -= (double) wheel.deltaY * 0.15 / zoom;
        }
        else
        {
            zoom *= std::pow (2.0, (double) wheel.deltaY * 3.0);
            zoom = juce::jlimit (1.0, 32.0, zoom);
            const auto normalised = anchor / (double) sample->length();
            viewStart = normalised - fraction / zoom;
        }

        clampView();
        repaint();
    }
}
