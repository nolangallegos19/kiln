#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace kiln;

namespace
{
    juce::String freqToString (float hz, int)
    {
        if (hz >= 1000.0f)
            return juce::String (hz / 1000.0f, hz >= 10000.0f ? 1 : 2) + " kHz";
        return juce::String (juce::roundToInt (hz)) + " Hz";
    }

    float stringToFreq (const juce::String& text)
    {
        const auto t = text.trim().toLowerCase();
        auto v = t.getFloatValue();
        if (t.endsWith ("k") || t.contains ("khz"))
            v *= 1000.0f;
        return v;
    }

    juce::String dbToString (float db, int)
    {
        return (db > 0.0f ? "+" : "") + juce::String (db, 1) + " dB";
    }

    juce::String percentToString (float p, int) { return juce::String (juce::roundToInt (p)) + "%"; }

    float stringToFloat (const juce::String& text) { return text.trim().getFloatValue(); }

    juce::NormalisableRange<float> logFreqRange()
    {
        // Exact logarithmic mapping between 20 Hz and 20 kHz.
        return { kMinFreq, kMaxFreq,
                 [] (float start, float end, float norm) { return start * std::pow (end / start, norm); },
                 [] (float start, float end, float value) { return std::log (value / start) / std::log (end / start); },
                 [] (float, float, float value) { return value; } };
    }
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout KilnAudioProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto floatAttr = [] (auto toString)
    {
        return AudioParameterFloatAttributes().withStringFromValueFunction (toString)
                                              .withValueFromStringFunction (stringToFloat);
    };

    // Global
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { IDs::numBands, 1 }, "Bands", 1, kMaxBands, 3));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { IDs::inGain, 1 }, "Input",
                                                       NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f,
                                                       floatAttr (dbToString)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { IDs::outGain, 1 }, "Output",
                                                       NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f,
                                                       floatAttr (dbToString)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { IDs::mix, 1 }, "Mix",
                                                       NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
                                                       floatAttr (percentToString)));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { IDs::oversampling, 1 }, "Oversampling",
                                                        StringArray { "Off", "2x", "4x", "8x" }, 2));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { IDs::autoGain, 1 }, "Auto Gain", true));

    // Crossovers
    const std::array<float, kMaxCrossovers> defaultXovers { 200.0f, 2500.0f, 6000.0f, 12000.0f };
    for (int i = 0; i < kMaxCrossovers; ++i)
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { IDs::xover (i), 1 },
                                                           "Crossover " + String (i + 1),
                                                           logFreqRange(), defaultXovers[(size_t) i],
                                                           AudioParameterFloatAttributes()
                                                               .withStringFromValueFunction (freqToString)
                                                               .withValueFromStringFunction (stringToFreq)));

    // Bands
    for (int b = 0; b < kMaxBands; ++b)
    {
        const auto prefix = "Band " + String (b + 1) + " ";
        auto group = std::make_unique<AudioProcessorParameterGroup> ("band" + String (b + 1), prefix.trim(), "|");

        group->addChild (std::make_unique<AudioParameterFloat> (ParameterID { IDs::band (b, IDs::drive), 1 }, prefix + "Drive",
                                                                NormalisableRange<float> (0.0f, kMaxDriveDb, 0.01f), 6.0f,
                                                                floatAttr (dbToString)));
        group->addChild (std::make_unique<AudioParameterChoice> (ParameterID { IDs::band (b, IDs::type), 1 }, prefix + "Type",
                                                                 satTypeNames(), 0));
        group->addChild (std::make_unique<AudioParameterFloat> (ParameterID { IDs::band (b, IDs::bmix), 1 }, prefix + "Mix",
                                                                NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
                                                                floatAttr (percentToString)));
        group->addChild (std::make_unique<AudioParameterFloat> (ParameterID { IDs::band (b, IDs::level), 1 }, prefix + "Level",
                                                                NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f,
                                                                floatAttr (dbToString)));
        group->addChild (std::make_unique<AudioParameterBool> (ParameterID { IDs::band (b, IDs::solo), 1 }, prefix + "Solo", false));
        group->addChild (std::make_unique<AudioParameterBool> (ParameterID { IDs::band (b, IDs::mute), 1 }, prefix + "Mute", false));
        group->addChild (std::make_unique<AudioParameterBool> (ParameterID { IDs::band (b, IDs::bypass), 1 }, prefix + "Bypass", false));

        layout.add (std::move (group));
    }

    return layout;
}

//==============================================================================
KilnAudioProcessor::KilnAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "KILN", createParameterLayout())
{
    numBandsParam = apvts.getRawParameterValue (IDs::numBands);
    inGainParam   = apvts.getRawParameterValue (IDs::inGain);
    outGainParam  = apvts.getRawParameterValue (IDs::outGain);
    mixParam      = apvts.getRawParameterValue (IDs::mix);
    osParam       = apvts.getRawParameterValue (IDs::oversampling);
    autoGainParam = apvts.getRawParameterValue (IDs::autoGain);

    for (int i = 0; i < kMaxCrossovers; ++i)
        xoverParams[(size_t) i] = apvts.getRawParameterValue (IDs::xover (i));

    for (int b = 0; b < kMaxBands; ++b)
    {
        auto& p = bandParams[(size_t) b];
        p.drive  = apvts.getRawParameterValue (IDs::band (b, IDs::drive));
        p.type   = apvts.getRawParameterValue (IDs::band (b, IDs::type));
        p.mix    = apvts.getRawParameterValue (IDs::band (b, IDs::bmix));
        p.level  = apvts.getRawParameterValue (IDs::band (b, IDs::level));
        p.solo   = apvts.getRawParameterValue (IDs::band (b, IDs::solo));
        p.mute   = apvts.getRawParameterValue (IDs::band (b, IDs::mute));
        p.bypass = apvts.getRawParameterValue (IDs::band (b, IDs::bypass));
    }

    AutoGainTable::get(); // build the table now rather than on the audio thread
}

bool KilnAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

//==============================================================================
void KilnAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    baseSampleRate = sampleRate;
    maxBlockSize = juce::jmax (1, samplesPerBlock);
    analyzerSampleRate.store (sampleRate);

    for (size_t i = 0; i < oversamplers.size(); ++i)
    {
        oversamplers[i] = std::make_unique<juce::dsp::Oversampling<float>> (
            2, i, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
        oversamplers[i]->initProcessing ((size_t) maxBlockSize);
    }

    inGain.reset (sampleRate, 0.05);
    outGain.reset (sampleRate, 0.05);
    inGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (inGainParam->load()));
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outGainParam->load()));

    lastNumBands = -1;
    updateOversampling (true);
}

void KilnAudioProcessor::updateOversampling (bool force)
{
    const int newIndex = juce::jlimit (0, 3, (int) std::lround (osParam->load()));
    if (newIndex == osIndex && ! force)
        return;

    osIndex = newIndex;
    osSampleRate = baseSampleRate * (double) (1 << osIndex);

    oversamplers[(size_t) osIndex]->reset();

    // Smoothers and filters run at the oversampled rate.
    for (int i = 0; i < kMaxCrossovers; ++i)
    {
        auto& sm = xoverSmoothers[(size_t) i];
        sm.reset (osSampleRate, 0.08);
        const float f = juce::jlimit (kMinFreq, kMaxFreq, xoverParams[(size_t) i]->load());
        sm.setCurrentAndTargetValue (f);
        splitter.setCrossover (i, f);
    }
    splitter.prepare (osSampleRate);

    for (auto& b : bands)
    {
        b.driveGain.reset (osSampleRate, 0.03);
        b.makeup.reset (osSampleRate, 0.03);
        b.level.reset (osSampleRate, 0.03);
        b.mix.reset (osSampleRate, 0.03);
        b.active.reset (osSampleRate, 0.01);
        b.dcX1 = {};
        b.dcY1 = {};
    }

    globalMix.reset (osSampleRate, 0.03);
    globalMix.setCurrentAndTargetValue (mixParam->load() / 100.0f);

    dcCoeff = (float) (1.0 - juce::MathConstants<double>::twoPi * 5.0 / osSampleRate);
    typeFadeStep = (float) (1.0 / (0.015 * osSampleRate));

    const auto latency = oversamplers[(size_t) osIndex]->getLatencyInSamples();
    setLatencySamples (juce::roundToInt (latency));
}

//==============================================================================
void KilnAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();

    for (int ch = numIn; ch < numOut; ++ch)
        buffer.clear (ch, 0, numSamples);

    if (numSamples == 0)
        return;

    // Hosts are allowed to send blocks larger than promised; split them up.
    if (numSamples > maxBlockSize)
    {
        for (int start = 0; start < numSamples; start += maxBlockSize)
        {
            const int len = juce::jmin (maxBlockSize, numSamples - start);
            juce::AudioBuffer<float> sub (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), start, len);
            juce::MidiBuffer dummy;
            processBlock (sub, dummy);
        }
        return;
    }

    const int numCh = juce::jmin (2, numOut);
    updateOversampling (false);

    // Input gain
    inGain.setTargetValue (juce::Decibels::decibelsToGain (inGainParam->load()));
    for (int s = 0; s < numSamples; ++s)
    {
        const float g = inGain.getNextValue();
        for (int ch = 0; ch < numCh; ++ch)
            buffer.getWritePointer (ch)[s] *= g;
    }

    preFifo.push (buffer.getArrayOfReadPointers(), numCh, numSamples);

    juce::dsp::AudioBlock<float> block (buffer);
    auto io = block.getSubsetChannelBlock (0, (size_t) numCh);

    auto& os = *oversamplers[(size_t) osIndex];
    auto upBlock = os.processSamplesUp (io);
    processBands (upBlock);
    os.processSamplesDown (io);

    outGain.setTargetValue (juce::Decibels::decibelsToGain (outGainParam->load()));
    for (int s = 0; s < numSamples; ++s)
    {
        const float g = outGain.getNextValue();
        for (int ch = 0; ch < numCh; ++ch)
            buffer.getWritePointer (ch)[s] *= g;
    }

    postFifo.push (buffer.getArrayOfReadPointers(), numCh, numSamples);
}

void KilnAudioProcessor::processBands (juce::dsp::AudioBlock<float>& block)
{
    const int n = (int) block.getNumSamples();
    const int nch = juce::jmin (2, (int) block.getNumChannels());
    const int numBands = juce::jlimit (1, kMaxBands, (int) std::lround (numBandsParam->load()));

    if (numBands != lastNumBands)
    {
        // The band topology changed; start the filters from a clean state.
        splitter.reset();
        for (auto& b : bands)
        {
            b.dcX1 = {};
            b.dcY1 = {};
        }
        lastNumBands = numBands;
    }

    // Crossover targets, kept in ascending order.
    float prev = kMinFreq * 0.9f;
    for (int i = 0; i < kMaxCrossovers; ++i)
    {
        float f = juce::jlimit (kMinFreq, kMaxFreq, xoverParams[(size_t) i]->load());
        f = juce::jmax (f, prev * 1.05f);
        xoverSmoothers[(size_t) i].setTargetValue (f);
        prev = f;
    }

    bool anySolo = false;
    for (int b = 0; b < numBands; ++b)
        anySolo = anySolo || bandParams[(size_t) b].solo->load() > 0.5f;

    globalMix.setTargetValue (mixParam->load() / 100.0f);
    const bool autoGain = autoGainParam->load() > 0.5f;
    const auto& table = AutoGainTable::get();

    for (int b = 0; b < numBands; ++b)
    {
        auto& bs = bands[(size_t) b];
        const auto& bp = bandParams[(size_t) b];

        const bool bypassed = bp.bypass->load() > 0.5f;
        const float driveDb = bypassed ? 0.0f : bp.drive->load();
        const int type = juce::jlimit (0, (int) SatType::count - 1, (int) std::lround (bp.type->load()));

        if (type != bs.type)
        {
            bs.prevType = bs.type;
            bs.type = type;
            bs.typeFade = 1.0f;
        }

        bs.driveGain.setTargetValue (juce::Decibels::decibelsToGain (driveDb));
        bs.makeup.setTargetValue (autoGain ? table.lookup ((SatType) type, driveDb) : 1.0f);
        bs.mix.setTargetValue (bypassed ? 0.0f : bp.mix->load() / 100.0f);
        bs.level.setTargetValue (bypassed ? 1.0f : juce::Decibels::decibelsToGain (bp.level->load()));

        const bool audible = anySolo ? bp.solo->load() > 0.5f : bp.mute->load() < 0.5f;
        bs.active.setTargetValue (audible ? 1.0f : 0.0f);
    }

    std::array<float*, 2> chans { block.getChannelPointer (0), nch > 1 ? block.getChannelPointer (1) : nullptr };
    std::array<float, kMaxBands> drive {}, makeup {}, level {}, mix {}, active {}, fade {};
    std::array<float, kMaxBands> bandSignal {};

    for (int s = 0; s < n; ++s)
    {
        for (int i = 0; i < kMaxCrossovers; ++i)
            if (xoverSmoothers[(size_t) i].isSmoothing())
                splitter.setCrossover (i, xoverSmoothers[(size_t) i].getNextValue());

        for (int b = 0; b < numBands; ++b)
        {
            auto& bs = bands[(size_t) b];
            drive[(size_t) b]  = bs.driveGain.getNextValue();
            makeup[(size_t) b] = bs.makeup.getNextValue();
            level[(size_t) b]  = bs.level.getNextValue();
            mix[(size_t) b]    = bs.mix.getNextValue();
            active[(size_t) b] = bs.active.getNextValue();
            fade[(size_t) b]   = bs.typeFade;
            bs.typeFade = juce::jmax (0.0f, bs.typeFade - typeFadeStep);
        }

        const float gm = globalMix.getNextValue();

        for (int ch = 0; ch < nch; ++ch)
        {
            const float x = chans[(size_t) ch][s];
            splitter.process (ch, x, numBands, bandSignal.data());

            // The dry sum is the crossover's allpass response, so blending against it
            // (rather than the raw input) avoids comb filtering at the crossovers.
            float wetSum = 0.0f, drySum = 0.0f;
            for (int b = 0; b < numBands; ++b)
            {
                auto& bs = bands[(size_t) b];
                const auto i = (size_t) b;
                const float dry = bandSignal[i];
                const float driven = drive[i] * dry;

                float wet = shape ((SatType) bs.type, driven);
                if (fade[i] > 0.0f)
                    wet += fade[i] * (shape ((SatType) bs.prevType, driven) - wet);
                wet *= makeup[i];

                // DC blocker
                const float y = wet - bs.dcX1[(size_t) ch] + dcCoeff * bs.dcY1[(size_t) ch];
                bs.dcX1[(size_t) ch] = wet;
                bs.dcY1[(size_t) ch] = y;

                wetSum += (dry + mix[i] * (y - dry)) * level[i] * active[i];
                drySum += dry * active[i];
            }

            chans[(size_t) ch][s] = drySum + gm * (wetSum - drySum);
        }
    }
}

//==============================================================================
void KilnAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void KilnAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* KilnAudioProcessor::createEditor()
{
    return new KilnAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new KilnAudioProcessor();
}
