#pragma once

#include <array>
#include <cmath>
#include <juce_core/juce_core.h>

namespace kiln
{

enum class SatType : int
{
    Tube = 0,   // asymmetric tanh, adds even harmonics
    Tape,       // smooth algebraic sigmoid, gentle and warm
    Soft,       // cubic soft clipper
    Hard,       // hard clipper
    Fuzz,       // asymmetric exponential, gritty
    Fold,       // sine wavefolder
    count
};

inline const juce::StringArray& satTypeNames()
{
    static const juce::StringArray names { "Tube", "Tape", "Soft", "Hard", "Fuzz", "Fold" };
    return names;
}

/** The static waveshaping curves. All have slope 1 at the origin. */
inline float shape (SatType type, float x) noexcept
{
    switch (type)
    {
        case SatType::Tube:
        {
            constexpr float bias = 0.3f;
            static const float tb = std::tanh (bias);
            static const float norm = 1.0f - tb * tb; // derivative at 0
            return (std::tanh (x + bias) - tb) / norm * 0.8f + 0.2f * std::tanh (x);
        }
        case SatType::Tape:
            return x / std::sqrt (1.0f + x * x);

        case SatType::Soft:
        {
            const float c = juce::jlimit (-1.0f, 1.0f, x / 1.5f);
            return 1.5f * (c - c * c * c / 3.0f);
        }
        case SatType::Hard:
            return juce::jlimit (-1.0f, 1.0f, x);

        case SatType::Fuzz:
            return x >= 0.0f ? 1.0f - std::exp (-x)
                             : -0.6f * (1.0f - std::exp (x / 0.6f));

        case SatType::Fold:
            return std::sin (x);

        case SatType::count:
        default:
            return x;
    }
}

//==============================================================================
/** Auto-gain table: for each curve and drive amount, the gain that brings a
    -10 dBFS sine back to the same RMS it had going in. Computed once.
*/
class AutoGainTable
{
public:
    static constexpr float maxDriveDb = 36.0f;
    static constexpr int stepsPerDb = 2;
    static constexpr int numSteps = (int) maxDriveDb * stepsPerDb + 1;

    static const AutoGainTable& get()
    {
        static const AutoGainTable table;
        return table;
    }

    float lookup (SatType type, float driveDb) const noexcept
    {
        const auto& row = table[(size_t) type];
        const float pos = juce::jlimit (0.0f, (float) (numSteps - 1), driveDb * (float) stepsPerDb);
        const int i0 = (int) pos;
        const int i1 = juce::jmin (i0 + 1, numSteps - 1);
        const float frac = pos - (float) i0;
        return row[(size_t) i0] + frac * (row[(size_t) i1] - row[(size_t) i0]);
    }

private:
    AutoGainTable()
    {
        constexpr float amp = 0.316f; // -10 dBFS
        constexpr int n = 256;

        for (int t = 0; t < (int) SatType::count; ++t)
        {
            for (int s = 0; s < numSteps; ++s)
            {
                const float g = juce::Decibels::decibelsToGain ((float) s / (float) stepsPerDb);
                double sum = 0.0, sumSq = 0.0;

                for (int k = 0; k < n; ++k)
                {
                    const float in = amp * std::sin (juce::MathConstants<float>::twoPi * (float) k / (float) n);
                    const float out = shape ((SatType) t, g * in);
                    sum += out;
                    sumSq += (double) out * out;
                }

                const double mean = sum / n;
                const double rmsOut = std::sqrt (juce::jmax (1.0e-12, sumSq / n - mean * mean));
                const double rmsIn = amp / std::sqrt (2.0);
                table[(size_t) t][(size_t) s] = (float) juce::jlimit (0.05, 2.0, rmsIn / rmsOut);
            }
        }
    }

    std::array<std::array<float, numSteps>, (size_t) SatType::count> table {};
};

} // namespace kiln
