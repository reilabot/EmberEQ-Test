#include "../Source/PluginProcessor.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_graphics/juce_graphics.h>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace
{
int checks = 0;
void check(bool pass, const char* message)
{
    ++checks;
    if (!pass) throw std::runtime_error(message);
}
void set(EmberEQAudioProcessor& processor, const char* id, float value)
{
    auto* p = processor.apvts.getParameter(id);
    check(p != nullptr, "Parameter missing");
    p->setValueNotifyingHost(p->convertTo0to1(value));
}
float get(EmberEQAudioProcessor& processor, const char* id)
{
    return processor.apvts.getRawParameterValue(id)->load();
}
void setup(EmberEQAudioProcessor& processor, int channels, double rate, int block)
{
    const auto layout = channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
    auto buses = processor.getBusesLayout();
    buses.inputBuses.set(0, layout);
    buses.outputBuses.set(0, layout);
    check(processor.setBusesLayout(buses), "Mono/stereo layout rejected");
    processor.setRateAndBufferSizeDetails(rate, block);
    processor.prepareToPlay(rate, block);
}
void dryAndBypassTests()
{
    for (const auto rate : {44100.0, 48000.0, 96000.0, 192000.0})
        for (const int channels : {1, 2})
            for (const bool bypassed : {false, true})
            {
                EmberEQAudioProcessor p;
                set(p, "mix", 0);
                if (bypassed)
                {
                    set(p, "bypass", 1);
                    set(p, "band1Gain", 18);
                    set(p, "drive", 24);
                    set(p, "output", 12);
                }
                setup(p, channels, rate, 64);
                const int latency = p.getLatencySamples();
                check(latency > 0 && latency <= 256, "Unexpected oversampling latency");
                std::vector<float> history;
                int absolute = 0;
                juce::MidiBuffer midi;
                for (int step = 0; step < 35; ++step)
                {
                    // Exercise smaller and larger-than-announced host blocks.
                    const int size = std::array<int, 6>{1, 7, 64, 65, 511, 127}[static_cast<size_t>(step % 6)];
                    juce::AudioBuffer<float> buffer(channels, size);
                    buffer.clear();
                    for (int i = 0; i < size; ++i)
                    {
                        const float sample = 0.2f * std::sin(static_cast<float>((absolute + i) * 0.137));
                        history.push_back(sample);
                        buffer.setSample(0, i, sample);
                    }
                    p.processBlock(buffer, midi);
                    for (int i = 0; i < size; ++i)
                    {
                        const int original = absolute + i - latency;
                        const float expected = original >= 0 ? history[static_cast<size_t>(original)] : 0;
                        check(std::abs(buffer.getSample(0, i) - expected) < 2.0e-5f,
                              "Dry/bypass path does not match declared latency");
                        if (channels == 2)
                            check(std::abs(buffer.getSample(1, i)) < 1.0e-7f, "Stereo leakage");
                    }
                    absolute += size;
                }
                p.releaseResources();
            }
}
void stateTests()
{
    EmberEQAudioProcessor first;
    set(first, "drive", 11.37f);
    set(first, "tone", -44.2f);
    set(first, "mix", 68.3f);
    set(first, "output", -7.15f);
    set(first, "band3Freq", 3925.0f);
    set(first, "band3Gain", -4.25f);
    set(first, "band3Q", 2.65f);
    set(first, "band2Enabled", 0);
    juce::MemoryBlock state;
    first.getStateInformation(state);
    check(state.getSize() > 0, "Empty state");
    EmberEQAudioProcessor restored;
    restored.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    for (const char* id : {"drive", "tone", "mix", "output", "band3Freq", "band3Gain", "band3Q", "band2Enabled"})
        check(std::abs(get(first, id) - get(restored, id)) < 0.001f, "State parameter mismatch");
    setup(first, 2, 48000, 512);
    setup(restored, 2, 48000, 512);
    juce::AudioBuffer<float> a(2, 512), b(2, 512);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 512; ++i)
            a.setSample(ch, i, 0.2f * std::sin(static_cast<float>(i) * (0.17f + ch * 0.11f)));
    b.makeCopyOf(a);
    juce::MidiBuffer midi;
    first.processBlock(a, midi);
    restored.processBlock(b, midi);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 512; ++i)
            check(std::abs(a.getSample(ch, i) - b.getSample(ch, i)) < 1.0e-6f, "Restored audio differs at startup");
    const char bad[]{'n', 'o', 't', 'x', 'm', 'l'};
    restored.setStateInformation(bad, sizeof(bad));
    check(std::abs(get(restored, "drive") - 11.37f) < 0.001f, "Invalid state overwrote parameters");
}
void parallelMixResponseTests()
{
    for (const double hz : {30.0, 1000.0, 10000.0, 18000.0, 20000.0})
    {
        EmberEQAudioProcessor p;
        set(p, "mix", 50);
        setup(p, 1, 44100, 512);
        check(p.getLatencySamples() == 60, "FIR design no longer has exact integer latency");
        juce::MidiBuffer midi;
        double inEnergy = 0, outEnergy = 0;
        int sample = 0;
        for (int block = 0; block < 48; ++block)
        {
            juce::AudioBuffer<float> buffer(1, 512);
            for (int i = 0; i < 512; ++i)
                buffer.setSample(0, i, static_cast<float>(0.001 * std::sin(2 * ember::pi * hz * (sample + i) / 44100.0)));
            p.processBlock(buffer, midi);
            if (block > 8)
                for (int i = 0; i < 512; ++i)
                {
                    const double expected = 0.001 * std::sin(2 * ember::pi * hz * (sample + i - 60) / 44100.0);
                    inEnergy += expected * expected;
                    outEnergy += buffer.getSample(0, i) * buffer.getSample(0, i);
                }
            sample += 512;
        }
        const auto changeDb = 10 * std::log10(outEnergy / inEnergy);
        std::cout << "Mix50 small-signal " << hz << " Hz: " << changeDb << " dB\n";
        check(std::abs(changeDb) < 0.25, "Parallel saturation has excessive phase/filter coloration");
    }
}
void stressAndSpectrumTests()
{
    EmberEQAudioProcessor p;
    setup(p, 2, 48000, 128);
    juce::MidiBuffer midi;
    std::array<float, 2048> spectrum{};
    bool spectrumReceived = false;
    for (int n = 0; n < 200; ++n)
    {
        set(p, "drive", n % 2 ? 24 : 0);
        set(p, "tone", n % 2 ? -100 : 100);
        set(p, "mix", static_cast<float>(n % 101));
        set(p, "band2Freq", n % 2 ? 20 : 20000);
        set(p, "band2Gain", n % 2 ? -18 : 18);
        set(p, "band2Q", n % 2 ? 0.2f : 10.0f);
        juce::AudioBuffer<float> buffer(2, 128);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 128; ++i)
                buffer.setSample(ch, i, 0.4f * std::sin(static_cast<float>(n * 128 + i) * 0.1f));
        if (n % 7 == 0) p.processBlockBypassed(buffer, midi);
        else p.processBlock(buffer, midi);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 128; ++i)
                check(std::isfinite(buffer.getSample(ch, i)), "Nonfinite audio during automation");
        if (p.popSpectrumBlock(spectrum)) spectrumReceived = true;
    }
    check(spectrumReceived, "Analyzer FIFO produced no frame");
    check(p.inputPeak.load() > 0 && p.outputPeak.load() > 0, "Meters not updating");
    for (float value : spectrum) check(std::isfinite(value), "Nonfinite analyzer data");
    juce::AudioBuffer<float> zeroLength(2, 0);
    p.processBlock(zeroLength, midi);
}
void makeScreenshot(const juce::String& path)
{
    EmberEQAudioProcessor p;
    setup(p, 2, 48000, 512);
    set(p, "drive", 5.5f);
    set(p, "tone", 12);
    set(p, "mix", 70);
    set(p, "output", -1.5f);
    set(p, "band1Gain", 2.6f);
    set(p, "band2Gain", -3.8f);
    set(p, "band3Gain", 1.8f);
    set(p, "band4Gain", 2.0f);
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    check(editor != nullptr, "Editor creation failed");
    const auto snapshot = editor->createComponentSnapshot(editor->getLocalBounds(), true, 1.0f);
    check(snapshot.isValid(), "Editor snapshot failed");
    juce::File file(path);
    auto stream = file.createOutputStream();
    check(stream != nullptr, "Cannot write snapshot");
    juce::PNGImageFormat png;
    check(png.writeImageToStream(snapshot, *stream), "PNG encoding failed");
    std::cout << "Editor snapshot: " << file.getFullPathName() << '\n';
}
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    try
    {
        dryAndBypassTests();
        stateTests();
        parallelMixResponseTests();
        stressAndSpectrumTests();
        if (argc > 1) makeScreenshot(argv[1]);
        std::cout << "PASS: " << checks << " processor checks; latency, layouts, variable blocks, state, automation, meters, analyzer.\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL after " << checks << " checks: " << error.what() << '\n';
        return 1;
    }
}
