#pragma once

#include <juce_dsp/juce_dsp.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

namespace kiln
{

//==============================================================================
/** FFT analyzer that runs on the message thread, fed from an AnalyzerFifo. */
class Analyzer
{
public:
    static constexpr int order = 12;
    static constexpr int size = 1 << order;

    Analyzer();

    /** Pulls new audio and recomputes the spectrum. Returns true if anything changed. */
    bool update (AnalyzerFifo& fifo);

    /** Smoothed magnitude in dB at a (fractional) bin range. */
    float levelForRange (float bin0, float bin1) const;

    int numBins() const { return size / 2; }

private:
    juce::dsp::FFT fft { order };
    juce::dsp::WindowingFunction<float> window { (size_t) size, juce::dsp::WindowingFunction<float>::hann, false };
    std::vector<float> ring, fftData, smoothed, scratch;
    int writePos = 0;
    int idleFrames = 0;
};

//==============================================================================
/** The main display: live spectrum, band regions, draggable crossovers and a
    drive curve with one node per band. */
class SpectrumDisplay final : public juce::Component, private juce::Timer
{
public:
    explicit SpectrumDisplay (KilnAudioProcessor&);
    ~SpectrumDisplay() override;

    std::function<void (int)> onBandSelected;
    void setSelectedBand (int band);
    int getSelectedBand() const { return selectedBand; }

    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    void timerCallback() override;

    // Coordinate mapping
    float freqToX (float f) const;
    float xToFreq (float x) const;
    float dbToY (float db) const;
    float driveToY (float driveDb) const;
    float driveRangePixels() const;

    // Band model (read from parameters)
    int numBands() const;
    std::vector<float> edges() const; // numBands + 1 entries, 20 Hz ... 20 kHz
    int bandAtX (float x) const;
    int crossoverNear (float x) const;
    juce::Point<float> nodePosition (int band) const;
    float effectiveDrive (int band) const;
    float curveDriveAt (float freq) const;

    void drawGrid (juce::Graphics&);
    void drawSpectrum (juce::Graphics&);
    void drawBands (juce::Graphics&);
    void drawDriveCurve (juce::Graphics&);
    void drawCrossovers (juce::Graphics&);
    void drawNodes (juce::Graphics&);

    juce::Path makeSpectrumPath (const Analyzer&, bool closed) const;

    void showBandMenu (int band, float freq);
    void selectBand (int band);

    KilnAudioProcessor& processor;
    juce::AudioProcessorValueTreeState& state;

    Analyzer preAnalyzer, postAnalyzer;
    juce::Rectangle<float> plot;

    enum class Drag { none, crossover, drive };
    Drag dragMode = Drag::none;
    int dragIndex = -1;
    float dragStartDrive = 0.0f;
    juce::RangedAudioParameter* dragParam = nullptr;

    int hoverCrossover = -1;
    int hoverBand = -1;
    int selectedBand = 0;
    float mouseX = -1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpectrumDisplay)
};

} // namespace kiln
