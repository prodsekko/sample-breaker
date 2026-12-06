// Command line test tool for the Sample-Breaker engine.
//   sbcli <audio file> [--hq] [--4] [--cpu] [--analyse-only]
// Stems are written to Documents/Sample-Breaker like the plugin does.

#include <juce_core/juce_core.h>
#include "Engine/SeparationJob.h"
#include "Engine/AudioIO.h"
#include "Engine/AudioAnalysis.h"

int main (int argc, char* argv[])
{
    juce::StringArray args;
    for (int i = 1; i < argc; ++i)
        args.add (argv[i]);

    if (args.isEmpty())
    {
        std::cout << "uso: sbcli <archivo> [--hq] [--4] [--cpu] [--analyse-only]" << std::endl;
        return 1;
    }

    juce::File file (juce::File::getCurrentWorkingDirectory().getChildFile (args[0]));

    if (args.contains ("--analyse-only"))
    {
        juce::AudioBuffer<float> audio;
        juce::String err;
        if (! sb::AudioIO::load (file, audio, err)) { std::cout << err << std::endl; return 1; }
        auto t0 = juce::Time::getMillisecondCounterHiRes();
        auto r = sb::AudioAnalysis::analyse (audio, audio, 44100.0);
        std::cout << "BPM " << r.bpm << "  key " << r.key.longName() << " (" << r.key.camelot()
                  << ", conf " << r.key.confidence << ")  in " << (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0 << " s" << std::endl;
        return 0;
    }

    sb::SeparationSettings s;
    s.quality = args.contains ("--hq") ? sb::Quality::high : sb::Quality::fast;
    s.numStems = args.contains ("--4") ? 4 : 2;
    s.preferGpu = ! args.contains ("--cpu");

    sb::SeparationJob job;
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    job.startSeparation (file, s);

    juce::String last;
    while (job.getState() == sb::SeparationJob::State::running)
    {
        juce::Thread::sleep (250);
        auto line = job.getStatus() + "  " + juce::String (juce::roundToInt (job.getProgress() * 100)) + "%";
        if (line != last) { std::cout << line << std::endl; last = line; }
    }

    if (job.getState() != sb::SeparationJob::State::finished)
    {
        std::cout << "ERROR: " << job.getError() << std::endl;
        return 1;
    }

    auto song = job.takeResult();
    std::cout << "OK en " << (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0 << juce::String::fromUTF8 (" s  ·  ")
              << juce::roundToInt (song->entry.bpm) << juce::String::fromUTF8 (" BPM · ") << song->entry.key.longName()
              << " (" << song->entry.key.camelot() << ")" << std::endl;
    for (auto& st : song->stems)
        std::cout << "  " << st.file.getFullPathName() << std::endl;
    return 0;
}
