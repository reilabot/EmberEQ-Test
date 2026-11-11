#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include "DSP/EmberDSP.h"

class EmberEQAudioProcessor final : public juce::AudioProcessor
{
public:
    EmberEQAudioProcessor();
    ~EmberEQAudioProcessor() override = default;
    void prepareToPlay(double, int) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Ember EQ"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    // Four stacked, narrow 20 Hz boosts can ring for several seconds.
    double getTailLengthSeconds() const override { return 10.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;
    juce::AudioProcessorParameter* getBypassParameter() const override;
    bool popSpectrumBlock(std::array<float, 2048>&);

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> inputPeak{0.0f}, outputPeak{0.0f};

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout makeParameters();
    void process(juce::AudioBuffer<float>&, bool forceBypass);
    void pushSpectrum(const juce::AudioBuffer<float>&);
    struct BandParameters
    {
        std::atomic<float>* frequency{};
        std::atomic<float>* gain{};
        std::atomic<float>* q{};
        std::atomic<float>* enabled{};
    };
    std::array<BandParameters, 4> bandParameters;
    std::atomic<float> *drive{}, *tone{}, *mix{}, *output{}, *bypass{};
    ember::EqBank equalizer;
    ember::Saturator saturator;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    juce::dsp::DryWetMixer<float> dryWet{256};
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None> bypassDelay{256};
    juce::SmoothedValue<float> outputGain, bypassBlend;
    juce::AudioBuffer<float> bypassBuffer;
    int preparedBlockSize = 0;
    juce::AbstractFifo spectrumFifo{8192};
    std::array<float, 8192> spectrumData{};
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EmberEQAudioProcessor)
};
