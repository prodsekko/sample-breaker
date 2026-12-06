#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

namespace sb
{
struct KeyInfo
{
    int tonic = 0;          // 0 = C ... 11 = B
    bool minor = false;
    float confidence = 0;   // correlation of the best key profile

    juce::String longName() const;    // "G minor", "Eb major"
    juce::String shortName() const;   // "Gm", "Eb"
    juce::String camelot() const;     // "6A"
};

struct AnalysisResult
{
    double bpm = 0;          // as detected (not rounded)
    int bpmRounded() const   { return (int) std::lround (bpm); }
    KeyInfo key;
};

struct AudioAnalysis
{
    /** Tempo (60-200 BPM) from the onset envelope of a 44.1 kHz signal. */
    static double detectTempo (const juce::AudioBuffer<float>& audio, double sampleRate);

    /** Key from a chromagram matched against Krumhansl-Kessler profiles. */
    static KeyInfo detectKey (const juce::AudioBuffer<float>& audio, double sampleRate);

    /** Best signal for each: tempo from the drums (or instrumental), key from the instrumental. */
    static AnalysisResult analyse (const juce::AudioBuffer<float>& forTempo, const juce::AudioBuffer<float>& forKey, double sampleRate);

    static juce::String noteName (int pitchClass, bool minor);
};
} // namespace sb
