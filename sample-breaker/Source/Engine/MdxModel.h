#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <functional>
#include <complex>
#include <vector>
#include "OrtRuntime.h"

namespace sb
{
/** Parameters of an MDX-Net model (spectrogram in, spectrogram out). */
struct MdxSpec
{
    juce::String fileName;
    int nfft = 7680;
    int dimF = 3072;
    int dimT = 256;
    float compensate = 1.0f;
    float relativeCost = 1.0f;   // used to weight progress

    static MdxSpec kimVocal2()   { return { "Kim_Vocal_2.onnx",           7680, 3072, 256, 1.009f, 1.0f }; }
    static MdxSpec vocFT()       { return { "UVR-MDX-NET-Voc_FT.onnx",    7680, 3072, 256, 1.013f, 1.0f }; }
    static MdxSpec instHQ3()     { return { "UVR-MDX-NET-Inst_HQ_3.onnx", 6144, 3072, 256, 1.022f, 1.0f }; }
    static MdxSpec drums()       { return { "kuielab_a_drums.onnx",       4096, 2048, 512, 1.0f,   0.5f }; }
    static MdxSpec bass()        { return { "kuielab_a_bass.onnx",        16384, 2048, 512, 1.0f,  0.5f }; }
};

/** Progress callback: fraction in [0,1]. Return false to cancel. */
using ProgressFn = std::function<bool (float)>;

/** One loaded MDX-Net model running on ONNX Runtime (GPU via DirectML when available). */
class MdxModel
{
public:
    MdxModel() = default;
    ~MdxModel();

    /** Loads the model. Tries the GPU first if preferGpu, then falls back to CPU. */
    bool open (const juce::File& modelFile, const MdxSpec& spec, bool preferGpu, juce::String& error);

    /** Separates a 44.1 kHz stereo signal. output gets the same size as input.
        shiftSamples > 0 runs the model on a time-shifted copy (used for averaging). */
    bool process (const juce::AudioBuffer<float>& input, juce::AudioBuffer<float>& output,
                  const ProgressFn& progress, juce::String& error, int shiftSamples = 0);

    bool isUsingGpu() const noexcept { return usingGpu; }

    static constexpr int hop = 1024;

private:
    bool createSession (const juce::File& file, bool gpu, juce::String& error);
    bool runChunk (const float* left, const float* right, float* outLeft, float* outRight, juce::String& error);

    MdxSpec spec;
    juce::File modelPath;
    OrtSessionPtr session;
    OrtMemoryInfoPtr memInfo;
    std::string inputName = "input", outputName = "output";
    bool usingGpu = false;

    // scratch
    std::vector<float> window, frame, tensorIn, tensorOut;
    std::vector<std::complex<float>> spectrum;
    std::vector<float> padded, ola, olaNorm;
};
} // namespace sb
