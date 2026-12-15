#include "PluginEditor.h"
#include "UI/ParamHelpers.h"

using namespace kiln;

KilnAudioProcessorEditor::KilnAudioProcessorEditor (KilnAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p), display (p), bandPanel (p)
{
    setLookAndFeel (&lnf);

    addAndMakeVisible (display);
    addAndMakeVisible (bandPanel);

    display.onBandSelected = [this] (int band) { bandPanel.setBand (band); };

    for (auto* k : { &inKnob, &mixKnob, &outKnob })
    {
        k->setColour (Colours::accent);
        addAndMakeVisible (*k);
    }
    inKnob.attach (p.apvts, IDs::inGain);
    mixKnob.attach (p.apvts, IDs::mix);
    outKnob.attach (p.apvts, IDs::outGain);

    osBox.addItemList ({ "Off", "2x", "4x", "8x" }, 1);
    osBox.setTooltip ("Oversampling reduces aliasing from the saturation. Higher costs more CPU and adds a little latency.");
    addAndMakeVisible (osBox);
    osAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, IDs::oversampling, osBox);

    osLabel.setText ("OVERSAMPLING", juce::dontSendNotification);
    osLabel.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    osLabel.setColour (juce::Label::textColourId, Colours::textDim);
    osLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (osLabel);

    autoGainButton.setTooltip ("Keeps loudness roughly constant as you add drive");
    addAndMakeVisible (autoGainButton);
    autoGainAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, IDs::autoGain, autoGainButton);

    setResizable (true, true);
    setResizeLimits (860, 560, 1800, 1150);
    setSize (1000, 640);

    startTimerHz (10);
}

KilnAudioProcessorEditor::~KilnAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void KilnAudioProcessorEditor::timerCallback()
{
    // Keep the selection valid if bands were removed (e.g. by automation or a preset).
    const int n = ParamHelpers::numBands (processor.apvts);
    if (display.getSelectedBand() >= n)
    {
        display.setSelectedBand (n - 1);
        bandPanel.setBand (n - 1);
    }
}

void KilnAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (Colours::background);

    // Header
    auto h = headerArea.toFloat();
    g.setColour (Colours::accent);
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText ("KILN", h.removeFromLeft (70.0f), juce::Justification::centredLeft);

    g.setColour (Colours::textDim);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("MULTIBAND SATURATION", h.removeFromLeft (200.0f), juce::Justification::centredLeft);

    // Global section background
    const auto ga = globalArea.toFloat();
    g.setColour (Colours::panel);
    g.fillRoundedRectangle (ga, 8.0f);
    g.setColour (Colours::outline);
    g.drawRoundedRectangle (ga.reduced (0.5f), 8.0f, 1.0f);

    g.setColour (Colours::textDim);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText ("GLOBAL", globalArea.reduced (14, 10).removeFromTop (20), juce::Justification::centredLeft);
}

void KilnAudioProcessorEditor::resized()
{
    auto r = getLocalBounds().reduced (12);

    headerArea = r.removeFromTop (36);
    {
        auto h = headerArea;
        autoGainButton.setBounds (h.removeFromRight (110));
        h.removeFromRight (16);
        osBox.setBounds (h.removeFromRight (80).withSizeKeepingCentre (80, 26));
        osLabel.setBounds (h.removeFromRight (110));
    }

    r.removeFromTop (8);
    auto bottom = r.removeFromBottom (juce::jlimit (180, 240, getHeight() / 3));
    r.removeFromBottom (12);
    display.setBounds (r);

    globalArea = bottom.removeFromRight (juce::jlimit (260, 340, bottom.getWidth() / 3));
    bottom.removeFromRight (12);
    bandPanel.setBounds (bottom);

    auto g = globalArea.reduced (12, 10);
    g.removeFromTop (28);
    const int kw = g.getWidth() / 3;
    for (auto* k : { &inKnob, &mixKnob, &outKnob })
        k->setBounds (g.removeFromLeft (kw).reduced (4, 0));
}
