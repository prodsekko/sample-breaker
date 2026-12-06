#include "TrackRow.h"

namespace sb::ui
{
// ---------------------------------------------------------------------------
void DragHandle::paint (juce::Graphics& g)
{
    const auto& th = Theme::get();
    const auto b = getLocalBounds().toFloat();
    const float a = isMouseOver() ? 1.0f : 0.85f;
    const auto c = b.getCentre().translated (0, -6);

    juce::Path arrow;
    arrow.startNewSubPath (c.x - 7, c.y);
    arrow.lineTo (c.x + 7, c.y);
    arrow.startNewSubPath (c.x + 1, c.y - 6);
    arrow.lineTo (c.x + 7, c.y);
    arrow.lineTo (c.x + 1, c.y + 6);
    g.setColour (th.white.withAlpha (a));
    g.strokePath (arrow, juce::PathStrokeType (1.2f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));

    const auto font = th.sans (9.0f);
    const float w = Theme::spacedWidth ("DRAG", font, 3.0f);
    Theme::drawSpaced (g, "DRAG", font, 3.0f, c.x - w * 0.5f, c.y + 20.0f);
}

// ---------------------------------------------------------------------------
TrackRow::TrackRow()
    : solo ("S", Theme::get().sans (12.0f), 2.0f, TextLink::UnderlineMode::active),
      mute ("M", Theme::get().sans (12.0f), 2.0f, TextLink::UnderlineMode::active)
{
    solo.setDimWhenInactive (true);
    mute.setDimWhenInactive (true);
    nameSwap.jump (0);
    addAndMakeVisible (play);
    addAndMakeVisible (solo);
    addAndMakeVisible (mute);
    addAndMakeVisible (wave);
    addAndMakeVisible (drag);
}

void TrackRow::setNames (const juce::String& primary, const juce::String& alternative)
{
    nameA = primary;
    nameB = alternative;
    repaint();
}

void TrackRow::showAlternativeName (bool alt)
{
    nameSwap.set (alt ? 1.0f : 0.0f, 0.5);
    repaint();
}

bool TrackRow::needsAnimation (double now) const
{
    return nameSwap.active (now) || entrance.active (now) || play.needsAnimation (now)
        || solo.needsAnimation (now) || mute.needsAnimation (now) || wave.needsAnimation (now);
}

void TrackRow::resized()
{
    const auto b = getLocalBounds();
    const float c = compact;
    const float labelH = juce::jmap (c, 28.0f, 19.0f);
    const float gapV   = juce::jmap (c, 12.0f, 3.0f);
    const int   btn    = juce::roundToInt (juce::jmap (c, 44.0f, 30.0f));
    const float gapH   = juce::jmap (c, 10.0f, 4.0f);

    const float groupH = labelH + gapV + (float) btn;
    const float top = ((float) b.getHeight() - groupH) * 0.5f;
    labelArea = { 0.0f, top, 170.0f, labelH };

    const int by = juce::roundToInt (top + labelH + gapV);
    play.setBounds (0, by, btn, btn);
    solo.setBounds (play.getRight() + juce::roundToInt (gapH), by, 30, btn);
    mute.setBounds (solo.getRight() + juce::roundToInt (gapH * 0.4f), by, 30, btn);

    const int dragW = 64;
    drag.setBounds (b.getWidth() - dragW, 0, dragW, b.getHeight());
    const int waveRight = b.getWidth() - dragW - 1 - 22;
    wave.setBounds (170, 9, juce::jmax (10, waveRight - 170), juce::jmax (2, b.getHeight() - 18));
}

void TrackRow::paint (juce::Graphics& g)
{
    const auto& th = Theme::get();
    const double now = nowSeconds();

    // entrance (fade + slide) for the label column only
    const float t = juce::jlimit (0.0f, 1.0f, (float) ((now - entrance.start) / entrance.duration));
    const float e = 1.0f - std::pow (1.0f - t, 3.0f);
    const float slide = (1.0f - e) * -12.0f;

    const float size = juce::jmap (compact, 26.0f, 19.0f);
    const auto font = th.serifItalic (size);
    const float s = nameSwap.value();
    const float baseline = labelArea.getY() + labelArea.getHeight() * 0.86f;

    if (s < 1.0f)
    {
        g.setColour (th.white.withAlpha (e * (1.0f - s)));
        g.setFont (font);
        g.drawSingleLineText (nameA, juce::roundToInt (slide), juce::roundToInt (baseline - 8.0f * s));
    }
    if (s > 0.0f)
    {
        g.setColour (th.white.withAlpha (e * s));
        g.setFont (font);
        g.drawSingleLineText (nameB, juce::roundToInt (slide), juce::roundToInt (baseline + 8.0f * (1.0f - s)));
    }

    play.setAlpha (e); solo.setAlpha (e); mute.setAlpha (e);

    // divider before the drag handle
    g.setColour (th.lineStrong);
    const float h = (float) getHeight();
    g.fillRect (juce::Rectangle<float> ((float) drag.getX() - 1.0f, h * 0.2f, 1.0f, h * 0.6f));
}

// ---------------------------------------------------------------------------
TracksArea::TracksArea()
{
    for (int i = 0; i < 4; ++i)
    {
        addAndMakeVisible (rows[i]);
        heights[i].jump (i == 0 || i == 3 ? 124.0f : 0.0f);
        rowAlpha[i].jump (i == 0 || i == 3 ? 1.0f : 0.0f);
    }
    overlay.jump (0);
}

void TracksArea::setFourStems (bool four, bool animate)
{
    fourStems = four;
    const double dur = animate ? 0.6 : 0.0;
    for (int i = 0; i < 4; ++i)
    {
        const bool shown = four || i == 0 || i == 3;
        const float h = shown ? (four ? 62.0f : 124.0f) : 0.0f;
        if (animate) heights[i].set (h, dur); else heights[i].jump (h);
        if (animate) rowAlpha[i].set (shown ? 1.0f : 0.0f, 0.5, shown ? 0.15 : 0.0);
        else         rowAlpha[i].jump (shown ? 1.0f : 0.0f);
    }
    rows[0].showAlternativeName (four);
    resized();
}

void TracksArea::setProcessing (bool p, const juce::String& shortStatus)
{
    if (p != processing)
    {
        processing = p;
        overlay.set (p ? 1.0f : 0.0f, 0.5);
    }
    if (spinnerText != shortStatus)
    {
        spinnerText = shortStatus;
        repaint();
    }
}

bool TracksArea::needsAnimation (double now) const
{
    if (processing || overlay.active (now))
        return true;
    for (int i = 0; i < 4; ++i)
        if (heights[i].active (now) || rowAlpha[i].active (now) || rows[i].needsAnimation (now))
            return true;
    return false;
}

void TracksArea::tick (double now)
{
    bool layout = false;
    for (auto& h : heights)
        layout = layout || h.active (now);
    if (layout)
        resized();
}

void TracksArea::resized()
{
    const double now = nowSeconds();
    float y = 0;
    float compactness = 0;
    for (int i = 0; i < 4; ++i)
    {
        const float h = heights[i].value (now);
        rows[i].setBounds (0, juce::roundToInt (y), getWidth(), juce::jmax (0, juce::roundToInt (h)));
        rows[i].setAlpha (rowAlpha[i].value (now));
        rows[i].setVisible (h > 0.5f);
        y += h;
        if (i == 0)
            compactness = juce::jlimit (0.0f, 1.0f, (124.0f - h) / 62.0f);
    }
    for (auto& r : rows)
        r.setCompactness (compactness);
}

void TracksArea::paint (juce::Graphics& g)
{
    const auto& th = Theme::get();
    const double now = nowSeconds();
    g.setColour (th.line);
    g.fillRect (0, 0, getWidth(), 1);

    float y = 0;
    for (int i = 0; i < 4; ++i)
    {
        const float h = heights[i].value (now);
        y += h;
        const float a = rowAlpha[i].value (now);
        if (h > 0.5f && a > 0.01f)
        {
            g.setColour (th.white.withAlpha (0.2f * a));
            g.fillRect (juce::Rectangle<float> (0, y - 1.0f, (float) getWidth(), 1.0f));
        }
    }
}

void TracksArea::paintOverChildren (juce::Graphics& g)
{
    const auto& th = Theme::get();
    const float o = overlay.value();
    const auto centre = getLocalBounds().toFloat().getCentre();

    if (o > 0.001f)
    {
        juce::Graphics::ScopedSaveState s (g);
        g.setOpacity (o);
        const float scale = 0.96f + 0.04f * o;
        g.addTransform (juce::AffineTransform::scale (scale, scale, centre.x, centre.y));
        drawSpinner (g, centre.translated (0, -14), 20.0f, nowSeconds());
        g.setColour (th.white.withAlpha (o));
        g.setFont (th.serifItalic (18.0f));
        g.drawText (spinnerText, juce::Rectangle<float> (0, centre.y + 14, (float) getWidth(), 24), juce::Justification::centred);
    }
    else if (emptyHint)
    {
        g.setColour (th.white.withAlpha (0.55f));
        g.setFont (th.serifItalic (20.0f));
        g.drawText (juce::String::fromUTF8 ("Suelta una canción aquí para empezar"),
                    getLocalBounds().withTrimmedLeft (170), juce::Justification::centred);
    }
}
} // namespace sb::ui
