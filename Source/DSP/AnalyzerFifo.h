#pragma once

#include <vector>
#include <juce_core/juce_core.h>

namespace kiln
{

/** Lock-free single-producer / single-consumer FIFO that carries a mono mix of
    the audio from the audio thread to the analyzer on the message thread.
    If the UI is closed or slow, new samples are simply dropped.
*/
class AnalyzerFifo
{
public:
    AnalyzerFifo() : data ((size_t) capacity, 0.0f) {}

    void push (const float* const* channels, int numChannels, int numSamples) noexcept
    {
        if (numChannels <= 0 || numSamples <= 0)
            return;

        const auto scope = fifo.write (juce::jmin (numSamples, fifo.getFreeSpace()));
        const float scale = 1.0f / (float) numChannels;

        int srcIndex = 0;
        scope.forEach ([&] (int destIndex)
        {
            float sum = 0.0f;
            for (int ch = 0; ch < numChannels; ++ch)
                sum += channels[ch][srcIndex];
            data[(size_t) destIndex] = sum * scale;
            ++srcIndex;
        });
    }

    int pull (float* dest, int maxSamples) noexcept
    {
        const auto scope = fifo.read (juce::jmin (maxSamples, fifo.getNumReady()));
        int i = 0;
        scope.forEach ([&] (int index) { dest[i++] = data[(size_t) index]; });
        return i;
    }

private:
    static constexpr int capacity = 1 << 15;
    juce::AbstractFifo fifo { capacity };
    std::vector<float> data;
};

} // namespace kiln
