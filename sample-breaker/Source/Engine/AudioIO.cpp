#include "AudioIO.h"

namespace sb
{
bool AudioIO::isSupported (const juce::File& f)
{
    return f.hasFileExtension ("wav;mp3;flac;aif;aiff;ogg");
}

bool AudioIO::load (const juce::File& file, juce::AudioBuffer<float>& out, juce::String& error)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)
    {
        error = "No se puede leer \"" + file.getFileName() + "\". Formatos admitidos: WAV, MP3, FLAC, AIFF.";
        return false;
    }

    const auto length = reader->lengthInSamples;
    if (length <= 0 || reader->sampleRate <= 0)
    {
        error = juce::String::fromUTF8 ("El archivo está vacío.");
        return false;
    }
    if (length > (juce::int64) reader->sampleRate * 60 * 20)
    {
        error = juce::String::fromUTF8 ("El archivo dura más de 20 minutos.");
        return false;
    }

    const int n = (int) length;
    juce::AudioBuffer<float> raw ((int) juce::jmax (1u, reader->numChannels), n);
    reader->read (&raw, 0, n, 0, true, true);

    // To stereo.
    juce::AudioBuffer<float> stereo (2, n);
    if (raw.getNumChannels() == 1)
    {
        stereo.copyFrom (0, 0, raw, 0, 0, n);
        stereo.copyFrom (1, 0, raw, 0, 0, n);
    }
    else
    {
        stereo.copyFrom (0, 0, raw, 0, 0, n);
        stereo.copyFrom (1, 0, raw, 1, 0, n);
    }
    raw.setSize (1, 1);

    const double target = 44100.0;
    if (std::abs (reader->sampleRate - target) < 0.5)
    {
        out = std::move (stereo);
        return true;
    }

    // Resample with a windowed-sinc interpolator.
    const double ratio = reader->sampleRate / target;
    const int outLen = (int) std::floor ((double) n / ratio);
    out.setSize (2, outLen);
    for (int c = 0; c < 2; ++c)
    {
        juce::WindowedSincInterpolator interp;
        interp.process (ratio, stereo.getReadPointer (c), out.getWritePointer (c), outLen,
                        n, 0);
    }
    return true;
}

bool AudioIO::writeWav24 (const juce::File& file, const juce::AudioBuffer<float>& audio, double sampleRate, juce::String& error)
{
    file.getParentDirectory().createDirectory();
    file.deleteFile();

    std::unique_ptr<juce::FileOutputStream> stream (file.createOutputStream());
    if (stream == nullptr || stream->failedToOpen())
    {
        error = "No se puede escribir " + file.getFullPathName();
        return false;
    }

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer (
        wav.createWriterFor (stream.get(), sampleRate, (unsigned int) audio.getNumChannels(), 24, {}, 0));
    if (writer == nullptr)
    {
        error = "No se pudo crear el WAV.";
        return false;
    }
    stream.release(); // the writer owns it now

    // Clip to the legal range.
    juce::AudioBuffer<float> clipped (audio);
    for (int c = 0; c < clipped.getNumChannels(); ++c)
        juce::FloatVectorOperations::clip (clipped.getWritePointer (c), clipped.getReadPointer (c), -1.0f, 1.0f, clipped.getNumSamples());

    if (! writer->writeFromAudioSampleBuffer (clipped, 0, clipped.getNumSamples()))
    {
        error = "Error escribiendo " + file.getFileName();
        return false;
    }
    return true;
}
} // namespace sb
