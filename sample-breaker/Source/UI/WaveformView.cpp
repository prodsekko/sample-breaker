#include "WaveformView.h"

namespace sb::ui
{
WaveformView::WaveformView()
{
    revealT.jump (0);
    dimT.jump (1);
    headAlpha.jump (0);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void WaveformView::setWave (std::shared_ptr<const LoadedSong> songRef, const WaveformSummary* summary)
{
    keepAlive = std::move (songRef);
    wave = summary;
    repaint();
}

void WaveformView::clearWave()
{
    keepAlive.reset();
    wave = nullptr;
    revealT.jump (0);
    repaint();
}

void WaveformView::setPlayhead (double fraction, bool visible)
{
    const bool wasVisible = headAlpha.to > 0.5f;
    if (visible != wasVisible)
        headAlpha.set (visible ? 1.0f : 0.0f, 0.3);
    if (std::abs (fraction - head) > 1.0e-5 || visible != wasVisible)
    {
        head = fraction;
        repaint();
    }
}

void WaveformView::paint (juce::Graphics& g)
{
    const auto& th = Theme::get();
    const auto b = getLocalBounds().toFloat();
    const float w = b.getWidth(), h = b.getHeight();
    const float mid = h * 0.5f;

    // faint grid (12 divisions, matching the ruler's major ticks)
    g.setColour (th.white.withAlpha (0.08f));
    for (int i = 0; i <= 12; ++i)
        g.fillRect (juce::Rectangle<float> (juce::jmin (w - 1.0f, w * (float) i / 12.0f), 0, 1, h));

    const float rev = revealT.value();
    if (wave == nullptr || wave->peak.empty() || rev <= 0.001f)
    {
        g.setColour (th.white.withAlpha (0.18f));
        g.fillRect (juce::Rectangle<float> (0, mid, w, 1));
        return;
    }

    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (juce::Rectangle<float> (0, 0, w * rev, h).toNearestIntEdges());

    const float dim = dimT.value();
    const int cols = (int) wave->peak.size();
    const int px = juce::jmax (2, (int) w);
    const float amp = (mid - 1.0f) * 0.92f;

    juce::Path peakPath, rmsPath;
    std::vector<float> pk ((size_t) px), rm ((size_t) px);
    for (int x = 0; x < px; ++x)
    {
        const int a = x * cols / px;
        const int e = juce::jmax (a + 1, (x + 1) * cols / px);
        float p = 0, r = 0;
        for (int i = a; i < e && i < cols; ++i)
        {
            p = juce::jmax (p, wave->peak[(size_t) i]);
            r += wave->rms[(size_t) i];
        }
        pk[(size_t) x] = p;
        rm[(size_t) x] = juce::jmin (p, r / (float) (e - a));
    }

    auto build = [&] (juce::Path& path, const std::vector<float>& v)
    {
        path.startNewSubPath (0, mid);
        for (int x = 0; x < px; ++x)
            path.lineTo ((float) x, mid - v[(size_t) x] * amp);
        for (int x = px - 1; x >= 0; --x)
            path.lineTo ((float) x, mid + v[(size_t) x] * amp);
        path.closeSubPath();
    };
    build (peakPath, pk);
    build (rmsPath, rm);

    g.setColour (th.white.withAlpha (0.38f * dim));
    g.fillPath (peakPath);
    g.setColour (th.white.withAlpha (0.95f * dim));
    g.fillPath (rmsPath);

    g.setColour (th.navy.withAlpha (0.55f));
    g.fillRect (juce::Rectangle<float> (0, mid - 0.5f, w, 1));

    // played region + playhead
    const float ha = headAlpha.value();
    if (ha > 0.001f)
    {
        const float hx = (float) head * w;
        g.setColour (th.white.withAlpha (0.07f * ha));
        g.fillRect (juce::Rectangle<float> (0, 0, hx, h));
        for (int i = 4; i >= 1; --i)
        {
            g.setColour (th.white.withAlpha (0.06f * ha));
            g.fillRect (juce::Rectangle<float> (hx - (float) i, 0, (float) (2 * i) + 1.0f, h));
        }
        g.setColour (th.white.withAlpha (ha));
        g.fillRect (juce::Rectangle<float> (hx, 0, 1.2f, h));
    }
}

void WaveformView::mouseDown (const juce::MouseEvent&)
{
    dragStarted = false;
}

void WaveformView::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragStarted && e.getDistanceFromDragStart() > 8 && wave != nullptr)
    {
        dragStarted = true;
        if (onDragOut)
            onDragOut();
    }
}

void WaveformView::mouseUp (const juce::MouseEvent& e)
{
    if (! dragStarted && e.mouseWasClicked() && wave != nullptr && onSeek)
        onSeek (juce::jlimit (0.0, 1.0, (double) e.position.x / juce::jmax (1, getWidth())));
}
} // namespace sb::ui
