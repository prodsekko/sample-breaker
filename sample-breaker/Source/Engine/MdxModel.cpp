#include "MdxModel.h"
#include <pocketfft_hdronly.h>
#include <cmath>

namespace sb
{
MdxModel::~MdxModel()
{
    session.reset();
    memInfo.reset();
}

bool MdxModel::createSession (const juce::File& file, bool gpu, juce::String& error)
{
    auto& rt = OrtRuntime::get();
    auto* api = rt.api();

    OrtSessionOptionsPtr opts;
    if (! rt.check (api->CreateSessionOptions (opts.out()), error))
        return false;

    rt.check (api->SetSessionGraphOptimizationLevel (opts.get(), ORT_ENABLE_ALL), error);

    if (gpu)
    {
        // DirectML requirements.
        rt.check (api->DisableMemPattern (opts.get()), error);
        rt.check (api->SetSessionExecutionMode (opts.get(), ORT_SEQUENTIAL), error);
        if (! rt.check (rt.appendDml (opts.get(), 0), error))
            return false;
    }
    else
    {
        const int threads = juce::jmax (1, juce::SystemStats::getNumPhysicalCpus());
        rt.check (api->SetIntraOpNumThreads (opts.get(), threads), error);
    }

    const juce::String pathString = file.getFullPathName();   // must outlive `path`
   #if JUCE_WINDOWS
    const ORTCHAR_T* path = pathString.toWideCharPointer();
   #else
    const ORTCHAR_T* path = pathString.toRawUTF8();
   #endif

    OrtSessionPtr newSession;
    if (! rt.check (api->CreateSession (rt.env(), path, opts.get(), newSession.out()), error))
        return false;

    // Input / output names.
    OrtAllocator* alloc = nullptr;
    if (rt.check (api->GetAllocatorWithDefaultOptions (&alloc), error))
    {
        char* name = nullptr;
        if (rt.check (api->SessionGetInputName (newSession.get(), 0, alloc, &name), error) && name != nullptr)
        {
            inputName = name;
            api->AllocatorFree (alloc, name);
        }
        name = nullptr;
        if (rt.check (api->SessionGetOutputName (newSession.get(), 0, alloc, &name), error) && name != nullptr)
        {
            outputName = name;
            api->AllocatorFree (alloc, name);
        }
    }

    session = std::move (newSession);
    usingGpu = gpu;
    error.clear();
    return true;
}

bool MdxModel::open (const juce::File& modelFile, const MdxSpec& s, bool preferGpu, juce::String& error)
{
    spec = s;
    modelPath = modelFile;

    if (! modelFile.existsAsFile())
    {
        error = "Falta el modelo " + modelFile.getFileName() + ". Reinstala Sample-Breaker.";
        return false;
    }

    auto& rt = OrtRuntime::get();
    if (! rt.ensureLoaded (error))
        return false;

    if (! rt.check (rt.api()->CreateCpuMemoryInfo (OrtArenaAllocator, OrtMemTypeDefault, memInfo.out()), error))
        return false;

    bool ok = false;
    if (preferGpu && rt.gpuAvailable())
    {
        juce::String gpuError;
        ok = createSession (modelFile, true, gpuError);
        if (! ok)
            DBG ("DirectML no disponible: " << gpuError);
    }
    if (! ok)
        ok = createSession (modelFile, false, error);
    if (! ok)
        return false;

    // Periodic Hann window (torch.hann_window default).
    window.resize ((size_t) spec.nfft);
    for (int i = 0; i < spec.nfft; ++i)
        window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) spec.nfft);

    const int chunk = hop * (spec.dimT - 1);
    const int bins = spec.nfft / 2 + 1;

    frame.assign ((size_t) spec.dimT * (size_t) spec.nfft, 0.0f);
    spectrum.assign ((size_t) spec.dimT * (size_t) bins, {});
    tensorIn.assign ((size_t) 4 * (size_t) spec.dimF * (size_t) spec.dimT, 0.0f);
    tensorOut.assign (tensorIn.size(), 0.0f);
    padded.assign ((size_t) (chunk + spec.nfft), 0.0f);
    ola.assign ((size_t) (chunk + spec.nfft), 0.0f);

    // Overlap-add normalisation (sum of squared windows) - identical for every chunk.
    olaNorm.assign ((size_t) (chunk + spec.nfft), 0.0f);
    for (int t = 0; t < spec.dimT; ++t)
        for (int k = 0; k < spec.nfft; ++k)
            olaNorm[(size_t) (t * hop + k)] += window[(size_t) k] * window[(size_t) k];

    return true;
}

bool MdxModel::runChunk (const float* left, const float* right, float* outLeft, float* outRight, juce::String& error)
{
    const int nfft = spec.nfft, dimF = spec.dimF, dimT = spec.dimT;
    const int bins = nfft / 2 + 1;
    const int chunk = hop * (dimT - 1);
    const int pad = nfft / 2;
    const size_t plane = (size_t) dimF * (size_t) dimT;

    const pocketfft::shape_t shape { (size_t) dimT, (size_t) nfft };
    const pocketfft::stride_t strideR { (ptrdiff_t) (sizeof (float) * (size_t) nfft), (ptrdiff_t) sizeof (float) };
    const pocketfft::stride_t strideC { (ptrdiff_t) (sizeof (std::complex<float>) * (size_t) bins), (ptrdiff_t) sizeof (std::complex<float>) };
    const pocketfft::shape_t axes { 1 };

    // ---- STFT (center=True, reflect padding) ----
    const float* chans[2] = { left, right };
    for (int c = 0; c < 2; ++c)
    {
        const float* x = chans[c];
        for (int j = 0; j < pad; ++j)
            padded[(size_t) j] = x[pad - j];
        std::copy (x, x + chunk, padded.begin() + pad);
        for (int j = 0; j < pad; ++j)
            padded[(size_t) (pad + chunk + j)] = x[chunk - 2 - j];

        for (int t = 0; t < dimT; ++t)
        {
            const float* src = padded.data() + (size_t) t * hop;
            float* dst = frame.data() + (size_t) t * (size_t) nfft;
            for (int k = 0; k < nfft; ++k)
                dst[k] = src[k] * window[(size_t) k];
        }

        pocketfft::r2c (shape, strideR, strideC, axes, pocketfft::FORWARD, frame.data(), spectrum.data(), 1.0f);

        float* re = tensorIn.data() + (size_t) (2 * c) * plane;
        float* im = tensorIn.data() + (size_t) (2 * c + 1) * plane;
        for (int t = 0; t < dimT; ++t)
        {
            const std::complex<float>* row = spectrum.data() + (size_t) t * (size_t) bins;
            for (int f = 0; f < dimF; ++f)
            {
                re[(size_t) f * dimT + t] = row[f].real();
                im[(size_t) f * dimT + t] = row[f].imag();
            }
        }
    }

    // ---- Inference ----
    auto& rt = OrtRuntime::get();
    auto* api = rt.api();
    const int64_t dims[4] = { 1, 4, dimF, dimT };

    OrtValuePtr inValue;
    if (! rt.check (api->CreateTensorWithDataAsOrtValue (memInfo.get(), tensorIn.data(), tensorIn.size() * sizeof (float),
                                                          dims, 4, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, inValue.out()), error))
        return false;

    const char* inNames[]  = { inputName.c_str() };
    const char* outNames[] = { outputName.c_str() };
    OrtValue* inputs[] = { inValue.get() };
    OrtValuePtr outValue;

    if (! rt.check (api->Run (session.get(), nullptr, inNames, inputs, 1, outNames, 1, outValue.out()), error))
        return false;

    float* outData = nullptr;
    if (! rt.check (api->GetTensorMutableData (outValue.get(), (void**) &outData), error) || outData == nullptr)
        return false;

    // ---- iSTFT ----
    float* outs[2] = { outLeft, outRight };
    for (int c = 0; c < 2; ++c)
    {
        const float* re = outData + (size_t) (2 * c) * plane;
        const float* im = outData + (size_t) (2 * c + 1) * plane;
        for (int t = 0; t < dimT; ++t)
        {
            std::complex<float>* row = spectrum.data() + (size_t) t * (size_t) bins;
            for (int f = 0; f < dimF; ++f)
                row[f] = { re[(size_t) f * dimT + t], im[(size_t) f * dimT + t] };
            for (int f = dimF; f < bins; ++f)
                row[f] = {};
        }

        pocketfft::c2r (shape, strideC, strideR, axes, pocketfft::BACKWARD, spectrum.data(), frame.data(), 1.0f / (float) nfft);

        std::fill (ola.begin(), ola.end(), 0.0f);
        for (int t = 0; t < dimT; ++t)
        {
            const float* src = frame.data() + (size_t) t * (size_t) nfft;
            float* dst = ola.data() + (size_t) t * hop;
            for (int k = 0; k < nfft; ++k)
                dst[k] += src[k] * window[(size_t) k];
        }

        // padded-domain index = pad + chunk-index; keep chunk indices [pad, chunk - pad)
        float* out = outs[c];
        const int gen = chunk - 2 * pad;
        for (int j = 0; j < gen; ++j)
        {
            const size_t idx = (size_t) (2 * pad + j);
            out[j] = ola[idx] / juce::jmax (1.0e-8f, olaNorm[idx]) * spec.compensate;
        }
    }
    return true;
}

bool MdxModel::process (const juce::AudioBuffer<float>& input, juce::AudioBuffer<float>& output,
                        const ProgressFn& progress, juce::String& error, int shiftSamples)
{
    jassert (input.getNumChannels() == 2);
    const int n = input.getNumSamples();
    const int chunk = hop * (spec.dimT - 1);
    const int trim = spec.nfft / 2;
    const int gen = chunk - 2 * trim;
    const int shifted = n + shiftSamples;
    const int pad = gen - shifted % gen;
    const int total = shifted + pad;              // multiple of gen
    const int mixLen = total + 2 * trim;

    juce::AudioBuffer<float> mixture (2, mixLen);
    mixture.clear();
    for (int c = 0; c < 2; ++c)
        mixture.copyFrom (c, trim + shiftSamples, input, c, 0, n);

    juce::AudioBuffer<float> result (2, total);
    const int numChunks = total / gen;

    for (int i = 0, k = 0; i < total; i += gen, ++k)
    {
        bool ok = runChunk (mixture.getReadPointer (0, i), mixture.getReadPointer (1, i),
                            result.getWritePointer (0, i), result.getWritePointer (1, i), error);

        if (! ok && usingGpu)
        {
            // The GPU failed mid-way (driver issue, out of memory...): continue on CPU.
            DBG ("Fallo en GPU, usando CPU: " << error);
            juce::String cpuError;
            if (createSession (modelPath, false, cpuError))
                ok = runChunk (mixture.getReadPointer (0, i), mixture.getReadPointer (1, i),
                               result.getWritePointer (0, i), result.getWritePointer (1, i), error);
        }
        if (! ok)
            return false;

        if (progress && ! progress ((float) (k + 1) / (float) numChunks))
        {
            error = "cancelled";
            return false;
        }
    }

    output.setSize (2, n, false, false, true);
    for (int c = 0; c < 2; ++c)
        output.copyFrom (c, 0, result, c, shiftSamples, n);
    return true;
}
} // namespace sb
