#include "PluginEditor.h"
#include "Engine/AudioIO.h"

using namespace sb::ui;

namespace
{
    const juce::String ellipsis = juce::String::fromUTF8 ("…");
    const juce::String middot   = juce::String::fromUTF8 (" · ");

    constexpr int padL = 44, padR = 44;
    constexpr int contentRight = MainView::width - padR;   // 956
    constexpr int labelCol = 170;
    constexpr int waveLeft = padL + labelCol;                         // 214
    constexpr int waveRight = contentRight - 64 - 1 - 22;             // 869

    juce::String formatTime (double seconds)
    {
        const int s = juce::roundToInt (seconds);
        return juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2);
    }
}

MainView::MainView (SampleBreakerProcessor& p)
    : proc (p),
      halfLink   (juce::String::fromUTF8 ("½"), Theme::get().sans (12.0f), 1.0f),
      doubleLink (juce::String::fromUTF8 ("×2"), Theme::get().sans (12.0f), 1.0f),
      openLink   ("ABRIR", Theme::get().sans (11.0f), 3.0f, TextLink::UnderlineMode::always),
      reprocessLink ("REPROCESAR", Theme::get().sans (10.0f), 3.0f, TextLink::UnderlineMode::always)
{
    setOpaque (true);
    setSize (width, height);

    openTime = nowSeconds();
    bpmFade.jump (1.0f);
    progressShown.jump (0);

    // Options
    qualityOption.setSelected (proc.settings.quality == sb::Quality::high ? 1 : 0, false);
    stemsOption.setSelected (proc.settings.numStems == 4 ? 1 : 0, false);
    qualityOption.onChange = [this] (int i)
    {
        proc.settings.quality = i == 1 ? sb::Quality::high : sb::Quality::fast;
        updateReprocessHint();
    };
    stemsOption.onChange = [this] (int i)
    {
        proc.settings.numStems = i == 1 ? 4 : 2;
        tracks.setFourStems (i == 1);
        showSongInRows (true, 0.3);
        updateReprocessHint();
    };
    addAndMakeVisible (qualityOption);
    addAndMakeVisible (stemsOption);

    // BPM
    halfLink.onClick = [this] { proc.multiplyBpm (0.5); onSongInstalled(); };
    doubleLink.onClick = [this] { proc.multiplyBpm (2.0); onSongInstalled(); };
    addAndMakeVisible (halfLink);
    addAndMakeVisible (doubleLink);

    // Tracks
    tracks.rows[0].setNames ("Instrumental", juce::String::fromUTF8 ("Batería"));
    tracks.rows[1].setNames ("Bajo", "Bajo");
    tracks.rows[2].setNames ("Otros", "Otros");
    tracks.rows[3].setNames ("Voz", "Voz");
    tracks.setFourStems (proc.settings.numStems == 4, false);

    for (int r = 0; r < 4; ++r)
    {
        auto& row = tracks.rows[r];
        row.entrance.start = openTime + 1.4 + r * 0.12;
        row.entrance.duration = 0.8;

        row.play.onClick = [this, r]
        {
            const bool nowPlaying = ! (proc.isPlaying() && playRow == r);
            playRow = nowPlaying ? r : -1;
            proc.setPlaying (nowPlaying);
        };
        row.solo.onClick = [this, r]
        {
            const int idx = stemIndexForRow (r);
            if (idx < 0) return;
            proc.setSolo (proc.getSolo() == idx ? -1 : idx);
            updateDimming();
        };
        row.mute.onClick = [this, r]
        {
            const int idx = stemIndexForRow (r);
            if (idx < 0) return;
            proc.setMuted (idx, ! proc.isMuted (idx));
            updateDimming();
        };
        row.wave.onSeek = [this] (double f) { proc.seekToFraction (f); };
        row.wave.onDragOut = [this, r] { dragStemOut (r); };
        row.drag.onDragOut = [this, r] { dragStemOut (r); };
    }
    addAndMakeVisible (tracks);

    // Bottom row
    openLink.onClick = [this] { openFileChooser(); };
    addAndMakeVisible (openLink);
    for (int i = 0; i < 3; ++i)
    {
        historyItems[i].onClick = [this, i]
        {
            if (i >= (int) historyShown.size()) return;
            const auto& e = historyShown[(size_t) i];
            if (! e.stemsExist())
            {
                statusText = juce::String::fromUTF8 ("Las pistas de \"") + e.title + juce::String::fromUTF8 ("\" ya no están en la carpeta.");
                repaint (statusArea());
                return;
            }
            hideWaves();
            proc.loadFromHistory (e);
        };
        addChildComponent (historyItems[i]);
    }

    reprocessLink.onClick = [this] { hideWaves(); proc.reprocessCurrent(); };
    addChildComponent (reprocessLink);

    updateHistoryItems();

    // Song already loaded (editor re-opened)?
    if (proc.getSong() != nullptr)
        onSongInstalled();
    else
        statusText = juce::String::fromUTF8 ("Suelta una canción o pulsa ABRIR");

    resized();
    startTimerHz (60);
}

MainView::~MainView()
{
    stopTimer();
}

// ---------------------------------------------------------------------------
// Layout
// ---------------------------------------------------------------------------
void MainView::resized()
{
    const int optW = juce::jmax (qualityOption.idealWidth(), stemsOption.idealWidth());
    qualityOption.setBounds (contentRight - optW, 102, optW, 22);
    stemsOption.setBounds (contentRight - optW, 134, optW, 22);

    tracks.setBounds (padL, 202, contentRight - padL, 251);

    openLink.setBounds (padL + 330 - 50, 476, 50, 32);

    const int histX = 431 + 100;
    const int histW = (contentRight - histX) / 3;
    for (int i = 0; i < 3; ++i)
        historyItems[i].setBounds (histX + i * histW, 470, histW, 44);

    reprocessLink.setBounds (contentRight - 160, 536, 104, 22);
    layoutBpmLinks();
}

// ---------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------
float MainView::revealAlpha (double now, double start, double dur) const
{
    const float t = juce::jlimit (0.0f, 1.0f, (float) ((now - (openTime + start)) / dur));
    return 1.0f - std::pow (1.0f - t, 3.0f);
}

void MainView::paint (juce::Graphics& g)
{
    const auto& th = Theme::get();
    const double now = nowSeconds();
    const float scale = (float) g.getInternalContext().getPhysicalPixelScaleFactor();
    g.drawImage (th.backgroundFor (getLocalBounds(), juce::jmax (1.0f, scale)), getLocalBounds().toFloat());

    paintHeader (g, now);
    paintBpm (g, now);
    paintRuler (g, now);
    paintBottom (g, now);
    paintStatus (g, now);
}

void MainView::paintHeader (juce::Graphics& g, double now)
{
    const auto& th = Theme::get();
    const auto font = th.serifLight (40.0f);
    const float baseline = 28.0f + font.getAscent() * 0.86f;

    // Title: letters rise and sharpen one after another.
    const juce::String title ("SAMPLE BREAKER");
    float x = (float) padL;
    for (int i = 0; i < title.length(); ++i)
    {
        const auto ch = juce::String::charToString (title[i]);
        const double start = openTime + 0.05 + i * 0.06;
        const float t = juce::jlimit (0.0f, 1.0f, (float) ((now - start) / 0.9));
        const float e = easeOutSoft (t);
        const float w = ch == " " ? 18.0f : juce::GlyphArrangement::getStringWidth (font, ch);

        if (ch != " " && e > 0.0f)
        {
            // soft "blur": a couple of offset ghost copies that fade as the letter lands
            const float yOff = (1.0f - e) * 14.0f;
            if (e < 1.0f)
            {
                g.setColour (th.white.withAlpha (0.18f * e * (1.0f - e)));
                g.setFont (font);
                g.drawSingleLineText (ch, juce::roundToInt (x - 1.5f), juce::roundToInt (baseline + yOff));
                g.drawSingleLineText (ch, juce::roundToInt (x + 1.5f), juce::roundToInt (baseline + yOff));
            }
            g.setColour (th.white.withAlpha (e));
            g.setFont (font);
            g.drawSingleLineText (ch, juce::roundToInt (x), juce::roundToInt (baseline + yOff));
        }
        x += w + (ch == " " ? 0.0f : 10.0f);
    }

    // SEKKO'S LAB, breathing gently.
    {
        const auto f = th.sans (11.0f);
        const juce::String lab ("SEKKO'S LAB");
        const float w = Theme::spacedWidth (lab, f, 5.0f);
        float a = 0.85f;
        if (now > openTime + 2.0)
            a = 0.70f + 0.15f * (float) std::cos ((now - openTime - 2.0) / 5.0 * juce::MathConstants<double>::twoPi);
        g.setColour (th.white.withAlpha (a * revealAlpha (now, 0.2, 1.0)));
        Theme::drawSpaced (g, lab, f, 5.0f, (float) contentRight - w, baseline);
    }

    // Hairline drawn from the left.
    {
        const float t = juce::jlimit (0.0f, 1.0f, (float) ((now - (openTime + 0.3)) / 1.2));
        g.setColour (th.lineStrong);
        g.fillRect (juce::Rectangle<float> ((float) padL, 82.0f, (float) (contentRight - padL) * easeInOut (t), 1.0f));
    }
}

void MainView::paintBpm (juce::Graphics& g, double now)
{
    const auto& th = Theme::get();
    const float a = revealAlpha (now, 1.0);
    const float slide = (1.0f - a) * -12.0f;
    const float x0 = (float) (padL + labelCol) + slide;
    const auto big = th.serifLight (40.0f);
    const float baseline = 102.0f + big.getAscent() * 0.86f;

    // number (fades/slides when ½ or ×2 is pressed, breathes while analysing)
    float numAlpha = bpmFade.value();
    if (bpmText == juce::String::fromUTF8 ("—") && proc.getJob().getState() == sb::SeparationJob::State::running)
        numAlpha *= 0.55f + 0.225f * (1.0f + (float) std::cos ((now - openTime) / 1.4 * juce::MathConstants<double>::twoPi));

    float x = x0;
    g.setFont (big);
    g.setColour (th.white.withAlpha (a * numAlpha));
    g.drawSingleLineText (bpmText, juce::roundToInt (x), juce::roundToInt (baseline - (1.0f - bpmFade.value()) * 6.0f));
    x += juce::GlyphArrangement::getStringWidth (big, bpmText) + 8.0f;

    g.setColour (th.white.withAlpha (a));
    x += Theme::drawSpaced (g, "BPM", th.serifLight (20.0f), 3.0f, x, baseline);
    x += 14.0f;
    g.setColour (th.white.withAlpha (a * 0.6f));
    g.setFont (big);
    g.drawSingleLineText (juce::String::fromUTF8 ("·"), juce::roundToInt (x), juce::roundToInt (baseline));
    x += juce::GlyphArrangement::getStringWidth (big, juce::String::fromUTF8 ("·")) + 14.0f;

    g.setColour (th.white.withAlpha (a));
    g.setFont (th.serifLightItalic (40.0f));
    g.drawSingleLineText (keyText, juce::roundToInt (x), juce::roundToInt (baseline));

    if (camelotText.isNotEmpty())
    {
        g.setColour (th.white.withAlpha (0.7f * a));
        Theme::drawSpaced (g, "CAMELOT " + camelotText, th.sans (10.0f), 4.0f, x0, 158.0f);
    }

    g.setColour (th.white.withAlpha (0.4f * a));
    g.fillRect (juce::Rectangle<float> ((float) halfLink.getRight() + 1.5f + slide, 122.0f, 1.0f, 16.0f));
}

void MainView::paintRuler (juce::Graphics& g, double now)
{
    const auto& th = Theme::get();
    const float a = revealAlpha (now, 1.3, 0.8);
    const double dur = shownSong != nullptr ? shownSong->durationSeconds() : 180.0;
    const float w = (float) (waveRight - waveLeft);

    g.setColour (th.white.withAlpha (0.6f * a));
    const auto f = th.sans (8.0f);
    for (int i = 0; i <= 6; ++i)
    {
        const auto label = formatTime (dur * i / 6.0);
        const float lw = Theme::spacedWidth (label, f, 1.0f);
        float lx = (float) waveLeft + w * (float) i / 6.0f - lw * 0.5f;
        if (i == 0) lx = (float) waveLeft;
        if (i == 6) lx = (float) waveRight - lw;
        Theme::drawSpaced (g, label, f, 1.0f, lx, 187.0f);
    }

    // ticks, drawn from the left
    const float t = easeInOut (juce::jlimit (0.0f, 1.0f, (float) ((now - (openTime + 1.3)) / 1.4)));
    g.setColour (th.white.withAlpha (0.55f));
    for (int i = 0; i <= 48; ++i)
    {
        const float fx = (float) i / 48.0f;
        if (fx > t) break;
        const float tx = (float) waveLeft + w * fx;
        const float top = i % 8 == 0 ? 0.0f : (i % 4 == 0 ? 2.0f : 4.0f);
        g.fillRect (juce::Rectangle<float> (juce::jmin (tx, (float) waveRight - 1.0f), 192.0f + top, 1.0f, 6.0f - top));
    }
}

void MainView::paintBottom (juce::Graphics& g, double now)
{
    const auto& th = Theme::get();
    const float a = revealAlpha (now, 1.8);

    // drop zone highlight while a file hovers over the plugin
    if (dragHover)
    {
        g.setColour (th.white.withAlpha (0.08f));
        g.fillRoundedRectangle (dropZoneArea().toFloat(), 4.0f);
        g.setColour (th.white.withAlpha (0.5f));
        g.drawRoundedRectangle (dropZoneArea().toFloat().reduced (0.5f), 4.0f, 1.0f);
    }

    // download icon
    {
        juce::Path p;
        const float cx = (float) padL + 11.0f, cy = 492.0f;
        p.startNewSubPath (cx, cy - 9); p.lineTo (cx, cy + 3);
        p.startNewSubPath (cx - 5, cy - 2); p.lineTo (cx, cy + 3); p.lineTo (cx + 5, cy - 2);
        p.startNewSubPath (cx - 8, cy + 7); p.lineTo (cx + 8, cy + 7);
        g.setColour (th.white.withAlpha (a));
        g.strokePath (p, juce::PathStrokeType (1.2f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
    }

    g.setColour (th.white.withAlpha (a));
    g.setFont (th.sansLight (13.0f));
    g.drawSingleLineText (juce::String::fromUTF8 ("Suelta tu canción aquí"), padL + 36, 489);
    g.setColour (th.white.withAlpha (0.65f * a));
    Theme::drawSpaced (g, juce::String::fromUTF8 ("WAV · MP3 · FLAC · AIFF"), th.sans (10.0f), 3.0f, (float) padL + 36.0f, 506.0f);

    g.setColour (th.lineStrong.withMultipliedAlpha (a));
    g.fillRect (juce::Rectangle<float> (402.0f, 470.0f, 1.0f, 44.0f));

    if (! historyShown.empty())
    {
        g.setColour (th.white.withAlpha (0.7f * a));
        Theme::drawSpaced (g, "HISTORIAL", th.sans (10.0f), 4.0f, 431.0f, 496.0f);
    }
}

void MainView::paintStatus (juce::Graphics& g, double now)
{
    const auto& th = Theme::get();
    const float a = revealAlpha (now, 2.0);
    const bool running = proc.getJob().getState() == sb::SeparationJob::State::running;

    g.setColour (th.white.withAlpha (0.18f * a));
    g.fillRect (juce::Rectangle<float> ((float) padL, 528.0f, (float) (contentRight - padL), 1.0f));

    // pulsing dot
    {
        float s = 1.0f, alpha = 0.6f;
        if (running)
        {
            const float ph = 0.5f + 0.5f * (float) std::cos ((now - openTime) / 1.2 * juce::MathConstants<double>::twoPi);
            s = 0.6f + 0.4f * ph;
            alpha = 0.3f + 0.7f * ph;
        }
        g.setColour (th.white.withAlpha (alpha * a));
        g.fillEllipse (juce::Rectangle<float> (6.0f * s, 6.0f * s).withCentre ({ (float) padL + 3.0f, 544.0f }));
    }

    const auto f = th.sansLight (11.0f);
    g.setColour (th.white.withAlpha (0.9f * a));
    const float textW = Theme::drawSpaced (g, statusText, f, 1.5f, (float) padL + 18.0f, 548.0f);

    // progress line + percentage
    if (running)
    {
        const float x0 = (float) padL + 18.0f + textW + 14.0f;
        const float x1 = (float) contentRight - 52.0f;
        if (x1 > x0)
        {
            g.setColour (th.white.withAlpha (0.12f * a));
            g.fillRect (juce::Rectangle<float> (x0, 544.0f, x1 - x0, 1.0f));
            g.setColour (th.white.withAlpha (a));
            g.fillRect (juce::Rectangle<float> (x0, 544.0f, (x1 - x0) * progressShown.value(), 1.0f));
        }
        g.setColour (th.white.withAlpha (0.75f * a));
        g.setFont (f);
        g.drawText (juce::String (juce::roundToInt (progress * 100.0f)) + "%",
                    juce::Rectangle<float> ((float) contentRight - 44.0f, 536.0f, 44.0f, 16.0f), juce::Justification::centredRight);
    }
}

void MainView::layoutBpmLinks()
{
    const auto& th = Theme::get();
    const auto big = th.serifLight (40.0f);
    float w = juce::GlyphArrangement::getStringWidth (big, bpmText) + 8.0f
            + Theme::spacedWidth ("BPM", th.serifLight (20.0f), 3.0f) + 14.0f
            + juce::GlyphArrangement::getStringWidth (big, juce::String::fromUTF8 ("·")) + 14.0f
            + juce::GlyphArrangement::getStringWidth (th.serifLightItalic (40.0f), keyText);
    w = juce::jmax (w, 200.0f);
    const int lx = juce::roundToInt ((float) (padL + labelCol) + w + 22.0f);
    halfLink.setBounds (lx, 116, 26, 28);
    doubleLink.setBounds (lx + 30, 116, 28, 28);
}

void MainView::applyEntrance (double now)
{
    const float bpmA = revealAlpha (now, 1.0);
    halfLink.setAlpha (bpmA);
    doubleLink.setAlpha (bpmA);
    const float optA = revealAlpha (now, 1.1);
    qualityOption.setAlpha (optA);
    stemsOption.setAlpha (optA);
    const float bottomA = revealAlpha (now, 1.8);
    openLink.setAlpha (bottomA);
    for (auto& h : historyItems) h.setAlpha (bottomA);
    reprocessLink.setAlpha (revealAlpha (now, 2.0));
}

// ---------------------------------------------------------------------------
// Timer: animations + job polling
// ---------------------------------------------------------------------------
void MainView::timerCallback()
{
    const double now = nowSeconds();
    auto& job = proc.getJob();
    const auto state = job.getState();
    const bool running = state == sb::SeparationJob::State::running;

    // Job progress
    if (running)
    {
        if (! wasRunning)
        {
            hideWaves();
            bpmText = juce::String::fromUTF8 ("—");
            keyText = juce::String::fromUTF8 ("—");
            camelotText.clear();
            layoutBpmLinks();
            qualityOption.setEnabledOptions (false);
            stemsOption.setEnabledOptions (false);
            reprocessLink.setVisible (false);
            tracks.setEmptyHint (false);
        }
        const auto st = job.getStatus();
        const float p = job.getProgress();
        if (st != statusText || std::abs (p - progress) > 0.001f)
        {
            statusText = st;
            progress = p;
            progressShown.set (p, 0.2);
        }
        tracks.setProcessing (true, job.getShortStatus());
        repaint (statusArea());
        repaint (bpmArea());
    }
    else if (wasRunning)
    {
        tracks.setProcessing (false, {});
        qualityOption.setEnabledOptions (true);
        stemsOption.setEnabledOptions (true);

        if (proc.pollJob())
        {
            onSongInstalled();
            statusText = job.getStatus();
        }
        else if (state == sb::SeparationJob::State::failed)
        {
            statusText = job.getStatus();
            showSongInRows (true, 0.2);   // bring back what was there before
            tracks.setEmptyHint (shownSong == nullptr);
        }
        else
        {
            statusText = shownSong != nullptr ? juce::String ("Cancelado") : juce::String::fromUTF8 ("Suelta una canción o pulsa ABRIR");
            showSongInRows (true, 0.2);
            tracks.setEmptyHint (shownSong == nullptr);
        }
        updateReprocessHint();
        repaint();
    }
    else if (state == sb::SeparationJob::State::finished && proc.pollJob())
    {
        // finished while the editor was closed / between ticks
        onSongInstalled();
        statusText = job.getStatus();
        repaint();
    }
    wasRunning = running;

    // Playback state
    const bool playing = proc.isPlaying();
    if (! playing) playRow = -1;
    const double frac = shownSong != nullptr && shownSong->durationSeconds() > 0
                      ? proc.getPositionSeconds() / shownSong->durationSeconds() : 0.0;
    for (int r = 0; r < 4; ++r)
    {
        tracks.rows[r].play.setPlaying (playing && playRow == r);
        tracks.rows[r].wave.setPlayhead (frac, playing || frac > 0.0);
    }

    // BPM swap: fade out, change text, fade in
    if (pendingBpmText.isNotEmpty() && now >= bpmSwapAt)
    {
        bpmText = pendingBpmText;
        pendingBpmText.clear();
        bpmFade.set (1.0f, 0.2);
    }

    // Repaint what moves
    if (! entranceDone)
    {
        applyEntrance (now);
        repaint();
        entranceDone = now > openTime + 3.0;
    }
    else
    {
        repaint (headerArea().withTrimmedLeft (700));   // breathing label
        if (bpmFade.active (now)) repaint (bpmArea());
        if (running || progressShown.active (now)) repaint (statusArea());
    }

    tracks.tick (now);
    if (tracks.needsAnimation (now))
    {
        tracks.repaint();
        for (auto& r : tracks.rows)
            if (r.needsAnimation (now)) r.repaint();
    }
    for (auto* c : std::initializer_list<Animated*> { &qualityOption, &stemsOption, &openLink, &reprocessLink, &halfLink, &doubleLink })
        if (c->needsAnimation (now))
            dynamic_cast<juce::Component*> (c)->repaint();
    for (auto& h : historyItems)
        if (h.needsAnimation (now)) h.repaint();
    for (auto& r : tracks.rows)
        for (auto* c : std::initializer_list<Animated*> { &r.play, &r.solo, &r.mute, &r.wave })
            if (c->needsAnimation (now))
                dynamic_cast<juce::Component*> (c)->repaint();
}

// ---------------------------------------------------------------------------
// Song / rows
// ---------------------------------------------------------------------------
void MainView::onSongInstalled()
{
    const bool newSong = proc.getSong() != shownSong;
    shownSong = proc.getSong();
    if (shownSong == nullptr)
        return;

    const auto& e = shownSong->entry;
    const auto newBpm = juce::String ((int) std::lround (e.bpm));
    if (newSong || bpmText == juce::String::fromUTF8 ("—"))
    {
        bpmText = newBpm;
        bpmFade.jump (1.0f);
    }
    else if (newBpm != bpmText)
    {
        pendingBpmText = newBpm;
        bpmFade.set (0.0f, 0.2);
        bpmSwapAt = nowSeconds() + 0.2;
    }
    keyText = e.key.longName();
    camelotText = e.key.camelot();
    layoutBpmLinks();

    if (newSong)
    {
        stemsOption.setSelected (e.numStems == 4 ? 1 : 0);
        qualityOption.setSelected (proc.settings.quality == sb::Quality::high ? 1 : 0);
        tracks.setFourStems (e.numStems == 4);
        tracks.setEmptyHint (false);
        // when the editor has just opened, wait for the entrance before drawing the waves
        const double base = juce::jmax (0.0, openTime + 1.5 - nowSeconds());
        showSongInRows (true, base);
        updateDimming();
    }

    updateHistoryItems();
    updateReprocessHint();
    repaint();
}

int MainView::stemIndexForRow (int row) const
{
    if (shownSong == nullptr) return -1;
    const int n = (int) shownSong->stems.size();
    // While the 2/4 layout doesn't match the song (pending REPROCESAR) only the vocals row is valid.
    const bool layoutMatches = tracks.isFourStems() == (n == 4);
    for (int i = 0; i < n; ++i)
        if (sb::ui::TracksArea::rowForStem (i, n) == row)
            return (layoutMatches || shownSong->stems[(size_t) i].id == sb::StemId::vocals) ? i : -1;
    return -1;
}

void MainView::showSongInRows (bool animateReveal, double baseDelay)
{
    int order = 0;
    for (int r = 0; r < 4; ++r)
    {
        auto& wave = tracks.rows[r].wave;
        const int idx = stemIndexForRow (r);
        const bool rowVisible = tracks.isFourStems() || r == 0 || r == 3;
        if (idx >= 0 && rowVisible)
        {
            wave.setWave (shownSong, &shownSong->stems[(size_t) idx].wave);
            if (animateReveal) wave.reveal (baseDelay + 0.12 * order);
            ++order;
        }
        else
        {
            wave.clearWave();
        }
    }
}

void MainView::hideWaves()
{
    proc.setPlaying (false);
    for (auto& r : tracks.rows)
        r.wave.hide();
}

void MainView::updateDimming()
{
    const int soloIdx = proc.getSolo();
    for (int r = 0; r < 4; ++r)
    {
        const int idx = stemIndexForRow (r);
        const bool muted = idx >= 0 && proc.isMuted (idx);
        const bool soloed = idx >= 0 && soloIdx == idx;
        tracks.rows[r].solo.setActive (soloed);
        tracks.rows[r].mute.setActive (muted);
        tracks.rows[r].wave.setDimmed (muted || (soloIdx >= 0 && ! soloed));
    }
}

void MainView::updateReprocessHint()
{
    if (shownSong == nullptr || proc.getJob().getState() == sb::SeparationJob::State::running)
    {
        reprocessLink.setVisible (false);
        return;
    }
    const auto& e = shownSong->entry;
    const bool stemsDiffer = e.numStems != proc.settings.numStems;
    const bool qualityDiffers = e.quality != proc.settings.quality;
    const bool canReprocess = e.source.existsAsFile();

    if ((stemsDiffer || qualityDiffers) && canReprocess)
    {
        juce::String what = stemsDiffer ? juce::String (proc.settings.numStems) + " pistas" : juce::String();
        if (qualityDiffers)
            what += (what.isEmpty() ? "" : ", ") + juce::String (proc.settings.quality == sb::Quality::high ? "alta calidad" : juce::String::fromUTF8 ("modo rápido"));
        statusText = "Pulsa REPROCESAR para separar en " + what;
        reprocessLink.setVisible (true);
    }
    else
    {
        if (stemsDiffer && ! canReprocess)
            statusText = juce::String::fromUTF8 ("No se encuentra el archivo original para volver a separar.");
        else if (statusText.startsWith ("Pulsa REPROCESAR") || statusText.isEmpty())
            statusText = juce::String::fromUTF8 ("Listo — ") + e.title;
        reprocessLink.setVisible (false);
    }
    repaint (statusArea());
}

void MainView::updateHistoryItems()
{
    proc.refreshHistory();
    historyShown.clear();
    for (auto& e : proc.getHistory())
    {
        if (historyShown.size() >= 3) break;
        historyShown.push_back (e);
    }
    for (int i = 0; i < 3; ++i)
    {
        const bool has = i < (int) historyShown.size();
        historyItems[i].setVisible (has);
        if (has)
        {
            const auto& e = historyShown[(size_t) i];
            historyItems[i].setContent (e.title, juce::String ((int) std::lround (e.bpm)) + " BPM" + middot + e.key.shortName());
        }
    }
    repaint (juce::Rectangle<int> (402, 462, width - 402, 60));
}

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------
void MainView::openFileChooser()
{
    chooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Elige una canción"),
                                                   juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                   sb::AudioIO::supportedWildcard());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f.existsAsFile())
                                  startSeparation (f);
                          });
}

void MainView::startSeparation (const juce::File& file)
{
    hideWaves();
    proc.separate (file);
}

bool MainView::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
    {
        juce::File file (f);
        if (! sb::AudioIO::isSupported (file))
            continue;
        // ignore our own stems being dragged out over the window
        if (shownSong != nullptr)
            for (auto& s : shownSong->stems)
                if (s.file == file)
                    return false;
        return true;
    }
    return false;
}

void MainView::filesDropped (const juce::StringArray& files, int, int)
{
    dragHover = false;
    for (auto& f : files)
    {
        juce::File file (f);
        if (sb::AudioIO::isSupported (file))
        {
            startSeparation (file);
            break;
        }
    }
    repaint();
}

void MainView::dragStemOut (int row)
{
    const int idx = stemIndexForRow (row);
    if (idx < 0 || shownSong == nullptr)
        return;
    const auto file = shownSong->stems[(size_t) idx].file;
    if (! file.existsAsFile())
    {
        statusText = juce::String::fromUTF8 ("No se encuentra el archivo de la pista.");
        repaint (statusArea());
        return;
    }
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
}

// ---------------------------------------------------------------------------
// Editor window (scaling + resize corner)
// ---------------------------------------------------------------------------
SampleBreakerEditor::SampleBreakerEditor (SampleBreakerProcessor& p)
    : AudioProcessorEditor (&p), proc (p), view (p)
{
    setOpaque (true);
    setLookAndFeel (&lookAndFeel);
    addAndMakeVisible (view);

    // Resizable like Analog Lab: drag the bottom-right corner, aspect ratio locked.
    setResizable (true, true);
    setResizeLimits (minWidth, juce::roundToInt (minWidth * (double) MainView::height / MainView::width),
                     maxWidth, juce::roundToInt (maxWidth * (double) MainView::height / MainView::width));
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) MainView::width / (double) MainView::height);

    const int w = juce::jlimit (minWidth, maxWidth, proc.editorWidth);
    setSize (w, juce::roundToInt (w * (double) MainView::height / MainView::width));
}

SampleBreakerEditor::~SampleBreakerEditor()
{
    setLookAndFeel (nullptr);
}

void SampleBreakerEditor::resized()
{
    const float scale = (float) getWidth() / (float) MainView::width;
    view.setTransform ({});
    view.setBounds (0, 0, MainView::width, MainView::height);
    view.setTransform (juce::AffineTransform::scale (scale));
    proc.editorWidth = getWidth();
}

void SampleBreakerEditor::LookAndFeel::drawCornerResizer (juce::Graphics& g, int w, int h, bool isMouseOver, bool isMouseDragging)
{
    // Three thin diagonal lines, in the plugin's white.
    const float alpha = isMouseDragging ? 0.95f : (isMouseOver ? 0.8f : 0.45f);
    g.setColour (juce::Colours::white.withAlpha (alpha));
    const float s = (float) juce::jmin (w, h);
    for (int i = 1; i <= 3; ++i)
    {
        const float d = s * 0.28f * (float) i;
        g.drawLine ((float) w - d, (float) h - 2.0f, (float) w - 2.0f, (float) h - d, 1.0f);
    }
}
