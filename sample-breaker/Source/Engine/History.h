#pragma once

#include "Separator.h"
#include "AudioAnalysis.h"

namespace sb
{
struct HistoryEntry
{
    juce::String id;                 // unique
    juce::String title;              // song name (file name without extension)
    juce::File source;
    juce::Time date;
    double bpm = 0;                  // shown tempo (after ½ / ×2)
    KeyInfo key;
    int numStems = 2;
    Quality quality = Quality::fast;
    std::vector<std::pair<StemId, juce::File>> stems;

    bool stemsExist() const;
    juce::var toVar() const;
    static bool fromVar (const juce::var& v, HistoryEntry& out);
};

/** history.json in Documents\Sample-Breaker. Newest first, at most 60 entries. */
class History
{
public:
    static std::vector<HistoryEntry> load();
    static void save (const std::vector<HistoryEntry>& entries);

    /** Adds (or replaces the entry with the same id) and saves. */
    static void put (const HistoryEntry& entry);
};
} // namespace sb
