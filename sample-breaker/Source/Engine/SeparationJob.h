#pragma once

#include "History.h"
#include <atomic>

namespace sb
{
/** Waveform summary for drawing (Edison style: peak + RMS envelopes). */
struct WaveformSummary
{
    std::vector<float> peak, rms;    // one value per column, 0..1
    static WaveformSummary compute (const juce::AudioBuffer<float>& audio, int columns = 2400);
};

struct LoadedStem
{
    StemId id;
    juce::AudioBuffer<float> audio;  // 44.1 kHz stereo - read by the audio thread, never modified
    WaveformSummary wave;
    juce::File file;                 // exported WAV (message thread only)
};

struct LoadedSong
{
    HistoryEntry entry;              // message thread only
    double detectedBpm = 0;          // before ½ / ×2
    std::vector<LoadedStem> stems;
    int numSamples = 0;
    bool usedGpu = false;

    double durationSeconds() const { return numSamples / 44100.0; }
};

/** Background worker: decode -> analyse -> separate -> export -> history.
    Can also just reload a history entry. Progress is polled by the UI. */
class SeparationJob : private juce::Thread
{
public:
    enum class State { idle, running, finished, failed, cancelled };

    SeparationJob();
    ~SeparationJob() override;

    void startSeparation (const juce::File& source, const SeparationSettings& settings);
    void startLoad (const HistoryEntry& entry);
    void cancel();

    State getState() const noexcept           { return state.load(); }
    float getProgress() const noexcept        { return progress.load(); }
    juce::String getStatus() const;           // full line for the status bar
    juce::String getShortStatus() const;      // short line under the spinner
    juce::String getError() const;
    /** Stage of the current job: 0 load, 1 process, 2 analyse, 3 separate, 4 export. */
    int getStage() const noexcept             { return stage.load(); }

    /** Takes the result once finished (returns nullptr otherwise). */
    std::shared_ptr<LoadedSong> takeResult();

    /** Exported WAV name: "Song - Vocals - 130BPM - Gm.wav" */
    static juce::String stemFileName (const juce::String& title, StemId id, int bpm, const KeyInfo& key);

private:
    void run() override;
    bool doSeparation (juce::String& error);
    bool doLoad (juce::String& error);
    void setStatus (int stageIndex, float p, const juce::String& full, const juce::String& shortText);

    enum class Kind { separate, load } kind = Kind::separate;
    juce::File sourceFile;
    SeparationSettings settings;
    HistoryEntry loadEntry;

    std::atomic<State> state { State::idle };
    std::atomic<float> progress { 0 };
    std::atomic<int> stage { 0 };
    mutable juce::CriticalSection textLock;
    juce::String status, shortStatus, errorText;
    std::shared_ptr<LoadedSong> result;
};
} // namespace sb
