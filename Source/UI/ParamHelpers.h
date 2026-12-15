#pragma once

#include <vector>
#include "PluginProcessor.h"

namespace kiln
{

/** Message-thread helpers for reading and writing parameters from the UI,
    including the band add/remove operations that reshuffle several params. */
struct ParamHelpers
{
    using APVTS = juce::AudioProcessorValueTreeState;

    static juce::RangedAudioParameter& param (APVTS& s, const juce::String& id)
    {
        auto* p = s.getParameter (id);
        jassert (p != nullptr);
        return *p;
    }

    static float get (APVTS& s, const juce::String& id)
    {
        return s.getRawParameterValue (id)->load();
    }

    static void set (APVTS& s, const juce::String& id, float plainValue)
    {
        auto& p = param (s, id);
        p.beginChangeGesture();
        p.setValueNotifyingHost (p.convertTo0to1 (plainValue));
        p.endChangeGesture();
    }

    /** Sets a value during a drag; call beginChangeGesture/endChangeGesture around it. */
    static void setDuringGesture (APVTS& s, const juce::String& id, float plainValue)
    {
        auto& p = param (s, id);
        p.setValueNotifyingHost (p.convertTo0to1 (plainValue));
    }

    static int numBands (APVTS& s)
    {
        return juce::jlimit (1, kMaxBands, (int) std::lround (get (s, IDs::numBands)));
    }

    static std::vector<float> activeCrossovers (APVTS& s)
    {
        std::vector<float> xs;
        for (int i = 0; i < numBands (s) - 1; ++i)
            xs.push_back (get (s, IDs::xover (i)));
        return xs;
    }

    static void copyBand (APVTS& s, int from, int to)
    {
        for (auto* name : IDs::allBandParams)
            set (s, IDs::band (to, name), get (s, IDs::band (from, name)));
    }

    static void resetBand (APVTS& s, int band)
    {
        for (auto* name : IDs::allBandParams)
        {
            auto& p = param (s, IDs::band (band, name));
            p.beginChangeGesture();
            p.setValueNotifyingHost (p.getDefaultValue());
            p.endChangeGesture();
        }
    }

    /** Minimum ratio between neighbouring crossovers (about 1/6 octave). */
    static constexpr float minRatio = 1.12f;

    /** Splits the band under `freq` in two. Returns the index of the new band, or -1. */
    static int addBand (APVTS& s, float freq)
    {
        const int n = numBands (s);
        if (n >= kMaxBands)
            return -1;

        auto xs = activeCrossovers (s);
        int k = 0;
        while (k < (int) xs.size() && xs[(size_t) k] < freq)
            ++k;

        const float lower = k == 0 ? kMinFreq : xs[(size_t) k - 1];
        const float upper = k == n - 1 ? kMaxFreq : xs[(size_t) k];
        if (freq < lower * minRatio || freq > upper / minRatio)
            return -1;

        xs.insert (xs.begin() + k, freq);

        for (int i = n; i > k; --i)
            copyBand (s, i - 1, i);

        for (int i = 0; i < (int) xs.size(); ++i)
            set (s, IDs::xover (i), xs[(size_t) i]);

        set (s, IDs::numBands, (float) (n + 1));
        return k + 1;
    }

    /** Removes a band, letting its neighbour take over its range. */
    static void removeBand (APVTS& s, int band)
    {
        const int n = numBands (s);
        if (n <= 1 || band < 0 || band >= n)
            return;

        auto xs = activeCrossovers (s);

        if (band < n - 1)
        {
            xs.erase (xs.begin() + band);
            for (int i = band; i < n - 1; ++i)
                copyBand (s, i + 1, i);
        }
        else
        {
            xs.erase (xs.begin() + band - 1);
        }

        set (s, IDs::numBands, (float) (n - 1));

        for (int i = 0; i < (int) xs.size(); ++i)
            set (s, IDs::xover (i), xs[(size_t) i]);

        resetBand (s, n - 1); // the now-unused slot goes back to defaults
    }

    static juce::String formatFreq (float hz)
    {
        if (hz >= 1000.0f)
            return juce::String (hz / 1000.0f, hz >= 10000.0f ? 1 : 2) + " kHz";
        return juce::String (juce::roundToInt (hz)) + " Hz";
    }
};

} // namespace kiln
