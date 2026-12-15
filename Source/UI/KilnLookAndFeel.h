#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace kiln
{

namespace Colours
{
    inline const juce::Colour background   { 0xff0e0f13 };
    inline const juce::Colour panel        { 0xff16181e };
    inline const juce::Colour panelLight   { 0xff1f222a };
    inline const juce::Colour outline      { 0xff2a2e38 };
    inline const juce::Colour text         { 0xffe6e8ee };
    inline const juce::Colour textDim      { 0xff8a90a0 };
    inline const juce::Colour accent       { 0xffff7a3d }; // ember orange

    /** One colour per band, low to high. */
    inline juce::Colour band (int index)
    {
        static const juce::Colour cols[] = {
            juce::Colour (0xffff7a3d), // ember
            juce::Colour (0xffffc24b), // amber
            juce::Colour (0xff3ddc97), // mint
            juce::Colour (0xff4dabf7), // sky
            juce::Colour (0xffb57cff), // violet
        };
        return cols[juce::jlimit (0, 4, index)];
    }
}

class KilnLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    KilnLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                           juce::Slider&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour,
                               bool isMouseOverButton, bool isButtonDown) override;

    void drawButtonText (juce::Graphics&, juce::TextButton&, bool isMouseOverButton, bool isButtonDown) override;

    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool isMouseOverButton, bool isButtonDown) override;

    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH, juce::ComboBox&) override;

    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    juce::Font getLabelFont (juce::Label&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
};

} // namespace kiln
