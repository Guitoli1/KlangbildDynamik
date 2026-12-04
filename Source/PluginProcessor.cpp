#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ScaledEditor.h"

namespace
{
using APF = juce::AudioParameterFloat;
using Attr = juce::AudioParameterFloatAttributes;
juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }
Attr withText (std::function<juce::String (float)> f)
{
    return Attr().withStringFromValueFunction ([f] (float v, int) { return f (v); })
                 .withValueFromStringFunction ([] (const juce::String& s) { return s.getFloatValue(); });
}
Attr db() { return withText ([] (float v) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"; }); }
Attr hz() { return withText ([] (float v) { return v >= 1000.0f ? juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; }); }
Attr qq() { return withText ([] (float v) { return juce::String (v, 2); }); }
Attr pcu() { return withText ([] (float v) { return juce::String (juce::roundToInt (v)) + " %"; }); }

juce::NormalisableRange<float> freqRange()
{
    juce::NormalisableRange<float> r (20.0f, 20000.0f, 0.1f);
    r.setSkewForCentre (630.0f);
    return r;
}

constexpr float defF[4] = { 120.0f, 350.0f, 3000.0f, 7500.0f };
constexpr float defQ[4] = { 0.7f, 1.2f, 2.0f, 0.7f };
constexpr float defT[4] = { -24.0f, -26.0f, -32.0f, -34.0f };
constexpr float defD[4] = { 0.0f, -6.0f, -6.0f, 0.0f };

eq::Coeffs makeBandPass (double sr, double f, double q)
{
    const double w0 = 2.0 * eq::pi * f / sr, cw = std::cos (w0);
    const double alpha = std::sin (w0) / (2.0 * q);
    return eq::normalise (alpha, 0.0, -alpha, 1 + alpha, -2 * cw, 1 - alpha);
}
}

eq::Coeffs DynamikAudioProcessor::bandCoeffs (int band, double sampleRate, double f, double q, double gainDb)
{
    f = juce::jlimit (10.0, sampleRate * 0.45, f);
    if (band == 0) return eq::makeLowShelf (sampleRate, f, juce::jlimit (0.4, 1.4, q), gainDb);
    if (band == 3) return eq::makeHighShelf (sampleRate, f, juce::jlimit (0.4, 1.4, q), gainDb);
    return eq::makePeak (sampleRate, f, q, gainDb);
}

juce::AudioProcessorValueTreeState::ParameterLayout DynamikAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    const char* bandNames[] = { "Tiefen", "Mitten 1", "Mitten 2", "" };
    for (int b = 0; b < numBands; ++b)
    {
        const juce::String bn = b == 3 ? u8 ("H\xc3\xb6hen") : juce::String (bandNames[b]);
        l.add (std::make_unique<APF> (juce::ParameterID { pid ("f", b), 1 }, bn + " Frequenz", freqRange(), defF[b], hz()));
        l.add (std::make_unique<APF> (juce::ParameterID { pid ("q", b), 1 }, bn + u8 (" G\xc3\xbcte"),
                                      juce::NormalisableRange<float> (0.3f, 8.0f, 0.01f, 0.45f), defQ[b], qq()));
        l.add (std::make_unique<APF> (juce::ParameterID { pid ("thr", b), 1 }, bn + " Schwelle",
                                      juce::NormalisableRange<float> (-60.0f, 0.0f, 0.1f), defT[b], db()));
        l.add (std::make_unique<APF> (juce::ParameterID { pid ("depth", b), 1 }, bn + " Tiefe",
                                      juce::NormalisableRange<float> (-18.0f, 0.0f, 0.1f), defD[b], db()));
    }
    l.add (std::make_unique<APF> (juce::ParameterID { "speed", 1 }, "Tempo", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, pcu()));
    l.add (std::make_unique<APF> (juce::ParameterID { "out", 1 }, "Ausgang", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, db()));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "ana", 1 }, "Analyse", true));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "on", 1 }, "Dynamik an", true));
    return l;
}

const std::vector<DynamikAudioProcessor::Preset>& DynamikAudioProcessor::presets()
{
    // je Band: Frequenz, Güte, Schwelle, Tiefe
    using B = std::array<float, 4>;
    auto P = [] (const char* n, B b1, B b2, B b3, B b4, float speed, float out)
    {
        Preset p { n, {} };
        const B bs[] = { b1, b2, b3, b4 };
        static const char* keys[4][4] = { { "f1", "q1", "thr1", "depth1" }, { "f2", "q2", "thr2", "depth2" },
                                          { "f3", "q3", "thr3", "depth3" }, { "f4", "q4", "thr4", "depth4" } };
        for (int b = 0; b < 4; ++b)
            for (int k = 0; k < 4; ++k)
                p.values.push_back ({ keys[b][k], bs[b][(size_t) k] });
        p.values.push_back ({ "speed", speed });
        p.values.push_back ({ "out", out });
        return p;
    };
    static const std::vector<Preset> p = {
        P ("Standard",                                          { 120, 0.7f, -24, 0 },   { 350, 1.2f, -26, -6 },  { 3000, 2, -32, -6 },    { 7500, 0.7f, -34, 0 },   50, 0),
        P ("Gesang \xe2\x80\x93 Sch\xc3\xa4rfe weg",            { 120, 0.7f, -24, 0 },   { 300, 1.0f, -24, -3 },  { 3200, 2.5f, -34, -7 }, { 8000, 0.7f, -38, -4 },  40, 0),
        P ("Gesang \xe2\x80\x93 De-Esser",                      { 120, 0.7f, -24, 0 },   { 350, 1.2f, -26, 0 },   { 3000, 2, -32, 0 },     { 6500, 0.8f, -36, -10 }, 25, 0),
        P ("Gesang \xe2\x80\x93 N\xc3\xa4he ohne Wummern",      { 160, 0.7f, -22, -6 },  { 280, 1.4f, -26, -3 },  { 3000, 2, -32, 0 },     { 7500, 0.7f, -34, 0 },   55, 0),
        P ("Akustikgitarre \xe2\x80\x93 Dr\xc3\xb6hnen weg",    { 110, 0.7f, -22, -4 },  { 220, 2.5f, -28, -8 },  { 2500, 2, -32, -3 },    { 7500, 0.7f, -34, 0 },   50, 0),
        P ("E-Gitarre \xe2\x80\x93 Fizz z\xc3\xa4hmen",         { 120, 0.7f, -24, 0 },   { 400, 1.2f, -26, -3 },  { 3800, 2.2f, -34, -6 }, { 7000, 0.7f, -40, -8 },  45, 0),
        P ("Bass \xe2\x80\x93 Bauch kontrollieren",             { 90, 0.8f, -18, -6 },   { 250, 1.5f, -22, -4 },  { 900, 1.5f, -28, 0 },   { 5000, 0.7f, -34, 0 },   60, 0),
        P ("Drums \xe2\x80\x93 Becken b\xc3\xa4ndigen",         { 120, 0.7f, -24, 0 },   { 450, 1.2f, -26, -3 },  { 4500, 1.5f, -30, -4 }, { 9000, 0.7f, -34, -7 },  35, 0),
        P ("Summe \xe2\x80\x93 sanft gl\xc3\xa4tten",           { 80, 0.7f, -16, -2 },   { 300, 0.9f, -22, -2 },  { 2800, 1.5f, -28, -2 }, { 9000, 0.7f, -32, -2 },  65, 0),
        P ("Nur Analyse",                                       { 120, 0.7f, -24, 0 },   { 350, 1.2f, -26, 0 },   { 3000, 2, -32, 0 },     { 7500, 0.7f, -34, 0 },   50, 0),
    };
    return p;
}

void DynamikAudioProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) presets().size()))
        return;
    currentProgram = index;
    for (auto& [id, value] : presets()[(size_t) index].values)
        if (auto* param = apvts.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (value));
}

const juce::String DynamikAudioProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, (int) presets().size()) ? u8 (presets()[(size_t) index].name) : juce::String();
}

DynamikAudioProcessor::DynamikAudioProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "KlangbildDynamik", createLayout())
{
    for (auto& g : currentGainDb) g.store (0.0f);
}

bool DynamikAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

void DynamikAudioProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    for (auto& b : bands)
    {
        b.scA.reset(); b.scB.reset();
        for (auto& s : b.st) s.reset();
        b.env = 0; b.gainDb = 0; b.lastF = b.lastQ = -1;
        b.main = bandCoeffs (0, sr, 1000, 0.7, 0.0);
    }
    for (auto* s : { &smOut, &smOn }) s->reset (sr, 0.03);
    smOut.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("out")->load()));
    smOn.setCurrentAndTargetValue (apvts.getRawParameterValue ("on")->load() > 0.5f ? 1.0f : 0.0f);
    vuCoef = (float) (1.0 - std::exp (-1.0 / (0.01 * sr)));
    vuState = 0;
}

void DynamikAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels(), outCh = juce::jmin (2, getTotalNumOutputChannels());
    if (n == 0 || outCh == 0) return;
    if (inCh == 1 && outCh == 2) buffer.copyFrom (1, 0, buffer, 0, 0, n);

    // Tempo: 0 % = langsam (Attack 20 ms, Release 400 ms) … 100 % = schnell (1 ms / 25 ms)
    const double sp = apvts.getRawParameterValue ("speed")->load() * 0.01;
    const double atkMs = 20.0 * std::pow (0.05, sp), relMs = 400.0 * std::pow (0.0625, sp);
    const double aC = 1.0 - std::exp (-1.0 / (atkMs * 0.001 * sr));
    const double rC = 1.0 - std::exp (-1.0 / (relMs * 0.001 * sr));

    struct BP { float f, q, thr, depth; };
    std::array<BP, numBands> bp {};
    for (int b = 0; b < numBands; ++b)
    {
        bp[(size_t) b] = { apvts.getRawParameterValue (pid ("f", b))->load(), apvts.getRawParameterValue (pid ("q", b))->load(),
                           apvts.getRawParameterValue (pid ("thr", b))->load(), apvts.getRawParameterValue (pid ("depth", b))->load() };
        auto& band = bands[(size_t) b];
        if (! juce::exactlyEqual (bp[(size_t) b].f, band.lastF) || ! juce::exactlyEqual (bp[(size_t) b].q, band.lastQ))
        {
            const double f = juce::jlimit (10.0, sr * 0.45, (double) bp[(size_t) b].f);
            if (b == 0)      band.sideA = band.sideB = eq::makeLowPass (sr, f * 1.2, 0.6);
            else if (b == 3) band.sideA = band.sideB = eq::makeHighPass (sr, f * 0.85, 0.6);
            else             band.sideA = band.sideB = makeBandPass (sr, f, juce::jmax (0.5, (double) bp[(size_t) b].q * 0.8));
            band.lastF = bp[(size_t) b].f; band.lastQ = bp[(size_t) b].q;
            band.main = bandCoeffs (b, sr, f, bp[(size_t) b].q, band.gainDb);
        }
    }
    smOut.setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("out")->load()));
    smOn.setTargetValue (apvts.getRawParameterValue ("on")->load() > 0.5f ? 1.0f : 0.0f);

    float* c[2] = { buffer.getWritePointer (0), outCh > 1 ? buffer.getWritePointer (1) : nullptr };
    std::array<float, numBands> maxRed {};
    float pk = 0;
    int fw = fifoWrite.load (std::memory_order_relaxed);
    constexpr double knee = 6.0, slope = 1.0 - 1.0 / 3.0;   // 3:1, weiches Knie

    for (int i = 0; i < n; ++i)
    {
        const float xl = c[0][i], xr = c[1] != nullptr ? c[1][i] : xl;
        const float mono = 0.5f * (xl + xr);
        const bool update = (i & 15) == 0;
        for (int b = 0; b < numBands; ++b)
        {
            auto& band = bands[(size_t) b];
            const double s = band.scB.process (band.sideB, band.scA.process (band.sideA, mono));
            const double p = s * s;
            band.env += (p - band.env) * (p > band.env ? aC : rC);
            if (update)
            {
                const auto& P = bp[(size_t) b];
                double target = 0.0;
                if (P.depth < -0.05f)
                {
                    const double lev = 10.0 * std::log10 (band.env + 1e-12) + 3.0;   // RMS → Spitzen-Äquivalent
                    const double over = lev - P.thr;
                    double red = 0.0;
                    if (over > knee * 0.5)       red = over * slope;
                    else if (over > -knee * 0.5) red = slope * (over + knee * 0.5) * (over + knee * 0.5) / (2.0 * knee);
                    target = -juce::jmin ((double) -P.depth, red);
                }
                band.gainDb += (target - band.gainDb) * 0.5;   // kleine Glättung zwischen den Koeffizienten-Schritten
                if (std::abs (target - band.gainDb) < 0.01) band.gainDb = target;
                band.main = bandCoeffs (b, sr, P.f, P.q, band.gainDb);
                maxRed[(size_t) b] = juce::jmin (maxRed[(size_t) b], (float) band.gainDb);
            }
        }
        const float og = smOut.getNextValue(), on = smOn.getNextValue();
        float outMono = 0;
        for (int k = 0; k < outCh; ++k)
        {
            if (c[k] == nullptr) continue;
            const float x = c[k][i];
            float y = x;
            for (auto& band : bands)
                y = band.st[(size_t) k].process (band.main, y);
            y *= og;
            const float out = x + (y - x) * on;
            c[k][i] = out;
            outMono += out;
            pk = juce::jmax (pk, std::abs (out));
            if (k == 0) vuState += (std::abs (out) - vuState) * vuCoef;
        }
        fifo[(size_t) fw] = outMono / (float) outCh;
        fw = (fw + 1) & (fifoSize - 1);
    }
    fifoWrite.store (fw, std::memory_order_release);
    for (int b = 0; b < numBands; ++b)
        currentGainDb[(size_t) b].store (maxRed[(size_t) b]);
    vuOut.store (vuState);
    peakOut.store (juce::jmax (pk, peakOut.load()));
}

void DynamikAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void DynamikAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto tree = juce::ValueTree::fromXml (*xml);
    currentProgram = juce::jlimit (0, getNumPrograms() - 1, (int) tree.getProperty ("program", 0));
    apvts.replaceState (tree);
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            rp->setValueNotifyingHost (rp->convertTo0to1 (rp->convertFrom0to1 (rp->getValue())));
}

juce::AudioProcessorEditor* DynamikAudioProcessor::createEditor() { return new kb::ScaledEditor (*this, new DynamikAudioProcessorEditor (*this)); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DynamikAudioProcessor(); }
