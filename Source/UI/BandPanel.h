#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Knob.h"
#include "PluginProcessor.h"

namespace kiln
{

/** Plots the selected band's saturation curve (input -> output). */
class TransferCurve final : public juce::Component
{
public:
    explicit TransferCurve (juce::AudioProcessorValueTreeState& s) : state (s) {}
    void setBand (int b) { band = b; repaint(); }
    void paint (juce::Graphics&) override;

private:
    juce::AudioProcessorValueTreeState& state;
    int band = 0;
};

/** Controls for the currently selected band. */
class BandPanel final : public juce::Component, private juce::Timer
{
public:
    explicit BandPanel (KilnAudioProcessor&);
    ~BandPanel() override;

    void setBand (int band);
    int getBand() const { return band; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void refreshButtons();

    juce::AudioProcessorValueTreeState& state;
    int band = -1;

    Knob drive { "Drive" }, mix { "Mix" }, level { "Level" };
    juce::OwnedArray<juce::TextButton> typeButtons;
    juce::TextButton solo { "S" }, mute { "M" }, bypass { "BYPASS" };
    TransferCurve curve;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> soloAtt, muteAtt, bypassAtt;
    juce::Rectangle<int> headerArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BandPanel)
};

} // namespace kiln
