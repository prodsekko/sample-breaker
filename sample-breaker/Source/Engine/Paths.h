#pragma once

#include <juce_core/juce_core.h>

namespace sb
{
/** Where Sample-Breaker keeps its files.

    Install folder (models + ONNX Runtime), searched in this order:
      1. The SAMPLE_BREAKER_HOME environment variable.
      2. A "Sample-Breaker" folder next to the running binary (dev builds, portable use).
      3. C:\Program Files\Sample-Breaker  (what the installer creates).

    User folder: Documents\Sample-Breaker (exported stems + history.json).
*/
struct Paths
{
    static juce::File installDir();
    static juce::File modelsDir()  { return installDir().getChildFile ("models"); }
    static juce::File runtimeDir() { return installDir().getChildFile ("runtime"); }

    static juce::File userDir();       // created if missing
    static juce::File historyFile()    { return userDir().getChildFile ("history.json"); }

    /** Removes characters that Windows does not allow in file names. */
    static juce::String safeFileName (const juce::String& name);
};
} // namespace sb
