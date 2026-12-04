#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "EQDsp.h"

// Klangbild Dynamik – dynamischer EQ mit vier Bändern.
// Jedes Band hört auf seinen eigenen Frequenzbereich und senkt ihn nur dann ab, wenn er die Schwelle
// überschreitet – Resonanzen, Dröhnen oder Schärfe werden gezähmt, ohne den Klang dauerhaft zu verbiegen.
class DynamikAudioProcessor : public juce::AudioProcessor
{
public:
    static constexpr int numBands = 4;

    DynamikAudioProcessor();
    ~DynamikAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    struct Preset { const char* name; std::vector<std::pair<const char*, float>> values; };
    static const std::vector<Preset>& presets();
    int getNumPrograms() override { return (int) presets().size(); }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Band-Typ: 0 = Tiefen-Shelf, 1/2 = Glocke, 3 = Höhen-Shelf
    static eq::Coeffs bandCoeffs (int band, double sr, double f, double q, double gainDb);
    static juce::String pid (const char* name, int band) { return juce::String (name) + juce::String (band + 1); }

    juce::AudioProcessorValueTreeState apvts;
    std::array<std::atomic<float>, numBands> currentGainDb {};   // aktuelle Absenkung je Band (für die Kurve)
    std::atomic<float> vuOut { 0 }, peakOut { 0 };

    // Analyse: letzte Ausgangssamples (mono) für das Spektrum
    static constexpr int fifoSize = 4096;
    std::array<float, fifoSize> fifo {};
    std::atomic<int> fifoWrite { 0 };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    struct Band
    {
        eq::Coeffs sideA, sideB;                       // Seitenkette (Bandpass bzw. Tief-/Hochpass)
        eq::BiquadState scA, scB;
        double env = 0;                                // Pegel im Band (quadratisch)
        double gainDb = 0;                             // aktuelle Absenkung (geglättet)
        eq::Coeffs main;
        std::array<eq::BiquadState, 2> st;
        float lastF = -1, lastQ = -1;
    };
    std::array<Band, numBands> bands;
    juce::SmoothedValue<float> smOut, smOn;
    float vuState = 0, vuCoef = 0.001f;
    int currentProgram = 0;
    double sr = 48000.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DynamikAudioProcessor)
};
