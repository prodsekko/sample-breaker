#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace sb::ui
{
/** Colours, fonts and the painted background of the minimal design.

    Lifetime: owned through juce::SharedResourcePointer<Theme> by each editor, so it is
    destroyed when the last editor closes - never during DLL unload, where releasing
    fonts (DirectWrite) under the loader lock can freeze the host. */
struct Theme
{
    Theme();
    ~Theme();
    static const Theme& get();   // only valid while an editor exists

    // Colours
    juce::Colour white   { 0xffffffff };
    juce::Colour navy    { 0xff0a1628 };
    juce::Colour dim     { juce::Colours::white.withAlpha (0.55f) };
    juce::Colour line    { juce::Colours::white.withAlpha (0.20f) };
    juce::Colour lineStrong { juce::Colours::white.withAlpha (0.35f) };

    // Fonts (sizes are CSS-like pixel sizes)
    juce::Font serifLight (float size) const;      // Cormorant Garamond Light
    juce::Font serif (float size) const;           // Cormorant Garamond Regular
    juce::Font serifItalic (float size) const;     // Cormorant Garamond Italic
    juce::Font serifLightItalic (float size) const;
    juce::Font sans (float size) const;            // Jost Regular
    juce::Font sansLight (float size) const;       // Jost Light

    /** Draws text with CSS-style letter spacing (in px). Returns the width used. */
    static float drawSpaced (juce::Graphics& g, const juce::String& text, juce::Font font, float spacing,
                             float x, float baselineY);
    static float spacedWidth (const juce::String& text, const juce::Font& font, float spacing);

    /** The boats painting cropped to cover `size`, with the navy veil already applied. */
    juce::Image backgroundFor (juce::Rectangle<int> size, float scale) const;

private:
    juce::Typeface::Ptr tfSerifLight, tfSerif, tfSerifItalic, tfSerifLightItalic, tfSans, tfSansLight;
    juce::Image painting;
    mutable juce::Image cachedBackground;
    mutable juce::Rectangle<int> cachedSize;
    mutable float cachedScale = 0;
};

// ---------------------------------------------------------------------------
// Animation helpers
// ---------------------------------------------------------------------------
inline double nowSeconds() { return juce::Time::getMillisecondCounterHiRes() * 0.001; }

/** CSS cubic-bezier(.65,0,.35,1) style ease (smooth in/out). */
float easeInOut (float t);
/** cubic-bezier(.2,.7,.2,1) - fast start, gentle landing. */
float easeOutSoft (float t);

/** A value animated from one target to another over time. */
struct Tween
{
    float from = 0, to = 0;
    double start = 0, duration = 0.5;
    float (*ease) (float) = easeInOut;

    void set (float target, double dur = 0.5, double delay = 0.0)
    {
        const double t = nowSeconds();
        from = value (t);
        to = target;
        start = t + delay;
        duration = dur;
    }
    void jump (float v) { from = to = v; start = 0; }
    float value (double t) const
    {
        if (duration <= 0 || t >= start + duration) return to;
        if (t <= start) return from;
        return from + (to - from) * ease ((float) ((t - start) / duration));
    }
    float value() const { return value (nowSeconds()); }
    bool active (double t) const { return t < start + duration && from != to; }
};
} // namespace sb::ui
