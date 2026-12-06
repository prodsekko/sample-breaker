#include "SeparationJob.h"
#include "AudioIO.h"
#include "OrtRuntime.h"
#include "Paths.h"

namespace sb
{
// ---------------------------------------------------------------------------
WaveformSummary WaveformSummary::compute (const juce::AudioBuffer<float>& audio, int columns)
{
    WaveformSummary w;
    const int n = audio.getNumSamples();
    columns = juce::jmax (1, juce::jmin (columns, n));
    w.peak.assign ((size_t) columns, 0.0f);
    w.rms.assign ((size_t) columns, 0.0f);
    if (n == 0)
        return w;

    const int chans = audio.getNumChannels();
    for (int col = 0; col < columns; ++col)
    {
        const int a = (int) ((juce::int64) col * n / columns);
        const int b = juce::jmax (a + 1, (int) ((juce::int64) (col + 1) * n / columns));
        float pk = 0;
        double sq = 0;
        for (int c = 0; c < chans; ++c)
        {
            const float* x = audio.getReadPointer (c);
            for (int i = a; i < b; ++i)
            {
                pk = juce::jmax (pk, std::abs (x[i]));
                sq += (double) x[i] * x[i];
            }
        }
        w.peak[(size_t) col] = juce::jmin (1.0f, pk);
        w.rms[(size_t) col] = juce::jmin (1.0f, (float) std::sqrt (sq / ((b - a) * chans)) * 1.41f);
    }
    return w;
}

// ---------------------------------------------------------------------------
SeparationJob::SeparationJob() : juce::Thread ("Sample-Breaker worker") {}

SeparationJob::~SeparationJob()
{
    stopThread (20000);
}

void SeparationJob::startSeparation (const juce::File& source, const SeparationSettings& s)
{
    cancel();
    kind = Kind::separate;
    sourceFile = source;
    settings = s;
    result.reset();
    progress = 0;
    state = State::running;
    setStatus (0, 0.0f, juce::String::fromUTF8 ("Cargando archivo…"), juce::String::fromUTF8 ("Cargando…"));
    startThread (juce::Thread::Priority::normal);
}

void SeparationJob::startLoad (const HistoryEntry& entry)
{
    cancel();
    kind = Kind::load;
    loadEntry = entry;
    result.reset();
    progress = 0;
    state = State::running;
    setStatus (0, 0.0f, juce::String::fromUTF8 ("Cargando pistas guardadas…"), juce::String::fromUTF8 ("Cargando…"));
    startThread (juce::Thread::Priority::normal);
}

void SeparationJob::cancel()
{
    if (isThreadRunning())
    {
        signalThreadShouldExit();
        stopThread (30000);
    }
}

juce::String SeparationJob::getStatus() const      { const juce::ScopedLock sl (textLock); return status; }
juce::String SeparationJob::getShortStatus() const { const juce::ScopedLock sl (textLock); return shortStatus; }
juce::String SeparationJob::getError() const       { const juce::ScopedLock sl (textLock); return errorText; }

std::shared_ptr<LoadedSong> SeparationJob::takeResult()
{
    if (state.load() != State::finished)
        return nullptr;
    const juce::ScopedLock sl (textLock);
    state = State::idle;
    return std::move (result);
}

void SeparationJob::setStatus (int stageIndex, float p, const juce::String& full, const juce::String& shortText)
{
    stage = stageIndex;
    progress = juce::jlimit (0.0f, 1.0f, p);
    const juce::ScopedLock sl (textLock);
    status = full;
    shortStatus = shortText;
}

juce::String SeparationJob::stemFileName (const juce::String& title, StemId id, int bpm, const KeyInfo& key)
{
    return Paths::safeFileName (title) + " - " + stemFileTag (id) + " - " + juce::String (bpm) + "BPM - " + key.shortName() + ".wav";
}

void SeparationJob::run()
{
    juce::String error;
    const bool ok = kind == Kind::separate ? doSeparation (error) : doLoad (error);

    if (threadShouldExit() || error == "cancelled")
    {
        state = State::cancelled;
        return;
    }

    if (! ok)
    {
        {
            const juce::ScopedLock sl (textLock);
            errorText = error;
            status = "Error: " + error;
            shortStatus = "Error";
        }
        state = State::failed;
        return;
    }
    state = State::finished;
}

bool SeparationJob::doSeparation (juce::String& error)
{
    const auto ell = juce::String::fromUTF8 ("…");

    // 1. Decode
    juce::AudioBuffer<float> mix;
    if (! AudioIO::load (sourceFile, mix, error))
        return false;
    if (threadShouldExit()) return false;

    // 2. Prepare
    setStatus (1, 0.07f, "Procesando audio" + ell, "Procesando audio" + ell);
    auto song = std::make_shared<LoadedSong>();
    song->numSamples = mix.getNumSamples();

    // 3. Analyse (tempo & key on the full mix)
    setStatus (2, 0.10f, "Analizando BPM y tono" + ell, "Analizando" + ell);
    const auto analysis = AudioAnalysis::analyse (mix, mix, Separator::sampleRate);
    song->detectedBpm = analysis.bpm;
    if (threadShouldExit()) return false;

    // 4. Separate
    juce::String rtError;
    const bool gpu = settings.preferGpu && OrtRuntime::get().ensureLoaded (rtError) && OrtRuntime::get().gpuAvailable();
    const auto modeText = juce::String (gpu ? "GPU" : "CPU") + juce::String::fromUTF8 (" · ")
                        + (settings.quality == Quality::high ? "alta calidad" : juce::String::fromUTF8 ("modo rápido"));

    std::vector<Stem> stems;
    auto statusFn = [&] (float f, const juce::String& what)
    {
        if (threadShouldExit())
            return false;
        setStatus (3, 0.18f + 0.72f * f, what + ell + "  (" + modeText + ")", "Separando pistas" + ell);
        return true;
    };

    bool usedGpu = false;
    if (! Separator::run (mix, settings, stems, statusFn, error, &usedGpu))
        return false;
    song->usedGpu = usedGpu;

    // 5. Export
    setStatus (4, 0.90f, "Exportando WAV 24-bit" + ell, "Exportando" + ell);
    auto& e = song->entry;
    e.title = sourceFile.getFileNameWithoutExtension();
    e.source = sourceFile;
    e.date = juce::Time::getCurrentTime();
    e.id = juce::String (e.date.toMilliseconds()) + "-" + juce::String::toHexString (e.title.hashCode());
    e.bpm = analysis.bpm;
    e.key = analysis.key;
    e.numStems = settings.numStems;
    e.quality = settings.quality;

    // Keep every stem below 0 dBFS with one common gain, so they still add up to the mix.
    float peak = 0.0f;
    for (auto& s : stems)
        for (int c = 0; c < s.audio.getNumChannels(); ++c)
            peak = juce::jmax (peak, s.audio.getMagnitude (c, 0, s.audio.getNumSamples()));
    if (peak > 0.999f)
        for (auto& s : stems)
            s.audio.applyGain (0.999f / peak);

    const auto dir = Paths::userDir();
    for (size_t i = 0; i < stems.size(); ++i)
    {
        if (threadShouldExit()) return false;
        auto& s = stems[i];
        auto file = dir.getChildFile (stemFileName (e.title, s.id, analysis.bpmRounded(), analysis.key));
        if (! AudioIO::writeWav24 (file, s.audio, Separator::sampleRate, error))
            return false;

        LoadedStem ls;
        ls.id = s.id;
        ls.wave = WaveformSummary::compute (s.audio);
        ls.audio = std::move (s.audio);
        ls.file = file;
        e.stems.push_back ({ ls.id, file });
        song->stems.push_back (std::move (ls));
        setStatus (4, 0.90f + 0.1f * (float) (i + 1) / (float) stems.size(), "Exportando WAV 24-bit" + ell, "Exportando" + ell);
    }

    History::put (e);

    {
        const juce::ScopedLock sl (textLock);
        result = song;
        status = juce::String::fromUTF8 ("Listo — ") + juce::String ((int) stems.size()) + " pistas guardadas en Documentos\\Sample-Breaker";
        shortStatus = "Listo";
    }
    progress = 1.0f;
    return true;
}

bool SeparationJob::doLoad (juce::String& error)
{
    auto song = std::make_shared<LoadedSong>();
    song->entry = loadEntry;
    song->detectedBpm = loadEntry.bpm;

    const int count = (int) loadEntry.stems.size();
    for (int i = 0; i < count; ++i)
    {
        if (threadShouldExit()) return false;
        const auto& [id, file] = loadEntry.stems[(size_t) i];

        LoadedStem ls;
        ls.id = id;
        ls.file = file;
        if (! AudioIO::load (file, ls.audio, error))
        {
            error = "No se encuentra la pista " + file.getFileName() + ". Puede que la hayas movido o borrado.";
            return false;
        }
        ls.wave = WaveformSummary::compute (ls.audio);
        song->numSamples = juce::jmax (song->numSamples, ls.audio.getNumSamples());
        song->stems.push_back (std::move (ls));
        setStatus (0, (float) (i + 1) / (float) count, juce::String::fromUTF8 ("Cargando pistas guardadas…"),
                   juce::String::fromUTF8 ("Cargando…"));
    }

    // Move it to the top of the history.
    History::put (loadEntry);

    {
        const juce::ScopedLock sl (textLock);
        result = song;
        status = juce::String::fromUTF8 ("Listo — ") + loadEntry.title;
        shortStatus = "Listo";
    }
    progress = 1.0f;
    return true;
}
} // namespace sb
