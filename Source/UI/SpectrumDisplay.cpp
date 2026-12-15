#include "SpectrumDisplay.h"
#include "KilnLookAndFeel.h"
#include "ParamHelpers.h"

namespace kiln
{

namespace
{
    constexpr float specTopDb = 6.0f;
    constexpr float specBottomDb = -90.0f;
    constexpr float tiltDbPerOct = 4.5f; // makes pink noise look flat
    constexpr float driveTopMargin = 40.0f;
    constexpr float driveBottomMargin = 30.0f;
}

//==============================================================================
Analyzer::Analyzer()
    : ring ((size_t) size, 0.0f),
      fftData ((size_t) size * 2, 0.0f),
      smoothed ((size_t) size / 2, -120.0f),
      scratch (1 << 15, 0.0f)
{
}

bool Analyzer::update (AnalyzerFifo& fifo)
{
    int got = 0;
    for (int n; (n = fifo.pull (scratch.data(), (int) scratch.size())) > 0;)
    {
        for (int i = 0; i < n; ++i)
        {
            ring[(size_t) writePos] = scratch[(size_t) i];
            writePos = (writePos + 1) % size;
        }
        got += n;
    }

    if (got == 0)
    {
        // No audio arriving (transport stopped): let the display fall away.
        if (++idleFrames > 6)
        {
            bool changed = false;
            for (auto& s : smoothed)
            {
                if (s > -120.0f)
                {
                    s -= 1.5f;
                    changed = true;
                }
            }
            return changed;
        }
        return false;
    }

    idleFrames = 0;

    for (int i = 0; i < size; ++i)
        fftData[(size_t) i] = ring[(size_t) ((writePos + i) % size)];
    std::fill (fftData.begin() + size, fftData.end(), 0.0f);

    window.multiplyWithWindowingTable (fftData.data(), (size_t) size);
    fft.performFrequencyOnlyForwardTransform (fftData.data());

    const float norm = 4.0f / (float) size; // Hann coherent gain 0.5, one-sided spectrum
    for (int b = 0; b < size / 2; ++b)
    {
        const float db = juce::Decibels::gainToDecibels (fftData[(size_t) b] * norm, -120.0f);
        auto& s = smoothed[(size_t) b];
        s += (db > s ? 0.6f : 0.12f) * (db - s);
    }

    return true;
}

float Analyzer::levelForRange (float bin0, float bin1) const
{
    const float maxBin = (float) (size / 2 - 2);
    bin0 = juce::jlimit (0.0f, maxBin, bin0);
    bin1 = juce::jlimit (0.0f, maxBin, bin1);

    if (bin1 - bin0 < 1.0f)
    {
        const float b = 0.5f * (bin0 + bin1);
        const int i = (int) b;
        const float frac = b - (float) i;
        return smoothed[(size_t) i] + frac * (smoothed[(size_t) i + 1] - smoothed[(size_t) i]);
    }

    float best = -120.0f;
    for (int i = (int) bin0; i <= (int) std::ceil (bin1); ++i)
        best = juce::jmax (best, smoothed[(size_t) i]);
    return best;
}

//==============================================================================
SpectrumDisplay::SpectrumDisplay (KilnAudioProcessor& p)
    : processor (p), state (p.apvts)
{
    setOpaque (true);
    startTimerHz (60);
}

SpectrumDisplay::~SpectrumDisplay()
{
    stopTimer();
}

void SpectrumDisplay::timerCallback()
{
    preAnalyzer.update (processor.preFifo);
    postAnalyzer.update (processor.postFifo);
    repaint();
}

void SpectrumDisplay::resized()
{
    plot = getLocalBounds().toFloat();
}

//==============================================================================
float SpectrumDisplay::freqToX (float f) const
{
    const float norm = std::log (f / kMinFreq) / std::log (kMaxFreq / kMinFreq);
    return plot.getX() + norm * plot.getWidth();
}

float SpectrumDisplay::xToFreq (float x) const
{
    const float norm = (x - plot.getX()) / juce::jmax (1.0f, plot.getWidth());
    return kMinFreq * std::pow (kMaxFreq / kMinFreq, norm);
}

float SpectrumDisplay::dbToY (float db) const
{
    return juce::jmap (db, specBottomDb, specTopDb, plot.getBottom(), plot.getY());
}

float SpectrumDisplay::driveRangePixels() const
{
    return juce::jmax (10.0f, plot.getHeight() - driveTopMargin - driveBottomMargin);
}

float SpectrumDisplay::driveToY (float driveDb) const
{
    return plot.getBottom() - driveBottomMargin - (driveDb / kMaxDriveDb) * driveRangePixels();
}

int SpectrumDisplay::numBands() const
{
    return ParamHelpers::numBands (state);
}

std::vector<float> SpectrumDisplay::edges() const
{
    std::vector<float> e { kMinFreq };
    for (auto f : ParamHelpers::activeCrossovers (state))
        e.push_back (f);
    e.push_back (kMaxFreq);
    return e;
}

int SpectrumDisplay::bandAtX (float x) const
{
    const float f = xToFreq (x);
    const auto e = edges();
    for (int b = 0; b < (int) e.size() - 1; ++b)
        if (f < e[(size_t) b + 1])
            return b;
    return (int) e.size() - 2;
}

int SpectrumDisplay::crossoverNear (float x) const
{
    const auto xs = ParamHelpers::activeCrossovers (state);
    int best = -1;
    float bestDist = 7.0f;
    for (int i = 0; i < (int) xs.size(); ++i)
    {
        const float d = std::abs (freqToX (xs[(size_t) i]) - x);
        if (d < bestDist)
        {
            bestDist = d;
            best = i;
        }
    }
    return best;
}

float SpectrumDisplay::effectiveDrive (int band) const
{
    if (ParamHelpers::get (state, IDs::band (band, IDs::bypass)) > 0.5f)
        return 0.0f;
    const float drive = ParamHelpers::get (state, IDs::band (band, IDs::drive));
    const float mix = ParamHelpers::get (state, IDs::band (band, IDs::bmix)) / 100.0f;
    return drive * mix;
}

juce::Point<float> SpectrumDisplay::nodePosition (int band) const
{
    const auto e = edges();
    const float centre = std::sqrt (e[(size_t) band] * e[(size_t) band + 1]);
    return { freqToX (centre), driveToY (ParamHelpers::get (state, IDs::band (band, IDs::drive))) };
}

float SpectrumDisplay::curveDriveAt (float freq) const
{
    // Weighted by the ideal Linkwitz-Riley magnitude responses, which sum to 1.
    const auto xs = ParamHelpers::activeCrossovers (state);
    const int n = (int) xs.size() + 1;
    float total = 0.0f;

    for (int b = 0; b < n; ++b)
    {
        float w = 1.0f;
        if (b > 0)
        {
            const float r = std::pow (freq / xs[(size_t) b - 1], 4.0f);
            w *= r / (1.0f + r); // highpass at lower edge
        }
        if (b < n - 1)
        {
            const float r = std::pow (freq / xs[(size_t) b], 4.0f);
            w *= 1.0f / (1.0f + r); // lowpass at upper edge
        }
        total += w * effectiveDrive (b);
    }
    return total;
}

//==============================================================================
void SpectrumDisplay::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff15171d), 0.0f, plot.getY(),
                                             juce::Colour (0xff0a0b0e), 0.0f, plot.getBottom(), false));
    g.fillAll();

    drawBands (g);
    drawGrid (g);
    drawSpectrum (g);
    drawDriveCurve (g);
    drawCrossovers (g);
    drawNodes (g);

    // Hint
    g.setColour (Colours::textDim.withAlpha (0.55f));
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("Double-click to split a band  |  Drag nodes for drive  |  Scroll for mix  |  Right-click for options",
                juce::Rectangle<float> (plot.getX() + 10.0f, plot.getBottom() - 34.0f, plot.getWidth() - 60.0f, 14.0f),
                juce::Justification::centredRight);
}

void SpectrumDisplay::drawGrid (juce::Graphics& g)
{
    g.setFont (juce::FontOptions (10.5f));

    const float freqs[] = { 50, 100, 200, 500, 1000, 2000, 5000, 10000 };
    for (auto f : freqs)
    {
        const float x = freqToX (f);
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
        g.setColour (Colours::textDim.withAlpha (0.7f));
        const auto label = f >= 1000 ? juce::String ((int) f / 1000) + "k" : juce::String ((int) f);
        g.drawText (label, juce::Rectangle<float> (x - 20.0f, plot.getBottom() - 16.0f, 40.0f, 14.0f),
                    juce::Justification::centred);
    }

    // Drive scale on the right
    for (float d : { 0.0f, 12.0f, 24.0f, 36.0f })
    {
        const float y = driveToY (d);
        g.setColour (juce::Colours::white.withAlpha (d < 1.0f ? 0.07f : 0.035f));
        g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
        g.setColour (Colours::textDim.withAlpha (0.6f));
        g.drawText (juce::String ((int) d) + " dB", juce::Rectangle<float> (plot.getRight() - 46.0f, y - 14.0f, 42.0f, 12.0f),
                    juce::Justification::centredRight);
    }
}

juce::Path SpectrumDisplay::makeSpectrumPath (const Analyzer& a, bool closed) const
{
    const double sr = processor.analyzerSampleRate.load();
    const float binHz = (float) (sr / Analyzer::size);
    juce::Path p;
    bool started = false;

    for (float x = plot.getX(); x <= plot.getRight() + 1.0f; x += 1.5f)
    {
        const float f = xToFreq (x);
        const float f0 = xToFreq (x - 0.75f), f1 = xToFreq (x + 0.75f);
        const float db = a.levelForRange (f0 / binHz, f1 / binHz) + tiltDbPerOct * std::log2 (f / 1000.0f);
        const float y = juce::jlimit (plot.getY(), plot.getBottom(), dbToY (db));

        if (! started)
        {
            if (closed)
            {
                p.startNewSubPath (x, plot.getBottom());
                p.lineTo (x, y);
            }
            else
            {
                p.startNewSubPath (x, y);
            }
            started = true;
        }
        else
        {
            p.lineTo (x, y);
        }
    }

    if (closed)
    {
        p.lineTo (plot.getRight(), plot.getBottom());
        p.closeSubPath();
    }
    return p;
}

void SpectrumDisplay::drawSpectrum (juce::Graphics& g)
{
    // Input: thin outline
    g.setColour (Colours::textDim.withAlpha (0.35f));
    g.strokePath (makeSpectrumPath (preAnalyzer, false), juce::PathStrokeType (1.0f));

    // Output: soft filled shape
    const auto post = makeSpectrumPath (postAnalyzer, true);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.16f), 0.0f, plot.getY(),
                                             juce::Colours::white.withAlpha (0.02f), 0.0f, plot.getBottom(), false));
    g.fillPath (post);
    g.setColour (juce::Colours::white.withAlpha (0.45f));
    g.strokePath (makeSpectrumPath (postAnalyzer, false), juce::PathStrokeType (1.2f));
}

void SpectrumDisplay::drawBands (juce::Graphics& g)
{
    const auto e = edges();
    const int n = (int) e.size() - 1;

    bool anySolo = false;
    for (int b = 0; b < n; ++b)
        anySolo = anySolo || ParamHelpers::get (state, IDs::band (b, IDs::solo)) > 0.5f;

    for (int b = 0; b < n; ++b)
    {
        const float x0 = freqToX (e[(size_t) b]), x1 = freqToX (e[(size_t) b + 1]);
        const auto area = juce::Rectangle<float> (x0, plot.getY(), x1 - x0, plot.getHeight());
        const auto col = Colours::band (b);

        const bool muted = anySolo ? ParamHelpers::get (state, IDs::band (b, IDs::solo)) < 0.5f
                                   : ParamHelpers::get (state, IDs::band (b, IDs::mute)) > 0.5f;

        float alpha = b == selectedBand ? 0.10f : (b == hoverBand ? 0.065f : 0.035f);
        if (muted)
            alpha *= 0.3f;

        g.setGradientFill (juce::ColourGradient (col.withAlpha (alpha * 0.4f), 0.0f, plot.getY(),
                                                 col.withAlpha (alpha), 0.0f, plot.getBottom(), false));
        g.fillRect (area);

        // Band label along the top
        const auto typeIdx = (int) std::lround (ParamHelpers::get (state, IDs::band (b, IDs::type)));
        const float drive = ParamHelpers::get (state, IDs::band (b, IDs::drive));
        const bool bypassed = ParamHelpers::get (state, IDs::band (b, IDs::bypass)) > 0.5f;

        juce::String label = satTypeNames()[typeIdx].toUpperCase();
        if (bypassed)
            label = "BYPASSED";
        else if (muted)
            label = "MUTED";

        auto labelArea = area.reduced (8.0f, 0.0f).withHeight (32.0f).withTrimmedTop (8.0f);
        if (labelArea.getWidth() > 40.0f)
        {
            g.setColour (col.withAlpha (muted || bypassed ? 0.4f : (b == selectedBand ? 1.0f : 0.75f)));
            g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
            g.drawText (label, labelArea.removeFromTop (13.0f), juce::Justification::centred);
            g.setColour (Colours::textDim.withAlpha (0.8f));
            g.setFont (juce::FontOptions (10.5f));
            g.drawText ("+" + juce::String (drive, 1) + " dB", labelArea, juce::Justification::centred);
        }
    }
}

void SpectrumDisplay::drawDriveCurve (juce::Graphics& g)
{
    const auto e = edges();
    const int n = (int) e.size() - 1;

    juce::Path curve;
    curve.startNewSubPath (plot.getX(), driveToY (curveDriveAt (kMinFreq)));
    for (float x = plot.getX() + 2.0f; x <= plot.getRight() + 1.0f; x += 2.0f)
        curve.lineTo (x, driveToY (curveDriveAt (xToFreq (x))));

    // Horizontal gradient through the band colours
    juce::ColourGradient grad;
    grad.isRadial = false;
    grad.point1 = { plot.getX(), 0.0f };
    grad.point2 = { plot.getRight(), 0.0f };
    for (int b = 0; b < n; ++b)
    {
        const float centre = std::sqrt (e[(size_t) b] * e[(size_t) b + 1]);
        const double pos = juce::jlimit (0.0, 1.0, (double) ((freqToX (centre) - plot.getX()) / plot.getWidth()));
        grad.addColour (pos, Colours::band (b));
    }
    if (n == 1)
        grad.addColour (1.0, Colours::band (0));

    auto fill = curve;
    fill.lineTo (plot.getRight(), driveToY (0.0f));
    fill.lineTo (plot.getX(), driveToY (0.0f));
    fill.closeSubPath();

    auto fillGrad = grad;
    fillGrad.multiplyOpacity (0.14f);
    g.setGradientFill (fillGrad);
    g.fillPath (fill);

    // Glow + line
    auto glow = grad;
    glow.multiplyOpacity (0.25f);
    g.setGradientFill (glow);
    g.strokePath (curve, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setGradientFill (grad);
    g.strokePath (curve, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void SpectrumDisplay::drawCrossovers (juce::Graphics& g)
{
    const auto xs = ParamHelpers::activeCrossovers (state);
    for (int i = 0; i < (int) xs.size(); ++i)
    {
        const float x = freqToX (xs[(size_t) i]);
        const bool active = i == hoverCrossover || (dragMode == Drag::crossover && dragIndex == i);

        g.setColour (juce::Colours::white.withAlpha (active ? 0.6f : 0.18f));
        g.drawLine (x, plot.getY(), x, plot.getBottom(), active ? 1.5f : 1.0f);

        // Grab handle
        const auto handle = juce::Rectangle<float> (8.0f, 26.0f).withCentre ({ x, plot.getCentreY() });
        g.setColour (active ? Colours::text : Colours::panelLight.brighter (0.3f));
        g.fillRoundedRectangle (handle, 4.0f);
        g.setColour (Colours::background);
        for (int k = -1; k <= 1; ++k)
            g.drawHorizontalLine (juce::roundToInt (handle.getCentreY() + (float) k * 4.0f), x - 2.0f, x + 2.0f);

        if (active)
        {
            const auto text = ParamHelpers::formatFreq (xs[(size_t) i]);
            const auto box = juce::Rectangle<float> (64.0f, 20.0f).withCentre ({ x, handle.getY() - 16.0f });
            g.setColour (Colours::panel.withAlpha (0.95f));
            g.fillRoundedRectangle (box, 4.0f);
            g.setColour (Colours::text);
            g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
            g.drawText (text, box, juce::Justification::centred);
        }
    }
}

void SpectrumDisplay::drawNodes (juce::Graphics& g)
{
    for (int b = 0; b < numBands(); ++b)
    {
        const auto pos = nodePosition (b);
        const auto col = Colours::band (b);
        const bool sel = b == selectedBand;
        const float r = sel ? 10.0f : 8.5f;

        if (sel)
        {
            g.setColour (col.withAlpha (0.25f));
            g.fillEllipse (juce::Rectangle<float> (r * 3.2f, r * 3.2f).withCentre (pos));
        }

        g.setColour (sel ? col : Colours::panel);
        g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (pos));
        g.setColour (col);
        g.drawEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (pos), 2.0f);

        g.setColour (sel ? Colours::background : col);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (juce::String (b + 1), juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (pos),
                    juce::Justification::centred);
    }
}

//==============================================================================
void SpectrumDisplay::setSelectedBand (int band)
{
    selectedBand = juce::jlimit (0, numBands() - 1, band);
    repaint();
}

void SpectrumDisplay::selectBand (int band)
{
    setSelectedBand (band);
    if (onBandSelected)
        onBandSelected (selectedBand);
}

void SpectrumDisplay::mouseMove (const juce::MouseEvent& e)
{
    mouseX = e.position.x;
    hoverCrossover = crossoverNear (e.position.x);
    hoverBand = bandAtX (e.position.x);
    setMouseCursor (hoverCrossover >= 0 ? juce::MouseCursor::LeftRightResizeCursor
                                        : juce::MouseCursor::UpDownResizeCursor);
}

void SpectrumDisplay::mouseExit (const juce::MouseEvent&)
{
    hoverCrossover = -1;
    hoverBand = -1;
}

void SpectrumDisplay::mouseDown (const juce::MouseEvent& e)
{
    const int band = bandAtX (e.position.x);

    if (e.mods.isPopupMenu())
    {
        selectBand (band);
        showBandMenu (band, xToFreq (e.position.x));
        return;
    }

    const int xo = crossoverNear (e.position.x);
    if (xo >= 0)
    {
        dragMode = Drag::crossover;
        dragIndex = xo;
        dragParam = &ParamHelpers::param (state, IDs::xover (xo));
    }
    else
    {
        selectBand (band);
        dragMode = Drag::drive;
        dragIndex = band;
        dragParam = &ParamHelpers::param (state, IDs::band (band, IDs::drive));
        dragStartDrive = ParamHelpers::get (state, IDs::band (band, IDs::drive));
    }

    dragParam->beginChangeGesture();
}

void SpectrumDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (dragParam == nullptr)
        return;

    if (dragMode == Drag::crossover)
    {
        const auto xs = ParamHelpers::activeCrossovers (state);
        const float lo = dragIndex > 0 ? xs[(size_t) dragIndex - 1] * ParamHelpers::minRatio : kMinFreq;
        const float hi = dragIndex < (int) xs.size() - 1 ? xs[(size_t) dragIndex + 1] / ParamHelpers::minRatio : kMaxFreq;
        const float f = juce::jlimit (lo, hi, xToFreq (e.position.x));
        dragParam->setValueNotifyingHost (dragParam->convertTo0to1 (f));
    }
    else if (dragMode == Drag::drive)
    {
        const float sensitivity = e.mods.isShiftDown() ? 0.2f : 1.0f;
        const float delta = -(float) e.getDistanceFromDragStartY() / driveRangePixels() * kMaxDriveDb * sensitivity;
        const float drive = juce::jlimit (0.0f, kMaxDriveDb, dragStartDrive + delta);
        dragParam->setValueNotifyingHost (dragParam->convertTo0to1 (drive));
    }
}

void SpectrumDisplay::mouseUp (const juce::MouseEvent&)
{
    if (dragParam != nullptr)
        dragParam->endChangeGesture();

    dragParam = nullptr;
    dragMode = Drag::none;
    dragIndex = -1;
}

void SpectrumDisplay::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (crossoverNear (e.position.x) >= 0)
        return;

    const int band = bandAtX (e.position.x);
    if (nodePosition (band).getDistanceFrom (e.position) < 14.0f)
    {
        // Double-click a node: reset its drive
        auto& p = ParamHelpers::param (state, IDs::band (band, IDs::drive));
        ParamHelpers::set (state, IDs::band (band, IDs::drive), p.convertFrom0to1 (p.getDefaultValue()));
        return;
    }

    const int newBand = ParamHelpers::addBand (state, xToFreq (e.position.x));
    if (newBand >= 0)
        selectBand (newBand);
}

void SpectrumDisplay::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const int band = bandAtX (e.position.x);
    const auto id = IDs::band (band, IDs::bmix);
    const float mix = ParamHelpers::get (state, id);
    const float delta = (std::abs (wheel.deltaY) > 0.0f ? wheel.deltaY : wheel.deltaX) * (wheel.isReversed ? -1.0f : 1.0f) * 25.0f;
    ParamHelpers::set (state, id, juce::jlimit (0.0f, 100.0f, mix + delta));
}

void SpectrumDisplay::showBandMenu (int band, float freq)
{
    juce::PopupMenu menu;
    const int n = numBands();
    const int currentType = (int) std::lround (ParamHelpers::get (state, IDs::band (band, IDs::type)));

    menu.addSectionHeader ("Band " + juce::String (band + 1));

    juce::PopupMenu types;
    for (int t = 0; t < satTypeNames().size(); ++t)
        types.addItem (100 + t, satTypeNames()[t], true, t == currentType);
    menu.addSubMenu ("Saturation type", types);

    menu.addSeparator();
    menu.addItem (1, "Solo", true, ParamHelpers::get (state, IDs::band (band, IDs::solo)) > 0.5f);
    menu.addItem (2, "Mute", true, ParamHelpers::get (state, IDs::band (band, IDs::mute)) > 0.5f);
    menu.addItem (3, "Bypass", true, ParamHelpers::get (state, IDs::band (band, IDs::bypass)) > 0.5f);
    menu.addSeparator();
    menu.addItem (4, "Split band here", n < kMaxBands);
    menu.addItem (5, "Remove band", n > 1);
    menu.addItem (6, "Reset band");

    juce::Component::SafePointer<SpectrumDisplay> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
                        [safe, band, freq] (int result)
    {
        if (safe == nullptr || result == 0)
            return;

        auto& s = safe->state;
        auto toggle = [&s, band] (const char* name)
        {
            const auto id = IDs::band (band, name);
            ParamHelpers::set (s, id, ParamHelpers::get (s, id) > 0.5f ? 0.0f : 1.0f);
        };

        if (result >= 100)
            ParamHelpers::set (s, IDs::band (band, IDs::type), (float) (result - 100));
        else if (result == 1) toggle (IDs::solo);
        else if (result == 2) toggle (IDs::mute);
        else if (result == 3) toggle (IDs::bypass);
        else if (result == 4)
        {
            const int nb = ParamHelpers::addBand (s, freq);
            if (nb >= 0)
                safe->selectBand (nb);
        }
        else if (result == 5)
        {
            ParamHelpers::removeBand (s, band);
            safe->selectBand (juce::jmin (band, ParamHelpers::numBands (s) - 1));
        }
        else if (result == 6)
            ParamHelpers::resetBand (s, band);
    });
}

} // namespace kiln
