#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

namespace sb
{
struct AudioIO
{
    /** Decodes WAV / MP3 / FLAC / AIFF / OGG and converts it to 44.1 kHz stereo. */
    static bool load (const juce::File& file, juce::AudioBuffer<float>& out, juce::String& error);

    /** Writes a 24-bit WAV. Samples beyond ±1 are clipped. */
    static bool writeWav24 (const juce::File& file, const juce::AudioBuffer<float>& audio, double sampleRate, juce::String& error);

    static juce::String supportedWildcard() { return "*.wav;*.mp3;*.flac;*.aif;*.aiff;*.ogg"; }
    static bool isSupported (const juce::File& f);
};
} // namespace sb
