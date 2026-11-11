#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

namespace
{
float safeValue(const std::atomic<float>* parameter, float low, float high, float fallback)
{
    const float value = parameter->load(std::memory_order_relaxed);
    return std::isfinite(value) ? juce::jlimit(low, high, value) : fallback;
}
void accumulatePeak(std::atomic<float>& meter, float peak)
{
    auto previous = meter.load(std::memory_order_relaxed);
    while (previous < peak && !meter.compare_exchange_weak(previous, peak, std::memory_order_relaxed)) {}
}
}

juce::AudioProcessorValueTreeState::ParameterLayout EmberEQAudioProcessor::makeParameters()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto addFloat = [&layout](const juce::String& id, const juce::String& name,
                             juce::NormalisableRange<float> range, float initial,
                             const juce::String& unit)
    {
        layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{id, 1}, name,
                   range, initial, juce::AudioParameterFloatAttributes().withLabel(unit)));
    };
    addFloat("drive", "Drive", {0.0f, 24.0f, 0.01f}, 0.0f, "dB");
    addFloat("tone", "Tone", {-100.0f, 100.0f, 0.1f}, 0.0f, "%");
    addFloat("mix", "Mix", {0.0f, 100.0f, 0.1f}, 100.0f, "%");
    addFloat("output", "Output", {-24.0f, 12.0f, 0.01f}, 0.0f, "dB");
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"bypass", 1}, "Bypass", false));
    constexpr float frequencies[]{100.0f, 500.0f, 2500.0f, 10000.0f};
    for (int band = 0; band < 4; ++band)
    {
        const auto prefix = "band" + juce::String(band + 1);
        const auto name = "Band " + juce::String(band + 1) + " ";
        juce::NormalisableRange<float> frequencyRange{20.0f, 20000.0f, 0.01f};
        frequencyRange.setSkewForCentre(1000.0f);
        addFloat(prefix + "Freq", name + "Frequency", frequencyRange, frequencies[band], "Hz");
        addFloat(prefix + "Gain", name + "Gain", {-18.0f, 18.0f, 0.01f}, 0.0f, "dB");
        juce::NormalisableRange<float> qRange{0.2f, 10.0f, 0.001f};
        qRange.setSkewForCentre(1.0f);
        addFloat(prefix + "Q", name + "Q", qRange, 0.707f, "");
        layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{prefix + "Enabled", 1},
                                                            name + "Enabled", true));
    }
    return layout;
}

EmberEQAudioProcessor::EmberEQAudioProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                     .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "EmberEQState", makeParameters())
{
    drive = apvts.getRawParameterValue("drive");
    tone = apvts.getRawParameterValue("tone");
    mix = apvts.getRawParameterValue("mix");
    output = apvts.getRawParameterValue("output");
    bypass = apvts.getRawParameterValue("bypass");
    for (int i = 0; i < 4; ++i)
    {
        const auto prefix = "band" + juce::String(i + 1);
        bandParameters[static_cast<size_t>(i)] = {apvts.getRawParameterValue(prefix + "Freq"),
            apvts.getRawParameterValue(prefix + "Gain"), apvts.getRawParameterValue(prefix + "Q"),
            apvts.getRawParameterValue(prefix + "Enabled")};
    }
}

bool EmberEQAudioProcessor::isBusesLayoutSupported(const BusesLayout& layout) const
{
    return (layout.getMainOutputChannelSet() == juce::AudioChannelSet::mono()
            || layout.getMainOutputChannelSet() == juce::AudioChannelSet::stereo())
           && layout.getMainInputChannelSet() == layout.getMainOutputChannelSet();
}

void EmberEQAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    preparedBlockSize = juce::jmax(1, samplesPerBlock);
    const auto channels = static_cast<size_t>(getTotalNumInputChannels());
    oversampling = std::make_unique<juce::dsp::Oversampling<float>>(channels);
    oversampling->clearOversamplingStages();
    // FIR orders 118/78 and 50/38 give exactly 60 base-rate samples of latency.
    // No fractional all-pass compensation: dry/wet remain phase aligned.
    oversampling->addOversamplingStage(juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple,
                                      0.05f, -90.0f, 0.06f, -75.0f);
    oversampling->addOversamplingStage(juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple,
                                      0.10f, -80.0f, 0.12f, -70.0f);
    oversampling->setUsingIntegerLatency(false);
    oversampling->initProcessing(static_cast<size_t>(preparedBlockSize));
    oversampling->reset();
    const int latency = juce::roundToInt(oversampling->getLatencyInSamples());
    jassert(std::abs(oversampling->getLatencyInSamples() - static_cast<float>(latency)) < 0.001f);
    setLatencySamples(latency);
    const juce::dsp::ProcessSpec spec{sampleRate, static_cast<juce::uint32>(preparedBlockSize),
                                     static_cast<juce::uint32>(channels)};
    dryWet.prepare(spec);
    dryWet.setMixingRule(juce::dsp::DryWetMixingRule::linear);
    dryWet.setWetLatency(static_cast<float>(latency));
    dryWet.setWetMixProportion(safeValue(mix, 0, 100, 100) * 0.01f);
    dryWet.reset();
    bypassDelay.prepare(spec);
    bypassDelay.setDelay(static_cast<float>(latency));
    bypassDelay.reset();
    bypassBuffer.setSize(static_cast<int>(channels), preparedBlockSize);
    for (size_t i = 0; i < bandParameters.size(); ++i)
    {
        const auto& p = bandParameters[i];
        equalizer.setBand(static_cast<int>(i), safeValue(p.frequency, 20, 20000, 1000),
                         safeValue(p.enabled, 0, 1, 1) >= 0.5f ? safeValue(p.gain, -18, 18, 0) : 0,
                         safeValue(p.q, 0.2f, 10, 0.707f));
    }
    equalizer.prepare(sampleRate);
    saturator.setDrive(safeValue(drive, 0, 24, 0));
    saturator.setTone(safeValue(tone, -100, 100, 0));
    saturator.prepare(sampleRate * 4.0);
    outputGain.reset(sampleRate, 0.02);
    outputGain.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(safeValue(output, -24, 12, 0)));
    bypassBlend.reset(sampleRate, 0.02);
    bypassBlend.setCurrentAndTargetValue(safeValue(bypass, 0, 1, 0));
    inputPeak.store(0);
    outputPeak.store(0);
}

void EmberEQAudioProcessor::releaseResources()
{
    // Retain preallocated memory; preparation resets all histories before reuse.
    inputPeak.store(0);
    outputPeak.store(0);
}

void EmberEQAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    process(buffer, false);
}

void EmberEQAudioProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    process(buffer, true);
}

void EmberEQAudioProcessor::process(juce::AudioBuffer<float>& buffer, bool forceBypass)
{
    juce::ScopedNoDenormals noDenormals;
    const int channels = getTotalNumInputChannels();
    for (int ch = channels; ch < buffer.getNumChannels(); ++ch)
        buffer.clear(ch, 0, buffer.getNumSamples());
    if (!oversampling || channels == 0 || buffer.getNumSamples() == 0)
        return;

    float inPeak = 0.0f, outPeak = 0.0f;
    for (const auto& p : bandParameters)
    {
        const auto index = static_cast<int>(&p - bandParameters.data());
        equalizer.setBand(index, safeValue(p.frequency, 20, 20000, 1000),
                         safeValue(p.enabled, 0, 1, 1) >= 0.5f ? safeValue(p.gain, -18, 18, 0) : 0,
                         safeValue(p.q, 0.2f, 10, 0.707f));
    }
    saturator.setDrive(safeValue(drive, 0, 24, 0));
    saturator.setTone(safeValue(tone, -100, 100, 0));
    dryWet.setWetMixProportion(safeValue(mix, 0, 100, 100) * 0.01f);
    outputGain.setTargetValue(juce::Decibels::decibelsToGain(safeValue(output, -24, 12, 0)));
    bypassBlend.setTargetValue(forceBypass ? 1.0f : safeValue(bypass, 0, 1, 0));

    // Hosts may send a block larger than announced. Process in preallocated chunks.
    for (int offset = 0; offset < buffer.getNumSamples(); offset += preparedBlockSize)
    {
        const int count = juce::jmin(preparedBlockSize, buffer.getNumSamples() - offset);
        for (int ch = 0; ch < channels; ++ch)
        {
            auto* samples = buffer.getWritePointer(ch, offset);
            auto* original = bypassBuffer.getWritePointer(ch);
            for (int i = 0; i < count; ++i)
            {
                const float raw = std::isfinite(samples[i]) ? samples[i] : 0.0f;
                inPeak = juce::jmax(inPeak, std::abs(raw));
                bypassDelay.pushSample(ch, raw);
                original[i] = bypassDelay.popSample(ch);
                samples[i] = equalizer.processSample(ch, raw);
            }
        }
        auto block = juce::dsp::AudioBlock<float>(buffer).getSubsetChannelBlock(0, static_cast<size_t>(channels))
                    .getSubBlock(static_cast<size_t>(offset), static_cast<size_t>(count));
        dryWet.pushDrySamples(block);
        auto highRate = oversampling->processSamplesUp(block);
        for (int ch = 0; ch < channels; ++ch)
        {
            auto* samples = highRate.getChannelPointer(static_cast<size_t>(ch));
            for (size_t i = 0; i < highRate.getNumSamples(); ++i)
                samples[i] = saturator.processSample(ch, samples[i]);
        }
        oversampling->processSamplesDown(block);
        dryWet.mixWetSamples(block);
        for (int i = 0; i < count; ++i)
        {
            const float gain = outputGain.getNextValue();
            const float bypassAmount = bypassBlend.getNextValue();
            for (int ch = 0; ch < channels; ++ch)
            {
                auto* samples = buffer.getWritePointer(ch, offset);
                const float processed = samples[i] * gain;
                samples[i] = processed + bypassAmount * (bypassBuffer.getSample(ch, i) - processed);
                outPeak = juce::jmax(outPeak, std::abs(samples[i]));
            }
        }
    }
    accumulatePeak(inputPeak, inPeak);
    accumulatePeak(outputPeak, outPeak);
    pushSpectrum(buffer);
}

void EmberEQAudioProcessor::pushSpectrum(const juce::AudioBuffer<float>& buffer)
{
    int start1{}, size1{}, start2{}, size2{};
    spectrumFifo.prepareToWrite(buffer.getNumSamples(), start1, size1, start2, size2);
    const auto copy = [&](int destination, int size, int source)
    {
        for (int i = 0; i < size; ++i)
        {
            float value = 0;
            for (int ch = 0; ch < getTotalNumInputChannels(); ++ch)
                value += buffer.getSample(ch, source + i);
            spectrumData[static_cast<size_t>(destination + i)] = value / static_cast<float>(getTotalNumInputChannels());
        }
    };
    copy(start1, size1, 0);
    copy(start2, size2, size1);
    spectrumFifo.finishedWrite(size1 + size2);
}

bool EmberEQAudioProcessor::popSpectrumBlock(std::array<float, 2048>& destination)
{
    if (spectrumFifo.getNumReady() < static_cast<int>(destination.size()))
        return false;
    int start1{}, size1{}, start2{}, size2{};
    spectrumFifo.prepareToRead(static_cast<int>(destination.size()), start1, size1, start2, size2);
    std::copy_n(spectrumData.data() + start1, size1, destination.data());
    std::copy_n(spectrumData.data() + start2, size2, destination.data() + size1);
    spectrumFifo.finishedRead(size1 + size2);
    return true;
}

juce::AudioProcessorParameter* EmberEQAudioProcessor::getBypassParameter() const
{
    return apvts.getParameter("bypass");
}

void EmberEQAudioProcessor::getStateInformation(juce::MemoryBlock& destination)
{
    auto state = apvts.copyState();
    state.setProperty("version", 1, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary(*xml, destination);
}

void EmberEQAudioProcessor::setStateInformation(const void* data, int size)
{
    if (auto xml = getXmlFromBinary(data, size))
        if (xml->hasTagName(apvts.state.getType()))
            apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessorEditor* EmberEQAudioProcessor::createEditor()
{
    return new EmberEQAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new EmberEQAudioProcessor();
}
