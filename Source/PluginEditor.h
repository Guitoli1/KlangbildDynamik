#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"
#include "VintageUI.h"
#include "RackStyle.h"

class DynamikAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit DynamikAudioProcessorEditor (DynamikAudioProcessor&);
    ~DynamikAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    // Frequenzgang (Ruhe- und aktuelle Kurve) plus Spektrum; Bandpunkte lassen sich waagerecht ziehen
    struct CurveView : public juce::Component
    {
        explicit CurveView (DynamikAudioProcessor& p) : proc (p) { spectrum.fill (-100.0f); }
        DynamikAudioProcessor& proc;
        static constexpr int fftOrder = 12, fftSize = 1 << fftOrder;
        juce::dsp::FFT fft { fftOrder };
        juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann };
        std::array<float, fftSize * 2> fftData {};
        std::array<float, fftSize / 2> spectrum {};
        std::array<float, DynamikAudioProcessor::numBands> gr {};
        int dragBand = -1;

        void update();
        float xOfF (float f) const;
        float fOfX (float x) const;
        juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (12.0f, 10.0f).withTrimmedTop (14.0f).withTrimmedLeft (24.0f).withTrimmedBottom (12.0f); }
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
    };

    struct Knob { juce::Slider slider; juce::String name; std::unique_ptr<SliderAttachment> attachment; };

    Knob& addKnob (const juce::String& paramID, const juce::String& name, const juce::String& steps = {});
    void setupSwitch (juce::ToggleButton& b, const juce::String& paramID, const juce::String& onText, const juce::String& offText, juce::Colour lamp);
    void timerCallback() override;
    void renderPanel();

    DynamikAudioProcessor& proc;
    RackLookAndFeel lnf;

    std::vector<std::unique_ptr<Knob>> knobs;
    juce::ToggleButton anaSwitch, onSwitch;
    CurveView view { proc };
    std::vector<std::unique_ptr<ButtonAttachment>> buttonAttachments;
    juce::ComboBox presetBox;

    static constexpr int rackW = 1280, rackH = 640;
    juce::Rectangle<int> nameplate, viewBezel, tagArea;
    std::array<juce::Rectangle<int>, 6> sections;
    std::array<juce::Rectangle<int>, 2> switchLabels;
    juce::Image panelImage;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DynamikAudioProcessorEditor)
};
