#include "Theme.h"
#include "SBAssets.h"

namespace sb::ui
{
static juce::Typeface::Ptr loadTypeface (const char* data, int size)
{
    return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
}

static Theme* currentTheme = nullptr;

Theme::Theme()
{
    currentTheme = this;
    tfSerifLight       = loadTypeface (SBAssets::CormorantGaramondLight_ttf, SBAssets::CormorantGaramondLight_ttfSize);
    tfSerif            = loadTypeface (SBAssets::CormorantGaramondRegular_ttf, SBAssets::CormorantGaramondRegular_ttfSize);
    tfSerifItalic      = loadTypeface (SBAssets::CormorantGaramondItalic_ttf, SBAssets::CormorantGaramondItalic_ttfSize);
    tfSerifLightItalic = loadTypeface (SBAssets::CormorantGaramondLightItalic_ttf, SBAssets::CormorantGaramondLightItalic_ttfSize);
    tfSans             = loadTypeface (SBAssets::JostRegular_ttf, SBAssets::JostRegular_ttfSize);
    tfSansLight        = loadTypeface (SBAssets::JostLight_ttf, SBAssets::JostLight_ttfSize);
    painting = juce::ImageCache::getFromMemory (SBAssets::background_jpg, SBAssets::background_jpgSize);
}

Theme::~Theme()
{
    if (currentTheme == this)
        currentTheme = nullptr;
}

const Theme& Theme::get()
{
    jassert (currentTheme != nullptr);   // hold a SharedResourcePointer<Theme> first
    return *currentTheme;
}

static juce::Font makeFont (const juce::Typeface::Ptr& tf, float size)
{
    return juce::Font (juce::FontOptions (tf).withPointHeight (size));
}

juce::Font Theme::serifLight (float s) const       { return makeFont (tfSerifLight, s); }
juce::Font Theme::serif (float s) const            { return makeFont (tfSerif, s); }
juce::Font Theme::serifItalic (float s) const      { return makeFont (tfSerifItalic, s); }
juce::Font Theme::serifLightItalic (float s) const { return makeFont (tfSerifLightItalic, s); }
juce::Font Theme::sans (float s) const             { return makeFont (tfSans, s); }
juce::Font Theme::sansLight (float s) const        { return makeFont (tfSansLight, s); }

float Theme::spacedWidth (const juce::String& text, const juce::Font& font, float spacing)
{
    float w = 0;
    for (auto c : text)
        w += juce::GlyphArrangement::getStringWidth (font, juce::String::charToString (c)) + spacing;
    return text.isEmpty() ? 0 : w - spacing;
}

float Theme::drawSpaced (juce::Graphics& g, const juce::String& text, juce::Font font, float spacing,
                         float x, float baselineY)
{
    const float x0 = x;
    g.setFont (font);
    for (auto c : text)
    {
        const auto s = juce::String::charToString (c);
        juce::GlyphArrangement ga;
        ga.addLineOfText (font, s, x, baselineY);
        ga.draw (g);
        x += juce::GlyphArrangement::getStringWidth (font, s) + spacing;
    }
    return x - x0 - spacing;
}

juce::Image Theme::backgroundFor (juce::Rectangle<int> size, float scale) const
{
    if (cachedBackground.isValid() && cachedSize == size && std::abs (cachedScale - scale) < 0.01f)
        return cachedBackground;

    const int w = juce::roundToInt ((float) size.getWidth() * scale);
    const int h = juce::roundToInt ((float) size.getHeight() * scale);
    juce::Image img (juce::Image::RGB, juce::jmax (1, w), juce::jmax (1, h), false);
    juce::Graphics g (img);

    if (painting.isValid())
    {
        // object-fit: cover, centred
        const float sx = (float) w / (float) painting.getWidth();
        const float sy = (float) h / (float) painting.getHeight();
        const float s = juce::jmax (sx, sy);
        const float dw = (float) painting.getWidth() * s, dh = (float) painting.getHeight() * s;
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (painting, juce::Rectangle<float> (((float) w - dw) * 0.5f, ((float) h - dh) * 0.5f, dw, dh));
    }
    else
    {
        g.fillAll (juce::Colour (0xff1d6f7a));
    }

    // Navy veil: rgba(10,22,40,.62) -> .48 (45%) -> .70
    juce::ColourGradient veil (navy.withAlpha (0.62f), 0, 0, navy.withAlpha (0.70f), 0, (float) h, false);
    veil.addColour (0.45, navy.withAlpha (0.48f));
    g.setGradientFill (veil);
    g.fillAll();

    cachedBackground = img;
    cachedSize = size;
    cachedScale = scale;
    return img;
}

// ---------------------------------------------------------------------------
static float cubicBezier (float t, float x1, float y1, float x2, float y2)
{
    // Solve x(u) = t for u with Newton iterations, then return y(u).
    auto bez = [] (float u, float a, float b) { const float v = 1 - u; return 3 * v * v * u * a + 3 * v * u * u * b + u * u * u; };
    auto dbez = [] (float u, float a, float b) { const float v = 1 - u; return 3 * v * v * a + 6 * v * u * (b - a) + 3 * u * u * (1 - b); };
    float u = t;
    for (int i = 0; i < 6; ++i)
    {
        const float d = dbez (u, x1, x2);
        if (std::abs (d) < 1e-5f) break;
        u -= (bez (u, x1, x2) - t) / d;
        u = juce::jlimit (0.0f, 1.0f, u);
    }
    return bez (u, y1, y2);
}

float easeInOut (float t)   { return cubicBezier (juce::jlimit (0.0f, 1.0f, t), 0.65f, 0.0f, 0.35f, 1.0f); }
float easeOutSoft (float t) { return cubicBezier (juce::jlimit (0.0f, 1.0f, t), 0.2f, 0.7f, 0.2f, 1.0f); }
} // namespace sb::ui
