#include "AudioAnalysis.h"
#include <pocketfft_hdronly.h>
#include <algorithm>
#include <numeric>
#include <cmath>

namespace sb
{
// ---------------------------------------------------------------------------
// Names
// ---------------------------------------------------------------------------
juce::String AudioAnalysis::noteName (int pc, bool minor)
{
    static const char* majorNames[] = { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    static const char* minorNames[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B" };
    pc = ((pc % 12) + 12) % 12;
    return minor ? minorNames[pc] : majorNames[pc];
}

juce::String KeyInfo::longName() const  { return AudioAnalysis::noteName (tonic, minor) + (minor ? " minor" : " major"); }
juce::String KeyInfo::shortName() const { return AudioAnalysis::noteName (tonic, minor) + (minor ? "m" : ""); }

juce::String KeyInfo::camelot() const
{
    int n = ((tonic * 7) % 12 + (minor ? 5 : 8)) % 12;
    if (n == 0) n = 12;
    return juce::String (n) + (minor ? "A" : "B");
}

namespace
{
    std::vector<float> toMono (const juce::AudioBuffer<float>& audio, int decimate)
    {
        const int n = audio.getNumSamples() / decimate;
        std::vector<float> mono ((size_t) n, 0.0f);
        const int chans = audio.getNumChannels();
        for (int c = 0; c < chans; ++c)
        {
            const float* x = audio.getReadPointer (c);
            for (int i = 0; i < n; ++i)
            {
                float s = 0;
                for (int k = 0; k < decimate; ++k)
                    s += x[i * decimate + k];
                mono[(size_t) i] += s / (float) (decimate * chans);
            }
        }
        return mono;
    }

    /** Magnitude spectrogram, frames x bins. */
    std::vector<float> magnitudes (const std::vector<float>& x, int nfft, int hop, int& numFrames, int maxBin)
    {
        const int bins = nfft / 2 + 1;
        maxBin = std::min (maxBin, bins);
        numFrames = x.size() > (size_t) nfft ? (int) ((x.size() - (size_t) nfft) / (size_t) hop) + 1 : 0;
        std::vector<float> mags ((size_t) numFrames * (size_t) maxBin, 0.0f);
        if (numFrames == 0)
            return mags;

        std::vector<float> win ((size_t) nfft);
        for (int i = 0; i < nfft; ++i)
            win[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) nfft);

        const int batch = 64;
        std::vector<float> frames ((size_t) batch * (size_t) nfft);
        std::vector<std::complex<float>> spec ((size_t) batch * (size_t) bins);

        for (int start = 0; start < numFrames; start += batch)
        {
            const int count = std::min (batch, numFrames - start);
            for (int b = 0; b < count; ++b)
            {
                const float* src = x.data() + (size_t) (start + b) * (size_t) hop;
                float* dst = frames.data() + (size_t) b * (size_t) nfft;
                for (int k = 0; k < nfft; ++k)
                    dst[k] = src[k] * win[(size_t) k];
            }
            pocketfft::r2c ({ (size_t) count, (size_t) nfft },
                            { (ptrdiff_t) (sizeof (float) * (size_t) nfft), (ptrdiff_t) sizeof (float) },
                            { (ptrdiff_t) (sizeof (std::complex<float>) * (size_t) bins), (ptrdiff_t) sizeof (std::complex<float>) },
                            { 1 }, pocketfft::FORWARD, frames.data(), spec.data(), 1.0f);
            for (int b = 0; b < count; ++b)
                for (int k = 0; k < maxBin; ++k)
                    mags[(size_t) (start + b) * (size_t) maxBin + (size_t) k] = std::abs (spec[(size_t) b * (size_t) bins + (size_t) k]);
        }
        return mags;
    }

    float interp (const std::vector<float>& v, double pos)
    {
        if (pos < 0) return 0;
        const auto i = (size_t) pos;
        if (i + 1 >= v.size()) return 0;
        const float f = (float) (pos - (double) i);
        return v[i] * (1.0f - f) + v[i + 1] * f;
    }
}

// ---------------------------------------------------------------------------
// Tempo
// ---------------------------------------------------------------------------
double AudioAnalysis::detectTempo (const juce::AudioBuffer<float>& audio, double sampleRate)
{
    const int decim = 4;
    const double sr = sampleRate / decim;              // ~11 kHz
    auto mono = toMono (audio, decim);

    const int nfft = 1024, hop = 128;
    const double fps = sr / hop;                        // ~86 frames per second
    int frames = 0;
    const int maxBin = nfft / 2 + 1;
    auto mags = magnitudes (mono, nfft, hop, frames, maxBin);
    if (frames < (int) (fps * 4))
        return 120.0;

    // Spectral flux on log-compressed magnitudes.
    std::vector<float> onset ((size_t) frames, 0.0f);
    for (auto& m : mags)
        m = std::log1p (100.0f * m);
    for (int t = 1; t < frames; ++t)
    {
        float s = 0;
        const float* a = mags.data() + (size_t) t * maxBin;
        const float* b = a - maxBin;
        for (int k = 1; k < maxBin; ++k)
            s += std::max (0.0f, a[k] - b[k]);
        onset[(size_t) t] = s;
    }

    // Remove the slowly varying part and half-wave rectify.
    {
        const int w = (int) fps;  // 1 s
        std::vector<double> csum ((size_t) frames + 1, 0.0);
        for (int t = 0; t < frames; ++t)
            csum[(size_t) t + 1] = csum[(size_t) t] + onset[(size_t) t];
        std::vector<float> out ((size_t) frames);
        for (int t = 0; t < frames; ++t)
        {
            const int a = std::max (0, t - w / 2), b = std::min (frames, t + w / 2 + 1);
            const double mean = (csum[(size_t) b] - csum[(size_t) a]) / (b - a);
            out[(size_t) t] = std::max (0.0f, onset[(size_t) t] - (float) mean);
        }
        onset.swap (out);
        const float peak = *std::max_element (onset.begin(), onset.end());
        if (peak <= 0)
            return 120.0;
        for (auto& o : onset)
            o /= peak;
    }

    // Autocorrelation over the useful lag range.
    const double minBpm = 60.0, maxBpm = 200.0;
    const int maxLag = (int) std::ceil (60.0 * fps / minBpm * 2.0) + 2;   // room for 2x lag
    std::vector<float> ac ((size_t) maxLag + 1, 0.0f);
    for (int lag = 1; lag <= maxLag; ++lag)
    {
        double s = 0;
        for (int t = lag; t < frames; ++t)
            s += (double) onset[(size_t) t] * onset[(size_t) (t - lag)];
        ac[(size_t) lag] = (float) (s / (frames - lag));
    }

    auto score = [&] (double bpm)
    {
        const double lag = 60.0 * fps / bpm;
        // fundamental + its multiples reward a consistent pulse
        return interp (ac, lag) + 0.5f * interp (ac, 2.0 * lag) + 0.25f * interp (ac, 0.5 * lag);
    };

    auto prior = [] (double bpm)
    {
        const double d = std::log2 (bpm / 115.0) / 0.9;
        return std::exp (-0.5 * d * d);
    };

    double best = 120.0, bestScore = -1;
    for (double bpm = minBpm; bpm <= maxBpm; bpm += 0.25)
    {
        const double s = score (bpm) * prior (bpm);
        if (s > bestScore) { bestScore = s; best = bpm; }
    }

    // Refine with a comb: average onset strength on a beat grid, best phase.
    auto combScore = [&] (double bpm)
    {
        const double period = 60.0 * fps / bpm;
        const int phases = 24;
        double bestPhase = 0;
        for (int p = 0; p < phases; ++p)
        {
            const double offset = period * p / phases;
            double s = 0; int count = 0;
            for (double pos = offset; pos < frames - 1; pos += period, ++count)
                s += interp (onset, pos);
            if (count > 0)
                bestPhase = std::max (bestPhase, s / count);
        }
        return bestPhase;
    };

    double refined = best, refinedScore = -1;
    for (double bpm = best * 0.97; bpm <= best * 1.03; bpm += 0.05)
    {
        const double s = combScore (bpm);
        if (s > refinedScore) { refinedScore = s; refined = bpm; }
    }

    // Most productions use integer tempos: snap when close.
    const double rounded = std::round (refined);
    if (std::abs (refined - rounded) < 0.35)
        refined = rounded;
    return refined;
}

// ---------------------------------------------------------------------------
// Key
// ---------------------------------------------------------------------------
KeyInfo AudioAnalysis::detectKey (const juce::AudioBuffer<float>& audio, double sampleRate)
{
    const int decim = 2;
    const double sr = sampleRate / decim;      // ~22 kHz
    auto mono = toMono (audio, decim);

    const int nfft = 8192, hop = 2048;
    const double binHz = sr / nfft;
    const double fMax = 2100.0;
    const int maxBin = (int) std::ceil (fMax / binHz) + 1;
    int frames = 0;
    auto mags = magnitudes (mono, nfft, hop, frames, maxBin);

    KeyInfo result;
    if (frames < 4)
        return result;

    // Harmonic emphasis: median over time per bin removes drum hits.
    const int half = 4;
    std::vector<float> harm (mags.size());
    std::vector<float> win;
    for (int k = 0; k < maxBin; ++k)
    {
        for (int t = 0; t < frames; ++t)
        {
            win.clear();
            for (int j = std::max (0, t - half); j <= std::min (frames - 1, t + half); ++j)
                win.push_back (mags[(size_t) j * maxBin + (size_t) k]);
            std::nth_element (win.begin(), win.begin() + (long) win.size() / 2, win.end());
            harm[(size_t) t * maxBin + (size_t) k] = win[win.size() / 2];
        }
    }

    // Note-band energies (C2..B6): mean magnitude of the FFT bins inside each semitone,
    // so every note weighs the same regardless of how many bins it spans (CQT-like).
    const int firstNote = 36, lastNote = 95;
    struct Band { int lo, hi, pc; float weight; };
    std::vector<Band> bands;
    for (int note = firstNote; note <= lastNote; ++note)
    {
        const double fLo = 440.0 * std::pow (2.0, (note - 0.5 - 69) / 12.0);
        const double fHi = 440.0 * std::pow (2.0, (note + 0.5 - 69) / 12.0);
        int lo = (int) std::ceil (fLo / binHz), hi = (int) std::ceil (fHi / binHz);   // [lo, hi)
        if (hi <= lo) { lo = (int) std::lround (440.0 * std::pow (2.0, (note - 69) / 12.0) / binHz); hi = lo + 1; }
        if (hi > maxBin) break;
        bands.push_back ({ lo, hi, note % 12, note < 52 ? 2.0f : 1.0f });   // bass notes count double
    }

    const float norm = 2.0f / (float) nfft;
    double chroma[12] = {};
    for (int t = 0; t < frames; ++t)
    {
        const float* h = harm.data() + (size_t) t * maxBin;
        double frameChroma[12] = {};
        double total = 0;
        for (auto& b : bands)
        {
            float sum = 0;
            for (int k = b.lo; k < b.hi; ++k)
                sum += h[k];
            const double v = std::log1p (100.0 * norm * sum / (float) (b.hi - b.lo)) * b.weight;
            frameChroma[b.pc] += v;
            total += v;
        }
        if (total <= 1.0e-9) continue;
        for (int i = 0; i < 12; ++i)
            chroma[i] += frameChroma[i] / total;   // each frame votes equally
    }

    // Krumhansl-Kessler key profiles.
    static const double majorProfile[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static const double minorProfile[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };

    auto correlate = [&] (const double* profile, int tonic)
    {
        double mx = 0, my = 0;
        for (int i = 0; i < 12; ++i) { mx += chroma[(i + tonic) % 12]; my += profile[i]; }
        mx /= 12; my /= 12;
        double sxy = 0, sxx = 0, syy = 0;
        for (int i = 0; i < 12; ++i)
        {
            const double a = chroma[(i + tonic) % 12] - mx, b = profile[i] - my;
            sxy += a * b; sxx += a * a; syy += b * b;
        }
        return sxx > 0 && syy > 0 ? sxy / std::sqrt (sxx * syy) : 0.0;
    };

    double best = -2;
    for (int tonic = 0; tonic < 12; ++tonic)
    {
        const double maj = correlate (majorProfile, tonic);
        const double min = correlate (minorProfile, tonic);
        if (maj > best) { best = maj; result = { tonic, false, (float) maj }; }
        if (min > best) { best = min; result = { tonic, true,  (float) min }; }
    }
    return result;
}

AnalysisResult AudioAnalysis::analyse (const juce::AudioBuffer<float>& forTempo, const juce::AudioBuffer<float>& forKey, double sampleRate)
{
    AnalysisResult r;
    r.bpm = detectTempo (forTempo, sampleRate);
    r.key = detectKey (forKey, sampleRate);
    return r;
}
} // namespace sb
