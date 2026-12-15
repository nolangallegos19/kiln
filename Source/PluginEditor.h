#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "UI/BandPanel.h"
#include "UI/Knob.h"
#include "UI/KilnLookAndFeel.h"
#include "UI/SpectrumDisplay.h"

class KilnAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit KilnAudioProcessorEditor (KilnAudioProcessor&);
    ~KilnAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    KilnAudioProcessor& processor;
    kiln::KilnLookAndFeel lnf; // declared before components so it outlives them

    kiln::SpectrumDisplay display;
    kiln::BandPanel bandPanel;
    kiln::Knob inKnob { "Input" }, mixKnob { "Mix" }, outKnob { "Output" };

    juce::ComboBox osBox;
    juce::Label osLabel;
    juce::ToggleButton autoGainButton { "Auto gain" };
    juce::TooltipWindow tooltips { this, 600 };

    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> osAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoGainAtt;

    juce::Rectangle<int> headerArea, globalArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KilnAudioProcessorEditor)
};
