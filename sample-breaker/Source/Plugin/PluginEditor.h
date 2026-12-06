#pragma once

#include "PluginProcessor.h"
#include "UI/TrackRow.h"

/** The minimal "boats" design: title, BPM/key, options, four stem rows, drop zone,
    history and status bar, with the entrance and transition animations.
    Always laid out at 1000 x 584; the editor scales it. */
class MainView : public juce::Component,
                 public juce::FileDragAndDropTarget,
                 private juce::Timer
{
public:
    explicit MainView (SampleBreakerProcessor&);
    ~MainView() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragHover = true; repaint (dropZoneArea()); }
    void fileDragExit (const juce::StringArray&) override            { dragHover = false; repaint (dropZoneArea()); }
    void filesDropped (const juce::StringArray& files, int, int) override;

    static constexpr int width = 1000, height = 584;

private:
    void timerCallback() override;

    // actions
    void openFileChooser();
    void startSeparation (const juce::File& file);
    void onSongInstalled();
    void showSongInRows (bool animateReveal, double baseDelay);
    void hideWaves();
    void updateHistoryItems();
    void updateDimming();
    void updateReprocessHint();
    void dragStemOut (int row);
    void layoutBpmLinks();
    void applyEntrance (double now);
    int stemIndexForRow (int row) const;

    // painting helpers
    void paintHeader (juce::Graphics&, double now);
    void paintBpm (juce::Graphics&, double now);
    void paintRuler (juce::Graphics&, double now);
    void paintBottom (juce::Graphics&, double now);
    void paintStatus (juce::Graphics&, double now);
    float revealAlpha (double now, double start, double dur = 0.9) const;
    juce::Rectangle<int> headerArea() const     { return { 0, 0, width, 90 }; }
    juce::Rectangle<int> bpmArea() const        { return { 200, 96, 420, 70 }; }
    juce::Rectangle<int> rulerArea() const      { return { 200, 174, 690, 28 }; }
    juce::Rectangle<int> dropZoneArea() const   { return { 36, 462, 346, 60 }; }
    juce::Rectangle<int> statusArea() const     { return { 0, 524, width, 60 }; }

    SampleBreakerProcessor& proc;
    std::shared_ptr<sb::LoadedSong> shownSong;

    sb::ui::SegmentedOption qualityOption { { juce::String::fromUTF8 ("RÁPIDO"), "ALTA CALIDAD" } };
    sb::ui::SegmentedOption stemsOption   { { "2 PISTAS", "4 PISTAS" } };
    sb::ui::TextLink halfLink, doubleLink, openLink, reprocessLink;
    sb::ui::TracksArea tracks;
    sb::ui::HistoryItem historyItems[3];
    std::vector<sb::HistoryEntry> historyShown;

    std::unique_ptr<juce::FileChooser> chooser;

    double openTime = 0;
    bool entranceDone = false;
    bool dragHover = false;
    bool wasRunning = false;
    int playRow = -1;

    // BPM number swap animation
    sb::ui::Tween bpmFade;
    juce::String bpmText = juce::String::fromUTF8 ("—"), keyText = juce::String::fromUTF8 ("—"), camelotText;
    juce::String pendingBpmText;
    double bpmSwapAt = 0;

    juce::String statusText;
    float progress = 0;
    sb::ui::Tween progressShown;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainView)
};

/** Plugin window: holds the theme, scales MainView and offers a corner to resize it. */
class SampleBreakerEditor : public juce::AudioProcessorEditor
{
public:
    explicit SampleBreakerEditor (SampleBreakerProcessor&);
    ~SampleBreakerEditor() override;

    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff0a1628)); }
    void resized() override;

    static constexpr int minWidth = 600, maxWidth = 1700;

private:
    struct LookAndFeel : juce::LookAndFeel_V4
    {
        void drawCornerResizer (juce::Graphics&, int w, int h, bool isMouseOver, bool isMouseDragging) override;
    };

    SampleBreakerProcessor& proc;
    juce::SharedResourcePointer<sb::ui::Theme> theme;   // must be created before the view
    LookAndFeel lookAndFeel;
    MainView view;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SampleBreakerEditor)
};
