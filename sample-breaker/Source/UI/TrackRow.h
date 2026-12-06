#pragma once

#include "WaveformView.h"

namespace sb::ui
{
/** Arrow + "DRAG": start an external drag of the stem's WAV into the DAW. */
class DragHandle : public juce::Component
{
public:
    DragHandle() { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    std::function<void()> onDragOut;
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! started && e.getDistanceFromDragStart() > 4) { started = true; if (onDragOut) onDragOut(); }
    }
    void mouseDown (const juce::MouseEvent&) override { started = false; }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
private:
    bool started = false;
};

/** One stem: name, play / S / M, waveform, drag handle. */
class TrackRow : public juce::Component, public Animated
{
public:
    TrackRow();

    void setNames (const juce::String& primary, const juce::String& alternative);
    void showAlternativeName (bool alt);
    void setCompactness (float c)  { compact = c; resized(); repaint(); }   // 0 full, 1 compact

    PlayButton play;
    TextLink solo, mute;
    WaveformView wave;
    DragHandle drag;
    Reveal entrance;      // applied to the label column

    void resized() override;
    void paint (juce::Graphics&) override;
    bool needsAnimation (double now) const override;

private:
    juce::String nameA, nameB;
    Tween nameSwap;       // 0 shows A, 1 shows B
    float compact = 0;
    juce::Rectangle<float> labelArea;
};

/** Holds the four rows, animates their heights (2 <-> 4 stems) and draws the spinner overlay. */
class TracksArea : public juce::Component, public Animated
{
public:
    TracksArea();

    TrackRow rows[4];

    /** Row visibility for 2 stems (rows 0 and 3) or 4 stems (all). */
    void setFourStems (bool four, bool animate = true);
    bool isFourStems() const noexcept { return fourStems; }

    void setProcessing (bool p, const juce::String& shortStatus);
    void setEmptyHint (bool show) { emptyHint = show; repaint(); }

    /** Row index (0..3) shown for each stem of the current song. */
    static int rowForStem (int stemIndex, int numStems) { return numStems == 4 ? stemIndex : (stemIndex == 0 ? 0 : 3); }

    void resized() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    bool needsAnimation (double now) const override;
    void tick (double now);   // re-layout while heights animate

private:
    bool fourStems = false, processing = false, emptyHint = true;
    juce::String spinnerText;
    Tween heights[4], rowAlpha[4], overlay;
};
} // namespace sb::ui
