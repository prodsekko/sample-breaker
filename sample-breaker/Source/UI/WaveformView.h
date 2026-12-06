#pragma once

#include "Widgets.h"
#include "Engine/SeparationJob.h"

namespace sb::ui
{
/** Edison-style waveform: peak envelope (translucent) + RMS body (solid), grid, playhead. */
class WaveformView : public juce::Component, public Animated
{
public:
    WaveformView();

    void setWave (std::shared_ptr<const LoadedSong> songRef, const WaveformSummary* summary);
    void clearWave();
    bool hasWave() const noexcept { return wave != nullptr; }

    /** Reveal from left to right (1 = fully drawn). */
    void reveal (double delay)          { revealT.jump (0); revealT.set (1.0f, 1.4, delay); }
    void hide()                         { revealT.set (0.0f, 0.6); }
    void setDimmed (bool d)             { dimT.set (d ? 0.3f : 1.0f, 0.4); }

    void setPlayhead (double fraction, bool visible);

    std::function<void (double)> onSeek;
    std::function<void()> onDragOut;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool needsAnimation (double now) const override { return revealT.active (now) || dimT.active (now) || headAlpha.active (now); }

private:
    std::shared_ptr<const LoadedSong> keepAlive;
    const WaveformSummary* wave = nullptr;
    Tween revealT, dimT, headAlpha;
    double head = 0;
    bool dragStarted = false;
};
} // namespace sb::ui
