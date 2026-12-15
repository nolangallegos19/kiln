#pragma once

#include <array>
#include <cmath>
#include <juce_core/juce_core.h>

namespace kiln
{

//==============================================================================
/** Coefficients for a 2nd-order Butterworth TPT state-variable filter.
    Shared by every filter section that sits at the same crossover frequency,
    so moving a crossover only costs one tan() per sample.
*/
struct SvfCoeffs
{
    static constexpr float R2 = 1.41421356237f; // 2 * damping for Butterworth (Q = 1/sqrt 2)
    float g = 0.0f, h = 1.0f;

    void set (float freq, double sampleRate) noexcept
    {
        const auto maxFreq = (float) (sampleRate * 0.49);
        freq = juce::jlimit (10.0f, maxFreq, freq);
        g = std::tan (juce::MathConstants<float>::pi * freq / (float) sampleRate);
        h = 1.0f / (1.0f + R2 * g + g * g);
    }
};

/** State for one TPT SVF section (topology-preserving transform, Zavalishin). */
struct SvfState
{
    float s1 = 0.0f, s2 = 0.0f;

    inline void process (const SvfCoeffs& c, float x, float& lp, float& bp, float& hp) noexcept
    {
        hp = (x - (SvfCoeffs::R2 + c.g) * s1 - s2) * c.h;
        bp = c.g * hp + s1;
        s1 = c.g * hp + bp;
        lp = c.g * bp + s2;
        s2 = c.g * bp + lp;
    }

    /** 2nd-order allpass: lp - R2*bp + hp  ==  x - 2*R2*bp.
        This equals LP4 + HP4 of a Linkwitz-Riley crossover at the same frequency,
        which is what keeps the bands phase-aligned when summed. */
    inline float allpass (const SvfCoeffs& c, float x) noexcept
    {
        float lp, bp, hp;
        process (c, x, lp, bp, hp);
        return x - 2.0f * SvfCoeffs::R2 * bp;
    }

    void reset() noexcept { s1 = s2 = 0.0f; }
};

//==============================================================================
/** Splits a signal into up to MaxBands bands using cascaded 4th-order
    Linkwitz-Riley crossovers, with allpass compensation on the lower bands so
    the bands sum back to a flat-magnitude (allpass) response.
*/
template <int MaxBands, int MaxChannels = 2>
class MultibandSplitter
{
public:
    static constexpr int MaxCrossovers = MaxBands - 1;
    static constexpr size_t nX = (size_t) MaxCrossovers, nB = (size_t) MaxBands, nC = (size_t) MaxChannels;

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        for (int i = 0; i < MaxCrossovers; ++i)
            coeffs[(size_t) i].set (freqs[(size_t) i], sampleRate);
        reset();
    }

    void reset()
    {
        for (auto& ch : channels)
        {
            for (auto& s : ch.stage1)   s.reset();
            for (auto& s : ch.lowStage) s.reset();
            for (auto& s : ch.highStage) s.reset();
            for (auto& row : ch.allpass)
                for (auto& s : row) s.reset();
        }
    }

    void setCrossover (int index, float freq) noexcept
    {
        freqs[(size_t) index] = freq;
        coeffs[(size_t) index].set (freq, sampleRate);
    }

    /** Splits one sample of one channel into numBands outputs. */
    inline void process (int channel, float x, int numBands, float* bandsOut) noexcept
    {
        auto& st = channels[(size_t) channel];
        float rest = x;

        for (int i = 0; i < numBands - 1; ++i)
        {
            const auto& c = coeffs[(size_t) i];
            float lp1, bp1, hp1;
            st.stage1[(size_t) i].process (c, rest, lp1, bp1, hp1);

            float lp2, bp2, hp2;
            st.lowStage[(size_t) i].process (c, lp1, lp2, bp2, hp2);
            const float low = lp2;

            float lp3, bp3, hp3;
            st.highStage[(size_t) i].process (c, hp1, lp3, bp3, hp3);
            const float high = hp3;

            // Bands already split off below this crossover need the same phase
            // shift the upper path just received.
            for (int j = 0; j < i; ++j)
                bandsOut[j] = st.allpass[(size_t) j][(size_t) i].allpass (c, bandsOut[j]);

            bandsOut[i] = low;
            rest = high;
        }

        bandsOut[numBands - 1] = rest;
    }

private:
    struct ChannelState
    {
        std::array<SvfState, nX> stage1 {}, lowStage {}, highStage {};
        std::array<std::array<SvfState, nX>, nB> allpass {};
    };

    double sampleRate = 44100.0;
    std::array<float, nX> freqs {};
    std::array<SvfCoeffs, nX> coeffs {};
    std::array<ChannelState, nC> channels {};
};

} // namespace kiln
