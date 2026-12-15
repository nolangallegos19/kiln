#include "BandPanel.h"
#include "ParamHelpers.h"

namespace kiln
{

//==============================================================================
void TransferCurve::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (Colours::background);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (Colours::outline);
    g.drawRoundedRectangle (r, 6.0f, 1.0f);

    const auto area = r.reduced (8.0f);
    const auto c = area.getCentre();

    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawHorizontalLine (juce::roundToInt (c.y), area.getX(), area.getRight());
    g.drawVerticalLine (juce::roundToInt (c.x), area.getY(), area.getBottom());

    // Unity reference
    g.setColour (juce::Colours::white.withAlpha (0.1f));
    g.drawLine (area.getX(), area.getBottom(), area.getRight(), area.getY(), 1.0f);

    const bool bypassed = ParamHelpers::get (state, IDs::band (band, IDs::bypass)) > 0.5f;
    const float driveDb = bypassed ? 0.0f : ParamHelpers::get (state, IDs::band (band, IDs::drive));
    const auto type = (SatType) juce::jlimit (0, (int) SatType::count - 1,
                                              (int) std::lround (ParamHelpers::get (state, IDs::band (band, IDs::type))));
    const float mix = bypassed ? 0.0f : ParamHelpers::get (state, IDs::band (band, IDs::bmix)) / 100.0f;
    const float g0 = juce::Decibels::decibelsToGain (driveDb);

    // Show the curve for input in [-1, 1]; normalise so the plotted peak fits.
    juce::Path p;
    const int steps = 160;
    float peak = 1.0f;
    std::vector<float> ys ((size_t) steps + 1);
    for (int i = 0; i <= steps; ++i)
    {
        const float x = -1.0f + 2.0f * (float) i / (float) steps;
        const float y = x + mix * (shape (type, g0 * x) - x);
        ys[(size_t) i] = y;
        peak = juce::jmax (peak, std::abs (y));
    }

    for (int i = 0; i <= steps; ++i)
    {
        const float px = area.getX() + area.getWidth() * (float) i / (float) steps;
        const float py = c.y - ys[(size_t) i] / peak * area.getHeight() * 0.5f;
        if (i == 0) p.startNewSubPath (px, py);
        else        p.lineTo (px, py);
    }

    const auto col = Colours::band (band);
    g.setColour (col.withAlpha (0.25f));
    g.strokePath (p, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (col);
    g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

//==============================================================================
BandPanel::BandPanel (KilnAudioProcessor& p)
    : state (p.apvts), curve (p.apvts)
{
    for (auto* k : { &drive, &mix, &level })
        addAndMakeVisible (*k);

    for (int t = 0; t < satTypeNames().size(); ++t)
    {
        auto* b = typeButtons.add (new juce::TextButton (satTypeNames()[t].toUpperCase()));
        b->setClickingTogglesState (false);
        b->onClick = [this, t]
        {
            ParamHelpers::set (state, IDs::band (band, IDs::type), (float) t);
            refreshButtons();
        };
        addAndMakeVisible (b);
    }

    for (auto* b : { &solo, &mute, &bypass })
    {
        b->setClickingTogglesState (true);
        addAndMakeVisible (*b);
    }

    solo.setTooltip ("Solo band");
    mute.setTooltip ("Mute band");
    bypass.setTooltip ("Pass this band through clean");

    addAndMakeVisible (curve);

    setBand (0);
    startTimerHz (30);
}

BandPanel::~BandPanel()
{
    stopTimer();
}

void BandPanel::setBand (int newBand)
{
    if (newBand == band)
        return;

    band = newBand;
    const auto col = Colours::band (band);

    drive.attach (state, IDs::band (band, IDs::drive));
    mix.attach (state, IDs::band (band, IDs::bmix));
    level.attach (state, IDs::band (band, IDs::level));
    for (auto* k : { &drive, &mix, &level })
        k->setColour (col);

    soloAtt.reset();
    muteAtt.reset();
    bypassAtt.reset();
    soloAtt   = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, IDs::band (band, IDs::solo), solo);
    muteAtt   = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, IDs::band (band, IDs::mute), mute);
    bypassAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, IDs::band (band, IDs::bypass), bypass);

    solo.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffffd43b));
    mute.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffff6b6b));
    bypass.setColour (juce::TextButton::buttonOnColourId, Colours::textDim);

    for (auto* b : typeButtons)
        b->setColour (juce::TextButton::buttonOnColourId, col);

    curve.setBand (band);
    refreshButtons();
    repaint();
}

void BandPanel::refreshButtons()
{
    const int type = (int) std::lround (ParamHelpers::get (state, IDs::band (band, IDs::type)));
    for (int t = 0; t < typeButtons.size(); ++t)
        typeButtons[t]->setToggleState (t == type, juce::dontSendNotification);
}

void BandPanel::timerCallback()
{
    refreshButtons();
    curve.repaint();
    repaint (headerArea);
}

void BandPanel::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (Colours::panel);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (Colours::outline);
    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);

    // Header: colour dot, band name, frequency range
    auto h = headerArea.toFloat();
    const auto col = Colours::band (band);
    g.setColour (col);
    g.fillEllipse (h.removeFromLeft (12.0f).withSizeKeepingCentre (10.0f, 10.0f));
    h.removeFromLeft (8.0f);

    g.setColour (Colours::text);
    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    const auto title = "BAND " + juce::String (band + 1);
    g.drawText (title, h, juce::Justification::centredLeft);

    const auto xs = ParamHelpers::activeCrossovers (state);
    const float lo = band == 0 ? kMinFreq : xs[(size_t) band - 1];
    const float hi = band >= (int) xs.size() ? kMaxFreq : xs[(size_t) band];

    g.setColour (Colours::textDim);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (ParamHelpers::formatFreq (lo) + "  -  " + ParamHelpers::formatFreq (hi),
                h.withTrimmedLeft (72.0f), juce::Justification::centredLeft);
}

void BandPanel::resized()
{
    auto r = getLocalBounds().reduced (12, 10);

    auto header = r.removeFromTop (24);
    auto buttons = header.removeFromRight (150);
    bypass.setBounds (buttons.removeFromRight (70));
    buttons.removeFromRight (6);
    mute.setBounds (buttons.removeFromRight (32));
    buttons.removeFromRight (6);
    solo.setBounds (buttons.removeFromRight (32));
    headerArea = header;

    r.removeFromTop (10);

    // Transfer curve (square, right)
    const int curveSize = juce::jmin (r.getHeight(), 150);
    curve.setBounds (r.removeFromRight (curveSize).withSizeKeepingCentre (curveSize, curveSize));
    r.removeFromRight (12);

    // Type buttons: 2 rows x 3
    auto typeArea = r.removeFromLeft (juce::jmin (210, r.getWidth() / 2));
    typeArea = typeArea.withSizeKeepingCentre (typeArea.getWidth(), juce::jmin (typeArea.getHeight(), 70));
    const int rowH = typeArea.getHeight() / 2;
    for (int row = 0; row < 2; ++row)
    {
        auto line = typeArea.removeFromTop (rowH).reduced (0, 3);
        const int w = line.getWidth() / 3;
        for (int col = 0; col < 3; ++col)
            typeButtons[row * 3 + col]->setBounds (line.removeFromLeft (w).reduced (3, 0));
    }

    r.removeFromLeft (10);
    const int kw = r.getWidth() / 3;
    for (auto* k : { &drive, &mix, &level })
        k->setBounds (r.removeFromLeft (kw).reduced (4, 0));
}

} // namespace kiln
