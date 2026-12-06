#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Engine/OrtRuntime.h"

SampleBreakerProcessor::SampleBreakerProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    sb::OrtRuntime::get().retain();
    refreshHistory();
}

SampleBreakerProcessor::~SampleBreakerProcessor()
{
    job.cancel();
    // Free the song (big buffers) and then ONNX Runtime while the host is still in a normal state.
    {
        const juce::SpinLock::ScopedLockType sl (songLock);
        audioSong.reset();
    }
    song.reset();
    retired.reset();
    sb::OrtRuntime::get().release();
}

bool SampleBreakerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void SampleBreakerProcessor::prepareToPlay (double sampleRate, int)
{
    hostRate = sampleRate > 0 ? sampleRate : 44100.0;
}

void SampleBreakerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    midi.clear();
    buffer.clear();

    if (! playing.load())
        return;

    std::shared_ptr<sb::LoadedSong> s;
    {
        const juce::SpinLock::ScopedTryLockType tl (songLock);
        if (! tl.isLocked())
            return;
        s = audioSong;
    }
    if (s == nullptr || s->stems.empty())
        return;

    const int numOut = buffer.getNumChannels();
    const int n = buffer.getNumSamples();
    const double step = 44100.0 / hostRate;
    const int soloIdx = solo.load();
    const uint32_t mutes = muteMask.load();
    const int len = s->numSamples;

    double pos = position.load();
    float* outL = buffer.getWritePointer (0);
    float* outR = numOut > 1 ? buffer.getWritePointer (1) : nullptr;

    for (size_t si = 0; si < s->stems.size(); ++si)
    {
        const bool audible = soloIdx >= 0 ? (int) si == soloIdx : ((mutes >> si) & 1u) == 0;
        if (! audible)
            continue;

        const auto& a = s->stems[si].audio;
        const float* l = a.getReadPointer (0);
        const float* r = a.getReadPointer (a.getNumChannels() > 1 ? 1 : 0);
        const int alen = a.getNumSamples();
        double p = pos;

        for (int i = 0; i < n; ++i, p += step)
        {
            const int i0 = (int) p;
            if (i0 + 1 >= alen)
                break;
            const float frac = (float) (p - i0);
            const float vl = l[i0] + frac * (l[i0 + 1] - l[i0]);
            const float vr = r[i0] + frac * (r[i0 + 1] - r[i0]);
            if (outR != nullptr) { outL[i] += vl; outR[i] += vr; }
            else                 { outL[i] += 0.5f * (vl + vr); }
        }
    }

    pos += step * n;
    if (pos >= len - 1)
    {
        pos = 0;
        playing = false;
    }
    position = pos;
}

// ---------------------------------------------------------------------------
void SampleBreakerProcessor::separate (const juce::File& file)
{
    setPlaying (false);
    job.startSeparation (file, settings);
}

void SampleBreakerProcessor::reprocessCurrent()
{
    if (song != nullptr && song->entry.source.existsAsFile())
        separate (song->entry.source);
}

void SampleBreakerProcessor::loadFromHistory (const sb::HistoryEntry& entry)
{
    setPlaying (false);
    job.startLoad (entry);
}

bool SampleBreakerProcessor::pollJob()
{
    if (job.getState() != sb::SeparationJob::State::finished)
        return false;

    auto result = job.takeResult();
    if (result == nullptr)
        return false;

    settings.numStems = result->entry.numStems;
    installSong (std::move (result));
    refreshHistory();
    return true;
}

void SampleBreakerProcessor::installSong (std::shared_ptr<sb::LoadedSong> newSong)
{
    setPlaying (false);
    position = 0.0;
    solo = -1;
    muteMask = 0;

    // The previous song stays alive in `retired` until the next install, so the audio
    // thread is never the one that frees it.
    retired = song;
    song = std::move (newSong);
    {
        const juce::SpinLock::ScopedLockType sl (songLock);
        audioSong = song;
    }
}

void SampleBreakerProcessor::refreshHistory()
{
    history = sb::History::load();
}

void SampleBreakerProcessor::multiplyBpm (double factor)
{
    if (song == nullptr)
        return;
    auto& e = song->entry;
    const double newBpm = e.bpm * factor;
    if (newBpm < 40.0 || newBpm > 320.0)
        return;
    e.bpm = newBpm;

    // Rename exported files so the name matches what is shown.
    for (size_t i = 0; i < song->stems.size(); ++i)
    {
        auto& st = song->stems[i];
        auto target = st.file.getSiblingFile (sb::SeparationJob::stemFileName (e.title, st.id, (int) std::lround (newBpm), e.key));
        if (st.file.existsAsFile() && target != st.file && st.file.moveFileTo (target))
            st.file = target;
        if (i < e.stems.size())
            e.stems[i].second = st.file;
    }
    sb::History::put (e);
    refreshHistory();
}

// ---------------------------------------------------------------------------
void SampleBreakerProcessor::setPlaying (bool shouldPlay)
{
    if (shouldPlay && (song == nullptr || song->stems.empty()))
        return;
    playing = shouldPlay;
}

void SampleBreakerProcessor::seekToFraction (double f)
{
    if (song == nullptr)
        return;
    position = juce::jlimit (0.0, 1.0, f) * song->numSamples;
}

void SampleBreakerProcessor::setMuted (int index, bool m)
{
    auto mask = muteMask.load();
    mask = m ? (mask | (1u << index)) : (mask & ~(1u << index));
    muteMask = mask;
}

// ---------------------------------------------------------------------------
void SampleBreakerProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree state ("SampleBreaker");
    state.setProperty ("quality", settings.quality == sb::Quality::high ? 1 : 0, nullptr);
    state.setProperty ("stems", settings.numStems, nullptr);
    state.setProperty ("width", editorWidth, nullptr);
    if (song != nullptr)
        state.setProperty ("song", song->entry.id, nullptr);
    juce::MemoryOutputStream out (destData, false);
    state.writeToStream (out);
}

void SampleBreakerProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto state = juce::ValueTree::readFromData (data, (size_t) sizeInBytes);
    if (! state.isValid())
        return;
    settings.quality = (int) state.getProperty ("quality", 0) == 1 ? sb::Quality::high : sb::Quality::fast;
    settings.numStems = (int) state.getProperty ("stems", 2) == 4 ? 4 : 2;
    editorWidth = (int) state.getProperty ("width", 1000);

    // Re-open the song that was loaded when the project was saved.
    const auto id = state.getProperty ("song").toString();
    if (id.isNotEmpty() && (song == nullptr || song->entry.id != id))
        for (auto& e : history)
            if (e.id == id && e.stemsExist())
            {
                loadFromHistory (e);
                break;
            }
}

juce::AudioProcessorEditor* SampleBreakerProcessor::createEditor()
{
    return new SampleBreakerEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SampleBreakerProcessor();
}
