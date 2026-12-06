#include "Paths.h"

namespace sb
{
static bool looksLikeInstall (const juce::File& dir)
{
    return dir.getChildFile ("models").isDirectory();
}

juce::File Paths::installDir()
{
    auto env = juce::SystemStats::getEnvironmentVariable ("SAMPLE_BREAKER_HOME", {});
    if (env.isNotEmpty() && looksLikeInstall (juce::File (env)))
        return juce::File (env);

    // Next to the binary (for a plugin this is the plugin's own DLL, not the host).
    auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
    for (auto dir = exe.getParentDirectory(); dir.exists() && ! dir.isRoot(); dir = dir.getParentDirectory())
    {
        auto candidate = dir.getChildFile ("Sample-Breaker");
        if (looksLikeInstall (candidate))
            return candidate;
        if (looksLikeInstall (dir) && dir.getFileName().equalsIgnoreCase ("Sample-Breaker"))
            return dir;
    }

   #if JUCE_WINDOWS
    auto programFiles = juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory);
    return programFiles.getChildFile ("Sample-Breaker");
   #else
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Sample-Breaker");
   #endif
}

juce::File Paths::userDir()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Sample-Breaker");
    if (! dir.isDirectory())
        dir.createDirectory();
    return dir;
}

juce::String Paths::safeFileName (const juce::String& name)
{
    auto s = name.removeCharacters ("\\/:*?\"<>|").trim();
    while (s.endsWithChar ('.'))
        s = s.dropLastCharacters (1);
    if (s.isEmpty())
        s = "Sample";
    return s.substring (0, 120);
}
} // namespace sb
