// Offline checks for the Kiln DSP. Build with -DKILN_BUILD_TESTS=ON.
#include "PluginProcessor.h"
#include <cstdio>

using namespace kiln;

static void setParam (KilnAudioProcessor& p, const juce::String& id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

// Returns output/input RMS ratio in dB for a sine at `freq`, after settling.
static float sineGainDb (KilnAudioProcessor& p, float freq, double sr, float amp, bool& finite, float& peak)
{
    const int block = 512;
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    double phase = 0.0;
    double inSq = 0.0, outSq = 0.0;
    finite = true;
    peak = 0.0f;

    for (int b = 0; b < 200; ++b)
    {
        double blockIn = 0.0;
        for (int i = 0; i < block; ++i)
        {
            const float x = amp * (float) std::sin (phase);
            phase += juce::MathConstants<double>::twoPi * freq / sr;
            buf.setSample (0, i, x);
            buf.setSample (1, i, x);
            blockIn += (double) x * x;
        }
        p.processBlock (buf, midi);
        if (b >= 100)
        {
            inSq += blockIn;
            for (int i = 0; i < block; ++i)
            {
                const float y = buf.getSample (0, i);
                if (! std::isfinite (y)) finite = false;
                peak = juce::jmax (peak, std::abs (y));
                outSq += (double) y * y;
            }
        }
    }
    return (float) (10.0 * std::log10 (outSq / inSq));
}

static int snapshot (const juce::File& out)
{
    KilnAudioProcessor p;
    setParam (p, IDs::numBands, 4.0f);
    setParam (p, IDs::xover (0), 150.0f);
    setParam (p, IDs::xover (1), 1200.0f);
    setParam (p, IDs::xover (2), 6000.0f);
    const float drives[] = { 10.0f, 18.0f, 6.0f, 24.0f };
    const int types[] = { 0, 1, 2, 4 };
    for (int b = 0; b < 4; ++b)
    {
        setParam (p, IDs::band (b, IDs::drive), drives[b]);
        setParam (p, IDs::band (b, IDs::type), (float) types[b]);
    }
    setParam (p, IDs::band (2, IDs::bmix), 60.0f);
    p.prepareToPlay (48000.0, 512);

    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    ed->setSize (1000, 640);

    juce::Random rng (1);
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    float b0 = 0, b1 = 0, b2 = 0;
    for (int frame = 0; frame < 60; ++frame)
    {
        for (int k = 0; k < 2; ++k)
        {
            for (int i = 0; i < 512; ++i)
            {
                // Roughly pink noise
                const float w = rng.nextFloat() * 2.0f - 1.0f;
                b0 = 0.99765f * b0 + w * 0.0990460f;
                b1 = 0.96300f * b1 + w * 0.2965164f;
                b2 = 0.57000f * b2 + w * 1.0526913f;
                const float x = 0.12f * (b0 + b1 + b2 + w * 0.1848f);
                buf.setSample (0, i, x);
                buf.setSample (1, i, x);
            }
            p.processBlock (buf, midi);
        }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (17);
    }

    const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
    out.deleteFile();
    juce::FileOutputStream os (out);
    return juce::PNGImageFormat().writeImageToStream (img, os) ? 0 : 1;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc > 2 && juce::String (argv[1]) == "--snapshot")
        return snapshot (juce::File (juce::String (argv[2])));

    int failures = 0;
    const double sr = 48000.0;

    for (int os = 0; os < 4; ++os)
    {
        for (int nb = 1; nb <= kMaxBands; ++nb)
        {
            KilnAudioProcessor p;
            setParam (p, IDs::oversampling, (float) os);
            setParam (p, IDs::numBands, (float) nb);
            for (int b = 0; b < kMaxBands; ++b)
                setParam (p, IDs::band (b, IDs::bmix), 0.0f); // dry bands: crossover must sum flat
            p.prepareToPlay (sr, 512);

            float worst = 0.0f;
            for (float f : { 30.0f, 100.0f, 199.0f, 200.0f, 201.0f, 700.0f, 2500.0f, 4000.0f, 6000.0f, 9000.0f, 12000.0f, 16000.0f })
            {
                bool finite; float peak;
                const float g = sineGainDb (p, f, sr, 0.5f, finite, peak);
                worst = juce::jmax (worst, std::abs (g));
                if (! finite) { std::printf ("NaN/Inf os=%d nb=%d f=%.0f\n", os, nb, f); ++failures; }
            }
            const bool ok = worst < 0.25f;
            if (! ok) ++failures;
            std::printf ("[%s] flat sum   os=%dx bands=%d  worst deviation %.3f dB  latency %d\n",
                         ok ? "ok" : "FAIL", 1 << os, nb, worst, p.getLatencySamples());
        }
    }

    // Global mix at 50% with clean bands: must not comb-filter at the crossovers.
    for (int os = 0; os < 4; os += 2)
    {
        KilnAudioProcessor p;
        setParam (p, IDs::oversampling, (float) os);
        setParam (p, IDs::numBands, 5.0f);
        setParam (p, IDs::mix, 50.0f);
        for (int b = 0; b < kMaxBands; ++b)
            setParam (p, IDs::band (b, IDs::drive), 0.0f);
        p.prepareToPlay (sr, 512);
        float worst = 0.0f;
        for (float f : { 200.0f, 2500.0f, 6000.0f, 12000.0f, 1000.0f })
        {
            bool finite; float peak;
            worst = juce::jmax (worst, std::abs (sineGainDb (p, f, sr, 0.02f, finite, peak)));
        }
        const bool ok = worst < 0.5f;
        if (! ok) ++failures;
        std::printf ("[%s] 50%% global mix os=%dx  worst deviation %.3f dB\n", ok ? "ok" : "FAIL", 1 << os, worst);
    }

    // Heavy drive on every type: output must stay finite and bounded.
    for (int t = 0; t < (int) SatType::count; ++t)
    {
        KilnAudioProcessor p;
        setParam (p, IDs::numBands, 5.0f);
        for (int b = 0; b < kMaxBands; ++b)
        {
            setParam (p, IDs::band (b, IDs::type), (float) t);
            setParam (p, IDs::band (b, IDs::drive), 36.0f);
        }
        p.prepareToPlay (sr, 512);
        bool finite; float peak;
        const float g = sineGainDb (p, 440.0f, sr, 0.316f, finite, peak);
        const bool ok = finite && peak < 4.0f;
        if (! ok) ++failures;
        std::printf ("[%s] %-5s @36 dB drive, auto gain: level change %+.1f dB, peak %.2f\n",
                     ok ? "ok" : "FAIL", satTypeNames()[t].toRawUTF8(), g, peak);
    }

    std::printf ("%s (%d failures)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}
