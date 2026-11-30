#include "TrackerGrid.h"
#include "LookAndFeel.h"

#include <cmath>

namespace acna::breaks::ui
{
    namespace
    {
        const std::array<const char*, numLanes> laneNames {
            "CH01 ORIGINAL", "CH02 CHOPS", "CH03 GHOST", "CH04 AMEN", "CH05 PERC", "CH06 GLITCH"
        };

        juce::String hex2 (int value)
        {
            return juce::String::toHexString (juce::jlimit (0, 255, value)).paddedLeft ('0', 2).toUpperCase();
        }
    }

    TrackerGrid::TrackerGrid (ACNABreaksAudioProcessor& p)
        : processor (p)
    {
        setWantsKeyboardFocus (true);
    }

    juce::Colour TrackerGrid::colourFor (int lane) const
    {
        if (const auto* look = dynamic_cast<BreaksLookAndFeel*> (&getLookAndFeel()))
            return laneColour (look->getPalette(), lane);

        return laneColour (palettePresets()[0], lane);
    }

    juce::Rectangle<float> TrackerGrid::gridArea() const
    {
        auto area = getLocalBounds().toFloat().reduced (4.0f);
        area.removeFromTop (headerHeight);
        area.removeFromLeft (stepColumnWidth);
        return area;
    }

    int TrackerGrid::maxLength() const
    {
        int maximum = 1;

        for (int lane = 0; lane < numLanes; ++lane)
            maximum = juce::jmax (maximum, processor.getLaneLength (processor.getActivePattern(), lane));

        return maximum;
    }

    int TrackerGrid::laneForX (float x) const
    {
        const auto area = gridArea();

        if (x < area.getX() || x >= area.getRight())
            return -1;

        return juce::jlimit (0, numLanes - 1,
                             (int) ((x - area.getX()) / (area.getWidth() / (float) numLanes)));
    }

    int TrackerGrid::stepForY (float y) const
    {
        const auto area = gridArea();

        if (y < area.getY() || y >= area.getBottom())
            return -1;

        const auto rowHeight = area.getHeight() / (float) visibleRows;
        return scrollRow + juce::jlimit (0, visibleRows - 1, (int) ((y - area.getY()) / rowHeight));
    }

    TrackerGrid::Cell TrackerGrid::cellAt (juce::Point<float> position) const
    {
        Cell cell;
        const auto lane = laneForX (position.x);
        const auto step = stepForY (position.y);

        if (lane < 0 || step < 0)
            return cell;

        const auto area = gridArea();
        const auto width = area.getWidth() / (float) numLanes;
        const auto height = area.getHeight() / (float) visibleRows;
        cell.lane = lane;
        cell.step = step;
        cell.bounds = juce::Rectangle<float> (area.getX() + width * (float) lane,
                                              area.getY() + height * (float) (step - scrollRow),
                                              width, height);
        return cell;
    }

    void TrackerGrid::setScrollRow (int row)
    {
        scrollRow = juce::jlimit (0, juce::jmax (0, maxLength() - visibleRows), row);
        repaint();
    }

    void TrackerGrid::setSelected (int lane, int step)
    {
        selectedLane = juce::jlimit (0, numLanes - 1, lane);
        selectedStep = juce::jlimit (0, juce::jmax (0, maxLength() - 1), step);

        if (selectedStep < scrollRow)
            scrollRow = selectedStep;
        else if (selectedStep >= scrollRow + visibleRows)
            scrollRow = selectedStep - visibleRows + 1;

        scrollRow = juce::jlimit (0, juce::jmax (0, maxLength() - visibleRows), scrollRow);
        repaint();
    }

    void TrackerGrid::paint (juce::Graphics& g)
    {
        const auto* look = dynamic_cast<BreaksLookAndFeel*> (&getLookAndFeel());
        const auto colours = look != nullptr ? look->getPalette() : palettePresets()[0];

        drawPanel (g, getLocalBounds().toFloat(), colours.panel, colours.grid, 6.0f);

        const auto area = gridArea();
        const auto laneWidth = area.getWidth() / (float) numLanes;
        const auto rowHeight = area.getHeight() / (float) visibleRows;
        const auto pattern = processor.getActivePattern();

        // Header.
        auto header = getLocalBounds().toFloat().reduced (4.0f).removeFromTop (headerHeight);
        header.removeFromLeft (stepColumnWidth);

        g.setColour (colours.muted);
        g.setFont (monoFont (8.0f, juce::Font::bold));
        g.drawText ("STEP", getLocalBounds().toFloat().reduced (4.0f).removeFromTop (headerHeight)
                        .removeFromLeft (stepColumnWidth).toNearestInt(),
                    juce::Justification::centred, false);

        for (int lane = 0; lane < numLanes; ++lane)
        {
            auto cell = juce::Rectangle<float> (header.getX() + laneWidth * (float) lane,
                                                header.getY(), laneWidth - 2.0f, header.getHeight() - 2.0f)
                            .reduced (3.0f, 2.0f);

            g.setColour (colours.raised.withAlpha (0.8f));
            g.fillRoundedRectangle (cell, 3.0f);
            g.setColour (colourFor (lane));
            g.fillRoundedRectangle (cell.getX(), cell.getY(), 2.5f, cell.getHeight(), 1.25f);

            const auto muted = processor.parameters.getRawParameterValue (laneParamId (lane, "mute"))->load() > 0.5f;
            g.setColour (muted ? colours.muted : colours.text);
            g.setFont (monoFont (8.2f, juce::Font::bold));
            g.drawText (laneNames[(size_t) lane], cell.reduced (7.0f, 0.0f).withTrimmedRight (54.0f).toNearestInt(),
                        juce::Justification::centredLeft, false);

            g.setColour (muted ? colours.muted : colours.accent);
            g.setFont (monoFont (7.6f, juce::Font::bold));
            g.drawText (juce::String (processor.getLaneLength (pattern, lane)).paddedLeft ('0', 2)
                            + "  " + (muted ? "MUTE" : "ON"),
                        cell.reduced (4.0f, 0.0f).toNearestInt(), juce::Justification::centredRight, false);
        }

        // Rows.
        for (int row = 0; row < visibleRows; ++row)
        {
            const auto step = scrollRow + row;

            if (step >= maxLength())
                break;

            const auto rowY = area.getY() + rowHeight * (float) row;
            const auto isBar = step % 4 == 0;

            g.setColour (isBar ? colours.grid.withAlpha (0.55f) : colours.grid.withAlpha (0.20f));
            g.fillRect (area.getX(), rowY + rowHeight - 1.0f, area.getWidth(), 1.0f);

            if (isBar)
            {
                g.setColour (colours.accent.withAlpha (0.16f));
                g.fillRect (area.getX(), rowY, area.getWidth(), rowHeight);
            }

            g.setColour (isBar ? colours.accent : colours.muted.withAlpha (0.75f));
            g.setFont (monoFont (8.5f, juce::Font::bold));
            g.drawText (hex2 (step), 4.0f, rowY, stepColumnWidth - 8.0f, rowHeight,
                        juce::Justification::centredRight, false);

            for (int lane = 0; lane < numLanes; ++lane)
            {
                const auto laneLength = processor.getLaneLength (pattern, lane);

                if (step >= laneLength)
                    continue;

                const auto cell = juce::Rectangle<float> (area.getX() + laneWidth * (float) lane,
                                                          rowY, laneWidth, rowHeight).reduced (1.0f, 0.5f);
                const auto event = processor.getEvent (pattern, lane, step);
                const auto selected = lane == selectedLane && step == selectedStep;
                const auto playing = processor.isTransportRunning()
                                  && processor.getPlayheadStep (lane) == step;
                const auto muted = processor.parameters.getRawParameterValue (laneParamId (lane, "mute"))->load() > 0.5f;

                if (playing)
                {
                    g.setColour (colourFor (lane).withAlpha (0.24f));
                    g.fillRect (cell);
                }

                if (selected)
                {
                    g.setColour (colours.accent.withAlpha (0.22f));
                    g.fillRect (cell);
                    g.setColour (colours.accent);
                    g.drawRect (cell, 1.0f);
                }

                if (event.isEmpty())
                {
                    g.setColour (colours.muted.withAlpha (selected ? 0.8f : 0.30f));
                    g.setFont (monoFont (8.0f));
                    g.drawText ("..  ..  --- ..", cell.reduced (5.0f, 0.0f).toNearestInt(),
                                juce::Justification::centredLeft, false);
                    continue;
                }

                const auto alpha = muted ? 0.35f : (selected ? 1.0f : 0.88f);
                g.setColour (colourFor (lane).withAlpha (alpha));
                g.setFont (monoFont (9.2f, juce::Font::bold));
                g.drawText (hex2 (event.note), cell.getX() + 5.0f, cell.getY(),
                            22.0f, cell.getHeight(), juce::Justification::centredLeft, false);

                g.setColour (colours.text.withAlpha (selected ? 0.9f : 0.55f));
                g.setFont (monoFont (7.8f));
                g.drawText (hex2 (event.velocity), cell.getX() + 28.0f, cell.getY(),
                            22.0f, cell.getHeight(), juce::Justification::centredLeft, false);

                g.setColour (event.command == TrackerCommand::none
                                 ? colours.muted.withAlpha (0.45f)
                                 : colours.secondary.withAlpha (selected ? 1.0f : 0.8f));
                g.setFont (monoFont (7.8f, juce::Font::bold));
                g.drawText (trackerCommandCode (event.command) + " " + hex2 (event.value),
                            cell.getX() + 52.0f, cell.getY(),
                            juce::jmax (20.0f, cell.getWidth() - 56.0f), cell.getHeight(),
                            juce::Justification::centredLeft, false);
            }
        }

        // Playhead label.
        if (processor.isTransportRunning())
        {
            g.setColour (colours.secondary.withAlpha (0.7f));
            g.setFont (monoFont (7.5f, juce::Font::bold));
            g.drawText ("PPQ " + juce::String (processor.getPpqPosition(), 2),
                        area.getRight() - 90.0f, 4.0f, 86.0f, headerHeight - 6.0f,
                        juce::Justification::centredRight, false);
        }
    }

    void TrackerGrid::mouseDown (const juce::MouseEvent& event)
    {
        grabKeyboardFocus();

        const auto headerArea = getLocalBounds().toFloat().reduced (4.0f).removeFromTop (headerHeight);

        if (headerArea.contains (event.position))
        {
            const auto lane = laneForX (event.position.x);

            if (lane >= 0)
            {
                if (auto* parameter = processor.parameters.getParameter (laneParamId (lane, "mute")))
                    parameter->setValueNotifyingHost (parameter->getValue() > 0.5f ? 0.0f : 1.0f);

                repaint();
            }

            return;
        }

        const auto cell = cellAt (event.position);

        if (cell.lane < 0 || cell.step < 0)
            return;

        if (event.mods.isPopupMenu())
        {
            showMenu (cell.lane, cell.step);
            return;
        }

        setSelected (cell.lane, cell.step);

        if (onSelectionChanged)
            onSelectionChanged (selectedLane, selectedStep);
    }

    void TrackerGrid::mouseDrag (const juce::MouseEvent& event)
    {
        const auto cell = cellAt (event.position);

        if (cell.lane < 0 || cell.step < 0)
            return;

        if (cell.lane != selectedLane || cell.step != selectedStep)
        {
            setSelected (cell.lane, cell.step);

            if (onSelectionChanged)
                onSelectionChanged (selectedLane, selectedStep);
        }
    }

    void TrackerGrid::mouseWheelMove (const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
    {
        if (event.mods.isShiftDown())
        {
            nudgeVelocity (selectedLane, selectedStep, wheel.deltaY > 0.0f ? 4 : -4);
            return;
        }

        setScrollRow (scrollRow + (wheel.deltaY < 0.0f ? 2 : -2));
    }

    bool TrackerGrid::keyPressed (const juce::KeyPress& key)
    {
        const auto code = key.getKeyCode();

        if (code == juce::KeyPress::upKey)
            setSelected (selectedLane, selectedStep - 1);
        else if (code == juce::KeyPress::downKey)
            setSelected (selectedLane, selectedStep + 1);
        else if (code == juce::KeyPress::leftKey)
            setSelected (selectedLane - 1, selectedStep);
        else if (code == juce::KeyPress::rightKey)
            setSelected (selectedLane + 1, selectedStep);
        else if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey)
            clearCell (selectedLane, selectedStep);
        else if (code == '+' || code == '=')
            nudgeVelocity (selectedLane, selectedStep, 4);
        else if (code == '-' || code == '_')
            nudgeVelocity (selectedLane, selectedStep, -4);
        else if (code == juce::KeyPress::returnKey)
            toggleCell (selectedLane, selectedStep);
        else
            return false;

        if (onSelectionChanged)
            onSelectionChanged (selectedLane, selectedStep);

        return true;
    }

    void TrackerGrid::toggleCell (int lane, int step)
    {
        const auto pattern = processor.getActivePattern();
        auto event = processor.getEvent (pattern, lane, step);
        const auto sliceCount = juce::jmax (1, processor.getSliceCount());

        if (event.isEmpty())
        {
            event.note = step % sliceCount;
            event.velocity = 100;
            event.probability = 100;
        }
        else
        {
            event = { };
        }

        processor.setEvent (pattern, lane, step, event);
        setSelected (lane, step);
        repaint();

        if (onEventChanged)
            onEventChanged();
    }

    void TrackerGrid::clearCell (int lane, int step)
    {
        processor.setEvent (processor.getActivePattern(), lane, step, { });
        repaint();

        if (onEventChanged)
            onEventChanged();
    }

    void TrackerGrid::nudgeVelocity (int lane, int step, int amount)
    {
        const auto pattern = processor.getActivePattern();
        auto event = processor.getEvent (pattern, lane, step);

        if (event.isEmpty())
            return;

        event.velocity = juce::jlimit (1, 127, event.velocity + amount);
        processor.setEvent (pattern, lane, step, event);
        repaint();

        if (onEventChanged)
            onEventChanged();
    }

    void TrackerGrid::showMenu (int lane, int step)
    {
        juce::PopupMenu menu;
        const auto event = processor.getEvent (processor.getActivePattern(), lane, step);

        menu.addSectionHeader ("CH " + juce::String (lane + 1) + "  /  STEP " + hex2 (step));
        menu.addItem (1, "TOGGLE NOTE", true, ! event.isEmpty());
        menu.addItem (2, "CLEAR", true, ! event.isEmpty());
        menu.addSeparator();

        for (int command = 0; command <= (int) TrackerCommand::ratchet; ++command)
            menu.addItem (100 + command, trackerCommandName ((TrackerCommand) command),
                          true, (int) event.command == command);

        juce::Component::SafePointer<TrackerGrid> safeThis (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                            [safeThis, lane, step] (int result)
                            {
                                if (safeThis == nullptr || result == 0)
                                    return;

                                if (result == 1)
                                {
                                    safeThis->toggleCell (lane, step);
                                    return;
                                }

                                if (result == 2)
                                {
                                    safeThis->clearCell (lane, step);
                                    return;
                                }

                                if (result >= 100)
                                {
                                    const auto pattern = safeThis->processor.getActivePattern();
                                    auto event = safeThis->processor.getEvent (pattern, lane, step);
                                    event.command = (TrackerCommand) (result - 100);

                                    if (event.command != TrackerCommand::none && event.isEmpty())
                                    {
                                        event.note = step % juce::jmax (1, safeThis->processor.getSliceCount());
                                        event.velocity = 100;
                                    }

                                    safeThis->processor.setEvent (pattern, lane, step, event);
                                    safeThis->setSelected (lane, step);
                                    safeThis->repaint();

                                    if (safeThis->onEventChanged)
                                        safeThis->onEventChanged();
                                }
                            });
    }
}
