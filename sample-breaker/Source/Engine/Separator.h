#pragma once

#include "MdxModel.h"

namespace sb
{
enum class Quality { fast, high };

/** Identifiers of the stems. The English id is used in file names, the Spanish label in the UI. */
enum class StemId { instrumental, vocals, drums, bass, other };

juce::String stemFileTag (StemId id);   // "Instrumental", "Vocals", "Drums", "Bass", "Other"
juce::String stemLabel (StemId id);     // Spanish label shown in the UI

struct Stem
{
    StemId id;
    juce::AudioBuffer<float> audio;     // 44.1 kHz stereo
};

struct SeparationSettings
{
    Quality quality = Quality::fast;
    int numStems = 2;                   // 2 or 4
    bool preferGpu = true;
};

/** Status callback: fraction of the whole separation + short description. Return false to cancel. */
using StatusFn = std::function<bool (float fraction, const juce::String& message)>;

/** Runs the right combination of models for the chosen settings. */
class Separator
{
public:
    /** mix: 44.1 kHz stereo. Fills stems in display order. */
    static bool run (const juce::AudioBuffer<float>& mix, const SeparationSettings& settings,
                     std::vector<Stem>& stems, const StatusFn& status, juce::String& error,
                     bool* usedGpu = nullptr);

    static constexpr double sampleRate = 44100.0;
};
} // namespace sb
