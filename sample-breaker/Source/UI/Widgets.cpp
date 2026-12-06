#include "Widgets.h"

namespace sb::ui
{
// ---------------------------------------------------------------------------
// TextLink
// ---------------------------------------------------------------------------
TextLink::TextLink (juce::String t, juce::Font f, float letterSpacing, UnderlineMode m)
    : text (std::move (t)), font (f), spacing (letterSpacing), mode (m)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    underline.jump (mode == UnderlineMode::always ? 0.35f : 0.0f);
    colour.jump (1.0f);
}

float TextLink::idealWidth() const
{
    return Theme::spacedWidth (text, font, spacing);
}

void TextLink::setActive (bool a)
{
    if (a == activeState)
        return;
    activeState = a;
    if (mode == UnderlineMode::active)
        underline.set (a ? 1.0f : 0.0f, 0.45);
    colour.set (a || ! dimWhenInactive ? 1.0f : 0.0f, 0.45);
    repaint();
}

void TextLink::paint (juce::Graphics& g)
{
    const auto& th = Theme::get();
    const float c = colour.value();
    const float alpha = dimWhenInactive ? 0.5f + 0.5f * c : 1.0f;
    g.setColour (th.white.withAlpha (alpha * (isEnabled() ? 1.0f : 0.5f)));

    const float w = idealWidth();
    const auto b = getLocalBounds().toFloat();
    float x = b.getX();
    if (justification.testFlags (juce::Justification::horizontallyCentred)) x = b.getCentreX() - w * 0.5f;
    else if (justification.testFlags (juce::Justification::right))          x = b.getRight() - w;

    const float baseline = b.getCentreY() + font.getAscent() * 0.36f;
    Theme::drawSpaced (g, text, font, spacing, x, baseline);

    const float u = underline.value();
    if (u > 0.001f)
    {
        g.setColour (th.white.withAlpha (alpha));
        g.fillRect (juce::Rectangle<float> (x, b.getBottom() - 1.5f, w * u, 1.0f));
    }
}

void TextLink::mouseEnter (const juce::MouseEvent&)
{
    hovering = true;
    if (mode == UnderlineMode::hover || mode == UnderlineMode::always)
        underline.set (1.0f, 0.45);
    repaint();
}

void TextLink::mouseExit (const juce::MouseEvent&)
{
    hovering = false;
    if (mode == UnderlineMode::hover)  underline.set (0.0f, 0.45);
    if (mode == UnderlineMode::always) underline.set (0.35f, 0.45);
    repaint();
}

void TextLink::mouseUp (const juce::MouseEvent& e)
{
    if (isEnabled() && e.mouseWasClicked() && getLocalBounds().contains (e.getPosition()) && onClick)
        onClick();
}

// ---------------------------------------------------------------------------
// SegmentedOption
// ---------------------------------------------------------------------------
SegmentedOption::SegmentedOption (juce::StringArray options, float g) : gap (g)
{
    const auto& th = Theme::get();
    for (int i = 0; i < options.size(); ++i)
    {
        auto* l = links.add (new TextLink (options[i], th.sans (11.0f), 3.0f));
        l->setDimWhenInactive (true);
        l->setActive (i == 0);
        l->onClick = [this, i]
        {
            if (! enabledState || i == selected) return;
            setSelected (i);
            if (onChange) onChange (i);
        };
        addAndMakeVisible (l);
    }
}

int SegmentedOption::idealWidth() const
{
    float w = 0;
    for (auto* l : links) w += l->idealWidth();
    return juce::roundToInt (w + gap * (float) (links.size() - 1)) + 2;
}

void SegmentedOption::resized()
{
    float x = (float) getWidth() - (float) idealWidth() + 1;  // right aligned
    for (auto* l : links)
    {
        const int w = juce::roundToInt (l->idealWidth());
        l->setBounds (juce::roundToInt (x), 0, w, getHeight());
        x += (float) w + gap;
    }
    setSelected (selected, false);
}

void SegmentedOption::setSelected (int index, bool animate)
{
    selected = juce::jlimit (0, links.size() - 1, index);
    for (int i = 0; i < links.size(); ++i)
        links[i]->setActive (i == selected);

    if (auto* l = links[selected])
    {
        const float x = (float) l->getX(), w = (float) l->getWidth();
        if (animate) { lineX.set (x, 0.5); lineW.set (w, 0.5); }
        else         { lineX.jump (x); lineW.jump (w); }
    }
    repaint();
}

bool SegmentedOption::needsAnimation (double now) const
{
    if (lineX.active (now) || lineW.active (now)) return true;
    for (auto* l : links) if (l->needsAnimation (now)) return true;
    return false;
}

void SegmentedOption::paint (juce::Graphics& g)
{
    g.setColour (Theme::get().white);
    g.fillRect (juce::Rectangle<float> (lineX.value(), (float) getHeight() - 1.0f, lineW.value(), 1.0f));
}

// ---------------------------------------------------------------------------
// PlayButton
// ---------------------------------------------------------------------------
PlayButton::PlayButton()
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    morph.jump (0.0f);
}

void PlayButton::setPlaying (bool p)
{
    if (p == playing) return;
    playing = p;
    morph.set (p ? 1.0f : 0.0f, 0.3);
    repaint();
}

void PlayButton::paint (juce::Graphics& g)
{
    const auto& th = Theme::get();
    auto b = getLocalBounds().toFloat().reduced (0.5f);
    const float d = juce::jmin (b.getWidth(), b.getHeight());
    auto circle = juce::Rectangle<float> (d, d).withCentre (b.getCentre());
    const float m = morph.value();

    if (m > 0.0f)
    {
        g.setColour (th.white.withAlpha (0.14f * m));
        g.fillEllipse (circle);
    }
    g.setColour (th.white.withAlpha (isMouseOver() ? 1.0f : 0.8f));
    g.drawEllipse (circle, 1.0f);

    const auto c = circle.getCentre();
    const float s = d * 0.27f;

    // play triangle (fades/shrinks out)
    if (m < 1.0f)
    {
        const float k = 1.0f - 0.6f * m;
        juce::Path tri;
        tri.addTriangle (c.x - s * 0.45f * k, c.y - s * 0.55f * k, c.x - s * 0.45f * k, c.y + s * 0.55f * k, c.x + s * 0.6f * k, c.y);
        g.setColour (th.white.withAlpha (1.0f - m));
        g.fillPath (tri);
    }
    // pause bars (grow in)
    if (m > 0.0f)
    {
        const float k = 0.4f + 0.6f * m;
        g.setColour (th.white.withAlpha (m));
        const float bw = s * 0.28f * k, bh = s * 1.1f * k;
        g.fillRect (juce::Rectangle<float> (c.x - s * 0.36f * k - bw * 0.5f, c.y - bh * 0.5f, bw, bh));
        g.fillRect (juce::Rectangle<float> (c.x + s * 0.36f * k - bw * 0.5f, c.y - bh * 0.5f, bw, bh));
    }
}

void PlayButton::mouseUp (const juce::MouseEvent& e)
{
    if (e.mouseWasClicked() && onClick)
        onClick();
}

// ---------------------------------------------------------------------------
// HistoryItem
// ---------------------------------------------------------------------------
HistoryItem::HistoryItem()
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    underline.jump (0);
    bg.jump (0);
}

void HistoryItem::setContent (const juce::String& t, const juce::String& m)
{
    title = t;
    meta = m;
    repaint();
}

void HistoryItem::paint (juce::Graphics& g)
{
    const auto& th = Theme::get();
    auto b = getLocalBounds().toFloat();

    if (bg.value() > 0)
    {
        g.setColour (th.white.withAlpha (0.06f * bg.value()));
        g.fillRect (b);
    }
    g.setColour (th.white.withAlpha (0.25f));
    g.fillRect (juce::Rectangle<float> (0, 4, 1, b.getHeight() - 8));

    auto text = b.reduced (14, 4);
    g.setColour (th.white);
    g.setFont (th.serifItalic (16.0f));
    g.drawText (title, text.removeFromTop (20), juce::Justification::centredLeft, true);
    g.setColour (th.white.withAlpha (0.65f));
    Theme::drawSpaced (g, meta, th.sans (10.0f), 2.0f, text.getX(), text.getY() + 12.0f);

    const float u = underline.value();
    if (u > 0.001f)
    {
        g.setColour (th.white.withAlpha (0.7f));
        g.fillRect (juce::Rectangle<float> (14, b.getBottom() - 1, (b.getWidth() - 28) * u, 1));
    }
}

void HistoryItem::mouseEnter (const juce::MouseEvent&) { underline.set (1, 0.45); bg.set (1, 0.3); repaint(); }
void HistoryItem::mouseExit (const juce::MouseEvent&)  { underline.set (0, 0.45); bg.set (0, 0.3); repaint(); }
void HistoryItem::mouseUp (const juce::MouseEvent& e)
{
    if (e.mouseWasClicked() && onClick)
        onClick();
}

// ---------------------------------------------------------------------------
void drawSpinner (juce::Graphics& g, juce::Point<float> centre, float radius, double now)
{
    const auto& th = Theme::get();
    g.setColour (th.white.withAlpha (0.15f));
    g.drawEllipse (juce::Rectangle<float> (radius * 2, radius * 2).withCentre (centre), 1.0f);

    const float angle = (float) std::fmod (now / 1.1, 1.0) * juce::MathConstants<float>::twoPi;
    juce::Path arc;
    arc.addCentredArc (centre.x, centre.y, radius, radius, 0, angle, angle + 2.3f, true);
    g.setColour (th.white);
    g.strokePath (arc, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
} // namespace sb::ui
