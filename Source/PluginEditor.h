#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <memory>

class EmberEQAudioProcessor;
class EmberLookAndFeel;
class EmberEQGraph;

class EmberEQAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                          private juce::Timer
{
public:
    explicit EmberEQAudioProcessorEditor (EmberEQAudioProcessor&);
    ~EmberEQAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    void timerCallback() override;
    void selectBand (int index);
    void drawMeter (juce::Graphics&, juce::Rectangle<float>, float value,
                    const juce::String& name);

    EmberEQAudioProcessor& processor;
    std::unique_ptr<EmberLookAndFeel> theme;
    std::unique_ptr<EmberEQGraph> graph;
    std::array<juce::Slider, 4> mainKnobs;
    std::array<std::unique_ptr<SliderAttachment>, 4> mainAttachments;
    std::array<juce::TextButton, 4> bandButtons;
    juce::Slider frequency, gain, q;
    std::unique_ptr<SliderAttachment> frequencyAttachment, gainAttachment, qAttachment;
    juce::ToggleButton bandEnabled { "Enabled" };
    std::unique_ptr<ButtonAttachment> enabledAttachment;
    juce::TextButton bypassButton { "BYPASS" };
    std::unique_ptr<ButtonAttachment> bypassAttachment;
    juce::TooltipWindow tooltips { this, 650 };
    int selectedBand = 0;
    float displayInput = 0.0f, displayOutput = 0.0f;
    juce::dsp::FFT fft { 11 };
    juce::dsp::WindowingFunction<float> fftWindow {
        2048, juce::dsp::WindowingFunction<float>::hann, true };
    std::array<float, 2048> fftBlock {};
    std::array<float, 4096> fftData {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EmberEQAudioProcessorEditor)
};
