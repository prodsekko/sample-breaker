#pragma once

#include "Theme.h"
#include <functional>

namespace sb::ui
{
/** Base for components that animate: the editor repaints them while needsAnimation() is true. */
struct Animated
{
    virtual ~Animated() = default;
    virtual bool needsAnimation (double now) const = 0;
};

/** Entrance animation: fade in + slide from the left, starting at a given time. */
struct Reveal
{
    double start = 0;
    double duration = 0.9;
    float distance = 12.0f;

    void apply (juce::Component& c, double now) const
    {
        const float t = juce::jlimit (0.0f, 1.0f, (float) ((now - start) / duration));
        const float e = 1.0f - std::pow (1.0f - t, 3.0f);
        c.setAlpha (e);
        c.setTransform (juce::AffineTransform::translation ((1.0f - e) * -distance, 0));
    }
    bool active (double now) const { return now < start + duration; }
};

/** Plain text button in the minimal style, with an optional underline that slides in. */
class TextLink : public juce::Component, public Animated
{
public:
    enum class UnderlineMode { none, active, hover, always };

    TextLink (juce::String text, juce::Font font, float letterSpacing = 0.0f, UnderlineMode mode = UnderlineMode::none);

    void setText (const juce::String& t)       { text = t; repaint(); }
    void setActive (bool a);
    bool isActive() const noexcept             { return activeState; }
    void setDimWhenInactive (bool d)           { dimWhenInactive = d; repaint(); }
    void setJustification (juce::Justification j) { justification = j; repaint(); }
    void setFont (juce::Font f)                { font = f; repaint(); }
    float idealWidth() const;

    std::function<void()> onClick;

    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool needsAnimation (double now) const override { return underline.active (now) || colour.active (now); }

private:
    juce::String text;
    juce::Font font;
    float spacing;
    UnderlineMode mode;
    bool activeState = false, hovering = false, dimWhenInactive = false;
    juce::Justification justification = juce::Justification::centred;
    Tween underline, colour;
};

/** Two (or more) options with one underline that slides between them. */
class SegmentedOption : public juce::Component, public Animated
{
public:
    SegmentedOption (juce::StringArray options, float gap = 18.0f);

    void setSelected (int index, bool animate = true);
    int getSelected() const noexcept { return selected; }
    void setEnabledOptions (bool e)  { enabledState = e; setAlpha (e ? 1.0f : 0.45f); }
    std::function<void (int)> onChange;

    void resized() override;
    void paint (juce::Graphics&) override;
    bool needsAnimation (double now) const override;
    int idealWidth() const;

private:
    juce::OwnedArray<TextLink> links;
    float gap;
    int selected = 0;
    bool enabledState = true;
    Tween lineX, lineW;
};

/** Thin outlined circle with a play/pause icon that morphs. */
class PlayButton : public juce::Component, public Animated
{
public:
    PlayButton();
    void setPlaying (bool p);
    std::function<void()> onClick;

    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override  { repaint(); }
    void mouseExit (const juce::MouseEvent&) override   { repaint(); }
    bool needsAnimation (double now) const override { return morph.active (now); }

private:
    bool playing = false;
    Tween morph;   // 0 = play, 1 = pause
};

/** History item: song title (italic serif) + "130 BPM · Gm", underline on hover. */
class HistoryItem : public juce::Component, public Animated
{
public:
    HistoryItem();
    void setContent (const juce::String& title, const juce::String& meta);
    std::function<void()> onClick;

    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool needsAnimation (double now) const override { return underline.active (now) || bg.active (now); }

private:
    juce::String title, meta;
    Tween underline, bg;
};

/** Thin rotating ring used while processing. */
void drawSpinner (juce::Graphics& g, juce::Point<float> centre, float radius, double now);
} // namespace sb::ui
