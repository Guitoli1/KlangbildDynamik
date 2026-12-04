#include "PluginEditor.h"

using namespace vintage;

namespace
{
juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }
const juce::Colour bandCol[] = { juce::Colour (0xffe7b45a), juce::Colour (0xff8cc4ec), juce::Colour (0xff9ed58a), juce::Colour (0xffe88a8a) };
constexpr float dbRange = 18.0f;
}

//==============================================================================
DynamikAudioProcessorEditor::DynamikAudioProcessorEditor (DynamikAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);

    for (int b = 0; b < DynamikAudioProcessor::numBands; ++b)
    {
        addKnob (DynamikAudioProcessor::pid ("f", b), "FREQUENZ (HZ)", "20||630||20k");
        addKnob (DynamikAudioProcessor::pid ("q", b), (b == 0 || b == 3) ? u8 ("STEILHEIT") : u8 ("G\xc3\x9cTE"), "0,3||||8");
        addKnob (DynamikAudioProcessor::pid ("thr", b), "SCHWELLE", u8 ("\xe2\x88\x92" "60|\xe2\x88\x92" "45|\xe2\x88\x92" "30|\xe2\x88\x92" "15|0"));
        addKnob (DynamikAudioProcessor::pid ("depth", b), "TIEFE (DB)", u8 ("\xe2\x88\x92" "18|||\xe2\x88\x92" "6|0"));
    }
    addKnob ("speed", "TEMPO", "LANGSAM||||SCHNELL");
    addKnob ("out", "AUSGANG (DB)", u8 ("\xe2\x88\x92" "12|\xe2\x88\x92" "6|0|+6|+12"));

    setupSwitch (anaSwitch, "ana", "AN", "AUS", lampAmber);
    setupSwitch (onSwitch, "on", "AN", "AUS", lampRed);
    addAndMakeVisible (view);

    for (int i = 0; i < proc.getNumPrograms(); ++i)
        presetBox.addItem (proc.getProgramName (i), i + 1);
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this] { proc.setCurrentProgram (presetBox.getSelectedId() - 1); };
    addAndMakeVisible (presetBox);

    rack::styleToggle (anaSwitch);
    rack::styleToggle (onSwitch);
    setSize (rackW, rackH);
    startTimerHz (30);
}

DynamikAudioProcessorEditor::~DynamikAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

DynamikAudioProcessorEditor::Knob& DynamikAudioProcessorEditor::addKnob (const juce::String& paramID, const juce::String& name, const juce::String& steps)
{
    auto k = std::make_unique<Knob>();
    k->name = name;
    k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    k->slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
    k->slider.setMouseDragSensitivity (220);
    if (steps.isNotEmpty())
        k->slider.getProperties().set ("stepLabels", steps);
    addAndMakeVisible (k->slider);
    k->attachment = std::make_unique<SliderAttachment> (proc.apvts, paramID, k->slider);
    if (auto* rp = proc.apvts.getParameter (paramID))
    {
        k->slider.setDoubleClickReturnValue (true, rp->convertFrom0to1 (rp->getDefaultValue()));
        k->slider.setTooltip (rp->getName (64));
        k->slider.textFromValueFunction = [rp] (double v) { return rp->getText (rp->convertTo0to1 ((float) v), 32); };
    }
    knobs.push_back (std::move (k));
    return *knobs.back();
}

void DynamikAudioProcessorEditor::setupSwitch (juce::ToggleButton& b, const juce::String& paramID,
                                               const juce::String& onText, const juce::String& offText, juce::Colour lamp)
{
    b.setButtonText ("x");
    b.getProperties().set ("onText", onText);
    b.getProperties().set ("offText", offText);
    b.getProperties().set ("lamp", (int) lamp.getARGB());
    addAndMakeVisible (b);
    buttonAttachments.push_back (std::make_unique<ButtonAttachment> (proc.apvts, paramID, b));
}

void DynamikAudioProcessorEditor::timerCallback()
{
    view.update();
    view.repaint();
    if (presetBox.getSelectedId() != proc.getCurrentProgram() + 1)
        presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
}

//==============================================================================
float DynamikAudioProcessorEditor::CurveView::xOfF (float f) const
{
    const auto p = plot();
    return p.getX() + p.getWidth() * std::log (f / 20.0f) / std::log (1000.0f);
}

float DynamikAudioProcessorEditor::CurveView::fOfX (float x) const
{
    const auto p = plot();
    return 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, (x - p.getX()) / p.getWidth()));
}

void DynamikAudioProcessorEditor::CurveView::update()
{
    for (int b = 0; b < DynamikAudioProcessor::numBands; ++b)
    {
        const float v = proc.currentGainDb[(size_t) b].load();
        gr[(size_t) b] = v < gr[(size_t) b] ? v : gr[(size_t) b] + (v - gr[(size_t) b]) * 0.35f;
    }
    if (proc.apvts.getRawParameterValue ("ana")->load() < 0.5f)
    {
        spectrum.fill (-100.0f);
        return;
    }
    const int w = proc.fifoWrite.load (std::memory_order_acquire);
    for (int i = 0; i < fftSize; ++i)
        fftData[(size_t) i] = proc.fifo[(size_t) ((w + i) & (DynamikAudioProcessor::fifoSize - 1))];
    std::fill (fftData.begin() + fftSize, fftData.end(), 0.0f);
    window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);
    fft.performFrequencyOnlyForwardTransform (fftData.data());
    for (size_t i = 0; i < spectrum.size(); ++i)
    {
        const float dbv = juce::Decibels::gainToDecibels (fftData[i] * 4.0f / (float) fftSize, -100.0f);
        spectrum[i] = dbv > spectrum[i] ? dbv : spectrum[i] + (dbv - spectrum[i]) * 0.25f;
    }
}

void DynamikAudioProcessorEditor::CurveView::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff10161b), 0, 0, juce::Colour (0xff090c0f), 0, b.getBottom(), false));
    g.fillRoundedRectangle (b, 6.0f);
    const juce::Colour txt (0x99e8dcc0), grid (0x22e8dcc0);
    const auto p = plot();
    const double sr = proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0;
    auto yOf = [&] (float dbv) { return p.getCentreY() - 0.25f * p.getHeight() - juce::jlimit (-dbRange, 6.0f, dbv) / dbRange * p.getHeight() * 0.7f; };

    g.setFont (juce::FontOptions (10.0f).withStyle ("Bold"));
    g.setColour (txt);
    g.drawText ("FREQUENZGANG", b.reduced (14.0f, 5.0f).withHeight (14.0f), juce::Justification::centredLeft);
    g.drawText (proc.apvts.getRawParameterValue ("ana")->load() > 0.5f ? "SPEKTRUM AN" : "SPEKTRUM AUS", b.reduced (14.0f, 5.0f).withHeight (14.0f), juce::Justification::centredRight);

    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float x = xOfF (f);
        g.setColour (grid);
        g.drawVerticalLine ((int) x, p.getY(), p.getBottom());
        g.setColour (txt);
        g.drawText (f >= 1000.0f ? juce::String ((int) (f / 1000.0f)) + "k" : juce::String ((int) f),
                    juce::Rectangle<float> (x - 20.0f, p.getBottom() + 1.0f, 40.0f, 12.0f), juce::Justification::centred);
    }
    for (float dbv : { 6.0f, 0.0f, -6.0f, -12.0f, -18.0f })
    {
        g.setColour (juce::exactlyEqual (dbv, 0.0f) ? juce::Colour (0x55e8dcc0) : grid);
        g.drawHorizontalLine ((int) yOf (dbv), p.getX(), p.getRight());
        g.setColour (txt);
        g.drawText ((dbv > 0 ? "+" : "") + juce::String ((int) dbv), juce::Rectangle<float> (p.getX() - 28.0f, yOf (dbv) - 6.0f, 24.0f, 12.0f), juce::Justification::centredRight);
    }

    // Spektrum (grau, unten)
    if (proc.apvts.getRawParameterValue ("ana")->load() > 0.5f)
    {
        juce::Path sp;
        sp.startNewSubPath (p.getX(), p.getBottom());
        const float binHz = (float) sr / (float) fftSize;
        for (float x = p.getX(); x <= p.getRight(); x += 2.0f)
        {
            const float f0 = fOfX (x), f1 = fOfX (x + 2.0f);
            int i0 = juce::jlimit (1, fftSize / 2 - 1, (int) (f0 / binHz)), i1 = juce::jlimit (i0, fftSize / 2 - 1, (int) (f1 / binHz));
            float m = -100.0f;
            for (int i = i0; i <= i1; ++i) m = juce::jmax (m, spectrum[(size_t) i]);
            const float tilt = 3.0f * std::log2 (f0 / 1000.0f);   // +3 dB/Oktave, damit Musik flach aussieht
            const float v = juce::jlimit (0.0f, 1.0f, (m + tilt + 84.0f) / 72.0f);
            sp.lineTo (x, p.getBottom() - v * p.getHeight());
        }
        sp.lineTo (p.getRight(), p.getBottom());
        sp.closeSubPath();
        g.setColour (juce::Colours::white.withAlpha (0.09f));
        g.fillPath (sp);
    }

    // Kurven: gestrichelt = größtmögliche Absenkung, durchgezogen = jetzt
    std::array<eq::Coeffs, 4> full, now;
    std::array<float, 4> fr {}, th {};
    std::array<bool, 4> active {};
    for (int bnd = 0; bnd < 4; ++bnd)
    {
        const float f = proc.apvts.getRawParameterValue (DynamikAudioProcessor::pid ("f", bnd))->load();
        const float q = proc.apvts.getRawParameterValue (DynamikAudioProcessor::pid ("q", bnd))->load();
        const float d = proc.apvts.getRawParameterValue (DynamikAudioProcessor::pid ("depth", bnd))->load();
        th[(size_t) bnd] = proc.apvts.getRawParameterValue (DynamikAudioProcessor::pid ("thr", bnd))->load();
        fr[(size_t) bnd] = f;
        active[(size_t) bnd] = d < -0.05f;
        full[(size_t) bnd] = DynamikAudioProcessor::bandCoeffs (bnd, sr, f, q, d);
        now[(size_t) bnd] = DynamikAudioProcessor::bandCoeffs (bnd, sr, f, q, gr[(size_t) bnd]);
    }
    auto magDb = [&] (const eq::Coeffs& c, double f)
    {
        const std::complex<double> z = std::polar (1.0, -2.0 * eq::pi * f / sr);
        const auto h = (c.b0 + c.b1 * z + c.b2 * z * z) / (1.0 + c.a1 * z + c.a2 * z * z);
        return 20.0 * std::log10 (std::abs (h) + 1e-12);
    };
    auto curve = [&] (const std::array<eq::Coeffs, 4>& cs, int only)
    {
        juce::Path path;
        for (float x = p.getX(); x <= p.getRight(); x += 1.5f)
        {
            double sum = 0;
            for (int bnd = 0; bnd < 4; ++bnd)
                if (only < 0 || only == bnd) sum += magDb (cs[(size_t) bnd], fOfX (x));
            const float y = yOf ((float) sum);
            if (x <= p.getX()) path.startNewSubPath (x, y); else path.lineTo (x, y);
        }
        return path;
    };
    for (int bnd = 0; bnd < 4; ++bnd)
    {
        if (! active[(size_t) bnd]) continue;
        juce::Path dashed;
        const float dl[] = { 4.0f, 4.0f };
        juce::PathStrokeType (1.2f).createDashedStroke (dashed, curve (full, bnd), dl, 2);
        g.setColour (bandCol[bnd].withAlpha (0.55f));
        g.fillPath (dashed);
    }
    auto nowPath = curve (now, -1);
    g.setColour (juce::Colour (0xffe8dcc0));
    g.strokePath (nowPath, juce::PathStrokeType (2.2f));

    // Bandpunkte mit Absenkungsbalken
    for (int bnd = 0; bnd < 4; ++bnd)
    {
        const float x = xOfF (juce::jlimit (20.0f, 20000.0f, fr[(size_t) bnd]));
        const float y0 = yOf (0.0f), y1 = yOf (gr[(size_t) bnd]);
        const auto col = bandCol[bnd].withMultipliedAlpha (active[(size_t) bnd] ? 1.0f : 0.4f);
        if (y1 > y0 + 0.5f)
        {
            g.setColour (col.withAlpha (0.35f));
            g.fillRect (juce::Rectangle<float> (x - 5.0f, y0, 10.0f, y1 - y0));
        }
        g.setColour (col);
        g.fillEllipse (juce::Rectangle<float> (14.0f, 14.0f).withCentre ({ x, y1 }));
        g.setColour (juce::Colour (0xff10161b));
        g.setFont (juce::FontOptions (10.0f).withStyle ("Bold"));
        g.drawText (juce::String (bnd + 1), juce::Rectangle<float> (14.0f, 14.0f).withCentre ({ x, y1 }), juce::Justification::centred);
    }
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, 1.0f);
}

void DynamikAudioProcessorEditor::CurveView::mouseDown (const juce::MouseEvent& e)
{
    dragBand = -1;
    float best = 18.0f;
    for (int bnd = 0; bnd < 4; ++bnd)
    {
        const float f = proc.apvts.getRawParameterValue (DynamikAudioProcessor::pid ("f", bnd))->load();
        const float d = std::abs (xOfF (f) - (float) e.x);
        if (d < best) { best = d; dragBand = bnd; }
    }
    if (dragBand >= 0)
        if (auto* rp = proc.apvts.getParameter (DynamikAudioProcessor::pid ("f", dragBand)))
            rp->beginChangeGesture();
}

void DynamikAudioProcessorEditor::CurveView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragBand < 0) return;
    if (auto* rp = proc.apvts.getParameter (DynamikAudioProcessor::pid ("f", dragBand)))
        rp->setValueNotifyingHost (rp->convertTo0to1 (fOfX ((float) e.x)));
}

void DynamikAudioProcessorEditor::CurveView::mouseUp (const juce::MouseEvent&)
{
    if (dragBand >= 0)
        if (auto* rp = proc.apvts.getParameter (DynamikAudioProcessor::pid ("f", dragBand)))
            rp->endChangeGesture();
    dragBand = -1;
}

//==============================================================================
void DynamikAudioProcessorEditor::renderPanel()
{
    panelImage = rack::renderPanel (rackW, rackH, 37);
    juce::Graphics g (panelImage);
    const char* titles[] = { "FREQUENZGANG", "GESAMT", "BAND 1 \xc2\xb7 TIEFEN", "BAND 2 \xc2\xb7 MITTEN", "BAND 3 \xc2\xb7 MITTEN", "BAND 4 \xc2\xb7 H\xc3\x96HEN" };
    for (size_t i = 0; i < sections.size(); ++i)
        rack::drawSection (g, sections[i], u8 (titles[i]), lnf);
    for (int bnd = 0; bnd < 4; ++bnd)
    {
        const auto s = sections[(size_t) bnd + 2];
        g.setColour (bandCol[bnd]);
        g.fillEllipse (juce::Rectangle<float> (9.0f, 9.0f).withCentre ({ (float) s.getRight() - 16.0f, (float) s.getY() + 14.0f }));
    }
    rack::drawBezel (g, viewBezel, 8.0f);
    for (auto& k : knobs)
        rack::drawKnobLabel (g, k->slider, k->name, lnf, 11.0f);
    const juce::String names[] = { "SPEKTRUM", "DYNAMIK" };
    for (size_t i = 0; i < 2; ++i)
        rack::drawLabel (g, names[i], switchLabels[i].toFloat(), lnf, 11.0f, juce::Justification::centredLeft);
    rack::drawNameplate (g, nameplate, "DYNAMIK", rack::u8 ("DYNAMISCHER EQ"), lnf);
    rack::drawLabel (g, "PROGRAMM", presetBox.getBounds().toFloat().withY ((float) presetBox.getY() - 16.0f).withHeight (14.0f), lnf, 11.0f, juce::Justification::centredLeft);
    rack::drawTypeTag (g, rack::u8 ("TYP KB-85  \xc2\xb7  NR. 1204"), tagArea, lnf);
}

void DynamikAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.drawImageAt (panelImage, 0, 0);
}

void DynamikAudioProcessorEditor::resized()
{
    const int top = 30, bottom = rackH - 34;
    const int topH = 262;
    sections[0] = { 72, top, 762, topH };
    sections[1] = { 846, top, 184, topH };
    const int ry = top + topH + 18, rh = bottom - ry;
    const int bw = (1030 - 72 - 3 * 12) / 4;
    for (int bnd = 0; bnd < 4; ++bnd)
        sections[(size_t) bnd + 2] = { 72 + bnd * (bw + 12), ry, bw, rh };

    viewBezel = sections[0].reduced (14).withTrimmedTop (20);
    view.setBounds (viewBezel.reduced (8));

    for (int bnd = 0; bnd < 4; ++bnd)
    {
        const auto s = sections[(size_t) bnd + 2];
        const int cw = s.getWidth() / 2;
        for (int k = 0; k < 4; ++k)
        {
            const int cx = s.getX() + cw * (k % 2) + cw / 2;
            const int cy = ry + 30 + 52 + (k / 2) * 128;
            knobs[(size_t) (bnd * 4 + k)]->slider.setBounds (juce::Rectangle<int> (96, 96).withCentre ({ cx, cy }));
        }
    }
    knobs[16]->slider.setBounds (juce::Rectangle<int> (96, 96).withCentre ({ sections[1].getCentreX(), top + 30 + 50 }));
    knobs[17]->slider.setBounds (juce::Rectangle<int> (96, 96).withCentre ({ sections[1].getCentreX(), top + 30 + 50 + 120 }));

    const int colX = 1046, colW = rackW - 56 - 16 - colX;
    nameplate = { colX, top - 8, colW, 88 };
    presetBox.setBounds (colX, top + 112, colW, 28);
    juce::ToggleButton* sws[] = { &anaSwitch, &onSwitch };
    for (int i = 0; i < 2; ++i)
    {
        const int y = top + 168 + i * 84;
        switchLabels[(size_t) i] = { colX + 4, y, colW, 14 };
        sws[i]->setBounds (colX + 4, y + 18, 150, 40);
    }
    tagArea = { colX - 60, rackH - 28, colW + 60, 16 };
    renderPanel();
}
