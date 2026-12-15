#pragma once

#include <array>
#include <atomic>
#include <memory>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "DSP/AnalyzerFifo.h"
#include "DSP/Crossover.h"
#include "DSP/Saturation.h"

namespace kiln
{
constexpr int kMaxBands = 5;
constexpr int kMaxCrossovers = kMaxBands - 1;
constexpr float kMinFreq = 20.0f;
constexpr float kMaxFreq = 20000.0f;
constexpr float kMaxDriveDb = AutoGainTable::maxDriveDb;

namespace IDs
{
    inline const juce::String numBands     { "numBands" };
    inline const juce::String inGain       { "inGain" };
    inline const juce::String outGain      { "outGain" };
    inline const juce::String mix          { "mix" };
    inline const juce::String oversampling { "oversampling" };
    inline const juce::String autoGain     { "autoGain" };

    inline juce::String xover (int index)                 { return "xover" + juce::String (index + 1); }
    inline juce::String band (int band, const char* name) { return "b" + juce::String (band + 1) + "_" + name; }

    // Per-band parameter names
    inline constexpr const char* drive  = "drive";
    inline constexpr const char* type   = "type";
    inline constexpr const char* bmix   = "mix";
    inline constexpr const char* level  = "level";
    inline constexpr const char* solo   = "solo";
    inline constexpr const char* mute   = "mute";
    inline constexpr const char* bypass = "bypass";

    inline const std::array<const char*, 7> allBandParams { drive, type, bmix, level, solo, mute, bypass };
}
} // namespace kiln

//==============================================================================
class KilnAudioProcessor final : public juce::AudioProcessor
{
public:
    KilnAudioProcessor();
    ~KilnAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    juce::AudioProcessorValueTreeState apvts;

    // Analyzer taps (read by the editor)
    kiln::AnalyzerFifo preFifo, postFifo;
    std::atomic<double> analyzerSampleRate { 44100.0 };

private:
    void updateOversampling (bool force);
    void processBands (juce::dsp::AudioBlock<float>& block);

    struct BandParams
    {
        std::atomic<float>* drive = nullptr;
        std::atomic<float>* type = nullptr;
        std::atomic<float>* mix = nullptr;
        std::atomic<float>* level = nullptr;
        std::atomic<float>* solo = nullptr;
        std::atomic<float>* mute = nullptr;
        std::atomic<float>* bypass = nullptr;
    };

    struct BandState
    {
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> driveGain { 1.0f };
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> makeup { 1.0f };
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> level { 1.0f };
        juce::SmoothedValue<float> mix { 1.0f };
        juce::SmoothedValue<float> active { 1.0f }; // solo / mute gate

        int type = 0, prevType = 0;
        float typeFade = 0.0f; // 1 -> 0 crossfade from prevType to type

        // DC blocker on the saturated signal (asymmetric curves create DC)
        std::array<float, 2> dcX1 {}, dcY1 {};
    };

    std::array<BandParams, kiln::kMaxBands> bandParams {};
    std::array<BandState, kiln::kMaxBands> bands {};
    std::array<std::atomic<float>*, kiln::kMaxCrossovers> xoverParams {};
    std::array<juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative>, kiln::kMaxCrossovers> xoverSmoothers;

    std::atomic<float>* numBandsParam = nullptr;
    std::atomic<float>* inGainParam = nullptr;
    std::atomic<float>* outGainParam = nullptr;
    std::atomic<float>* mixParam = nullptr;
    std::atomic<float>* osParam = nullptr;
    std::atomic<float>* autoGainParam = nullptr;

    kiln::MultibandSplitter<kiln::kMaxBands, 2> splitter;
    std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, 4> oversamplers;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> inGain { 1.0f }, outGain { 1.0f };
    juce::SmoothedValue<float> globalMix { 1.0f }; // runs at the oversampled rate

    double baseSampleRate = 44100.0;
    double osSampleRate = 44100.0;
    float dcCoeff = 0.999f;
    float typeFadeStep = 0.01f;
    int osIndex = -1;
    int lastNumBands = -1;
    int maxBlockSize = 512;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KilnAudioProcessor)
};
