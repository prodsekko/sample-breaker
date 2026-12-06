#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Engine/SeparationJob.h"

/** Owns the worker, the current song and the preview transport.
    Separation keeps running even if the editor window is closed. */
class SampleBreakerProcessor : public juce::AudioProcessor
{
public:
    SampleBreakerProcessor();
    ~SampleBreakerProcessor() override;

    // --- AudioProcessor ---
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Sample-Breaker"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // --- Sample-Breaker (message thread) ---
    sb::SeparationSettings settings;
    int editorWidth = 1000;            // remembered window size

    void separate (const juce::File& file);
    void reprocessCurrent();
    void loadFromHistory (const sb::HistoryEntry& entry);
    void cancelJob() { job.cancel(); }

    sb::SeparationJob& getJob() noexcept { return job; }

    /** Call regularly from the UI: moves a finished result into place. Returns true if a new song arrived. */
    bool pollJob();

    std::shared_ptr<sb::LoadedSong> getSong() const { return song; }

    /** ½ or ×2: renames the exported files and updates the history. */
    void multiplyBpm (double factor);

    std::vector<sb::HistoryEntry> getHistory() const { return history; }
    void refreshHistory();

    // --- transport (any thread) ---
    void setPlaying (bool shouldPlay);
    bool isPlaying() const noexcept               { return playing.load(); }
    double getPositionSeconds() const noexcept    { return position.load() / 44100.0; }
    void seekToFraction (double f);
    void setSolo (int index)                      { solo = index; }
    int  getSolo() const noexcept                 { return solo.load(); }
    void setMuted (int index, bool m);
    bool isMuted (int index) const noexcept       { return (muteMask.load() >> index) & 1u; }

private:
    void installSong (std::shared_ptr<sb::LoadedSong> newSong);

    sb::SeparationJob job;
    std::shared_ptr<sb::LoadedSong> song;          // message thread owner
    std::shared_ptr<sb::LoadedSong> audioSong;     // copy used by the audio thread
    std::shared_ptr<sb::LoadedSong> retired;       // keeps the previous song alive (freed on the message thread)
    juce::SpinLock songLock;

    std::vector<sb::HistoryEntry> history;

    std::atomic<bool> playing { false };
    std::atomic<double> position { 0.0 };          // in 44.1 kHz samples
    std::atomic<int> solo { -1 };
    std::atomic<uint32_t> muteMask { 0 };
    double hostRate = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SampleBreakerProcessor)
};
