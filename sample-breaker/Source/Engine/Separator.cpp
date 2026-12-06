#include "Separator.h"
#include "Paths.h"

namespace sb
{
juce::String stemFileTag (StemId id)
{
    switch (id)
    {
        case StemId::instrumental: return "Instrumental";
        case StemId::vocals:       return "Vocals";
        case StemId::drums:        return "Drums";
        case StemId::bass:         return "Bass";
        case StemId::other:        return "Other";
    }
    return {};
}

juce::String stemLabel (StemId id)
{
    switch (id)
    {
        case StemId::instrumental: return "Instrumental";
        case StemId::vocals:       return "Voz";
        case StemId::drums:        return juce::String::fromUTF8 ("Batería");
        case StemId::bass:         return "Bajo";
        case StemId::other:        return "Otros";
    }
    return {};
}

namespace
{
    struct Step
    {
        MdxSpec spec;
        juce::String what;   // for the status line
        int shift = 0;
    };

    void subtract (juce::AudioBuffer<float>& dst, const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        dst.makeCopyOf (a);
        for (int c = 0; c < dst.getNumChannels(); ++c)
            dst.addFrom (c, 0, b, c, 0, dst.getNumSamples(), -1.0f);
    }

    void average (juce::AudioBuffer<float>& dst, const juce::AudioBuffer<float>& other)
    {
        for (int c = 0; c < dst.getNumChannels(); ++c)
        {
            dst.addFrom (c, 0, other, c, 0, dst.getNumSamples());
            dst.applyGain (c, 0, dst.getNumSamples(), 0.5f);
        }
    }
}

bool Separator::run (const juce::AudioBuffer<float>& mix, const SeparationSettings& settings,
                     std::vector<Stem>& stems, const StatusFn& status, juce::String& error, bool* usedGpu)
{
    stems.clear();
    const bool hq = settings.quality == Quality::high;
    const bool four = settings.numStems == 4;

    // Half a model chunk: shifting by this hides chunk-boundary artifacts when averaged.
    const int shiftKuie = MdxModel::hop * 128;

    // ---- plan ----
    std::vector<Step> plan;
    plan.push_back ({ MdxSpec::kimVocal2(), "voz" });
    if (hq)
        plan.push_back ({ MdxSpec::vocFT(), juce::String::fromUTF8 ("voz (2ª pasada)") });
    if (! four && hq)
        plan.push_back ({ MdxSpec::instHQ3(), "instrumental" });
    if (four)
    {
        plan.push_back ({ MdxSpec::drums(), juce::String::fromUTF8 ("batería") });
        if (hq) plan.push_back ({ MdxSpec::drums(), juce::String::fromUTF8 ("batería (2ª pasada)"), shiftKuie });
        plan.push_back ({ MdxSpec::bass(), "bajo" });
        if (hq) plan.push_back ({ MdxSpec::bass(), juce::String::fromUTF8 ("bajo (2ª pasada)"), shiftKuie });
    }

    float totalCost = 0.0f;
    for (auto& s : plan)
        totalCost += s.spec.relativeCost;

    float done = 0.0f;
    size_t stepIndex = 0;
    bool anyGpu = false;

    auto runStep = [&] (const juce::AudioBuffer<float>& input, juce::AudioBuffer<float>& out) -> bool
    {
        const auto& step = plan[stepIndex];
        const auto label = juce::String::fromUTF8 ("Separando pistas — ") + step.what
                         + " (" + juce::String ((int) stepIndex + 1) + "/" + juce::String ((int) plan.size()) + ")";
        const float span = step.spec.relativeCost / totalCost;

        if (status && ! status (done, label))
        {
            error = "cancelled";
            return false;
        }

        MdxModel model;
        if (! model.open (Paths::modelsDir().getChildFile (step.spec.fileName), step.spec, settings.preferGpu, error))
            return false;
        anyGpu = anyGpu || model.isUsingGpu();

        auto progress = [&] (float f) { return status ? status (done + span * f, label) : true; };
        if (! model.process (input, out, progress, error, step.shift))
            return false;

        done += span;
        ++stepIndex;
        return true;
    };

    // ---- vocals ----
    juce::AudioBuffer<float> vocals;
    if (! runStep (mix, vocals))
        return false;

    if (hq)
    {
        juce::AudioBuffer<float> v2;
        if (! runStep (mix, v2))
            return false;
        average (vocals, v2);
    }

    juce::AudioBuffer<float> instrumental;
    subtract (instrumental, mix, vocals);

    if (! four)
    {
        if (hq)
        {
            juce::AudioBuffer<float> inst2;
            if (! runStep (mix, inst2))
                return false;
            average (instrumental, inst2);
        }

        stems.push_back ({ StemId::instrumental, std::move (instrumental) });
        stems.push_back ({ StemId::vocals, std::move (vocals) });
    }
    else
    {
        // Drums and bass are extracted from the instrumental, so there is no vocal bleed.
        juce::AudioBuffer<float> drums, bass;
        if (! runStep (instrumental, drums))
            return false;
        if (hq)
        {
            juce::AudioBuffer<float> d2;
            if (! runStep (instrumental, d2))
                return false;
            average (drums, d2);
        }

        if (! runStep (instrumental, bass))
            return false;
        if (hq)
        {
            juce::AudioBuffer<float> b2;
            if (! runStep (instrumental, b2))
                return false;
            average (bass, b2);
        }

        juce::AudioBuffer<float> other;
        subtract (other, instrumental, drums);
        for (int c = 0; c < 2; ++c)
            other.addFrom (c, 0, bass, c, 0, other.getNumSamples(), -1.0f);

        stems.push_back ({ StemId::drums, std::move (drums) });
        stems.push_back ({ StemId::bass, std::move (bass) });
        stems.push_back ({ StemId::other, std::move (other) });
        stems.push_back ({ StemId::vocals, std::move (vocals) });
    }

    if (usedGpu != nullptr)
        *usedGpu = anyGpu;
    if (status)
        status (1.0f, "Separando pistas");
    return true;
}
} // namespace sb
