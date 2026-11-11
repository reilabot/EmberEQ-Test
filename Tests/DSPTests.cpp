#include "../Source/DSP/EmberDSP.h"

#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
#include <string>
#include <vector>

namespace
{
int assertions = 0;
void require(bool condition, const std::string& message)
{
    ++assertions;
    if (!condition)
    {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

template <typename Processor>
double measuredGain(Processor& processor, double rate, double frequency, double amplitude = 0.01)
{
    const int count = static_cast<int>(rate);
    double real = 0.0, imaginary = 0.0;
    for (int i = 0; i < 2 * count; ++i)
    {
        const auto phase = 2.0 * ember::pi * frequency * i / rate;
        const auto output = processor.processSample(0, static_cast<float>(amplitude * std::sin(phase)));
        if (i >= count)
        {
            real += output * std::sin(phase);
            imaginary += output * std::cos(phase);
        }
    }
    return 2.0 * std::hypot(real, imaginary) / count / amplitude;
}

void equalizerTests()
{
    for (const auto rate : { 8000.0, 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        ember::EqBank eq;
        eq.prepare(rate);
        for (int i = 0; i < 4096; ++i)
        {
            const auto input = i == 0 ? 1.0f : 0.0f;
            require(std::abs(eq.processSample(0, input) - input) < 1.0e-6f,
                    "flat EQ must preserve the impulse at " + std::to_string(rate));
            require(eq.processSample(1, 0.0f) == 0.0f, "EQ channels must be independent");
        }
    }

    for (const auto rate : { 44100.0, 48000.0, 96000.0 })
    {
        std::array<ember::Band, 4> bands {{ { 100.0f, 6.0f, 0.8f },
            { 500.0f, -4.0f, 1.8f }, { 2500.0f, 3.0f, 1.0f }, { 10000.0f, -7.0f, 2.0f } }};
        for (const auto frequency : { 50.0, 100.0, 500.0, 1000.0, 2500.0, 10000.0, 17000.0 })
        {
            ember::EqBank eq;
            eq.prepare(rate);
            for (int i = 0; i < 4; ++i)
                eq.setBand(i, bands[i].frequency, bands[i].gainDb, bands[i].q);
            const auto measured = measuredGain(eq, rate, frequency);
            const auto expected = ember::EqBank::magnitude(rate, frequency, bands);
            require(std::abs(20.0 * std::log10(measured / expected)) < 0.015,
                    "measured EQ frequency response must match displayed curve");
        }
    }

    ember::EqBank eq;
    eq.prepare(48000.0);
    eq.setBand(0, 1000.0f, 12.0f, 2.0f);
    require(std::abs(20.0 * std::log10(measuredGain(eq, 48000.0, 1000.0)) - 12.0) < 0.015,
            "bell centre must deliver specified +12 dB gain");
    eq.setBand(0, 1000.0f, -12.0f, 2.0f);
    require(std::abs(20.0 * std::log10(measuredGain(eq, 48000.0, 1000.0)) + 12.0) < 0.015,
            "bell centre must deliver specified -12 dB gain");
}

double thirdHarmonicRatio(float drive)
{
    constexpr double rate = 192000.0, frequency = 1000.0, amplitude = 0.25;
    ember::Saturator sat;
    sat.setDrive(drive);
    sat.prepare(rate);
    double fundamental = 0.0, third = 0.0, dc = 0.0;
    for (int i = 0; i < static_cast<int>(rate); ++i)
    {
        const auto phase = 2.0 * ember::pi * frequency * i / rate;
        const auto output = sat.processSample(0, static_cast<float>(amplitude * std::sin(phase)));
        fundamental += output * std::sin(phase);
        third += output * std::sin(3.0 * phase);
        dc += output;
        require(sat.processSample(1, 0.0f) == 0.0f, "saturation channels must be independent");
    }
    require(std::abs(dc / rate) < 1.0e-8, "symmetric saturation must not add DC");
    return std::abs(third / fundamental);
}

void saturationTests()
{
    ember::Saturator sat;
    sat.prepare(192000.0);
    require(std::abs(measuredGain(sat, 192000.0, 1000.0, 0.0001) - 1.0) < 1.0e-5,
            "0 dB drive must have unity small-signal gain");
    const auto gentle = thirdHarmonicRatio(0.0f);
    const auto driven = thirdHarmonicRatio(18.0f);
    require(gentle > 0.001 && gentle < 0.01, "low drive must generate gentle harmonics");
    require(driven > gentle * 10.0, "higher drive must increase third-harmonic ratio");

    sat.setTone(100.0f);
    const auto brightLow = measuredGain(sat, 192000.0, 50.0);
    const auto brightHigh = measuredGain(sat, 192000.0, 10000.0);
    require(brightHigh > brightLow * 1.8, "positive tone must tilt toward treble");
    sat.setTone(-100.0f);
    const auto darkLow = measuredGain(sat, 192000.0, 50.0);
    const auto darkHigh = measuredGain(sat, 192000.0, 10000.0);
    require(darkLow > darkHigh * 1.8, "negative tone must tilt toward bass");
    std::cout << "Third-harmonic / fundamental: gentle=" << gentle << ", driven=" << driven << '\n';
}

void automationAndRobustnessTests()
{
    std::mt19937 random(1977);
    std::uniform_real_distribution<float> input(-2.0f, 2.0f);
    for (const auto rate : { 8000.0, 44100.0, 192000.0 })
    {
        ember::EqBank eq;
        ember::Saturator sat;
        eq.prepare(rate);
        sat.prepare(rate * 4.0);
        for (int i = 0; i < 200000; ++i)
        {
            if (i % 257 == 0)
            {
                for (int band = 0; band < 4; ++band)
                    eq.setBand(band, (i % 514) ? 20000.0f : 20.0f,
                               (i % 514) ? 18.0f : -18.0f, (i % 514) ? 12.0f : 0.15f);
                sat.setDrive((i % 514) ? 24.0f : 0.0f);
                sat.setTone((i % 514) ? -100.0f : 100.0f);
            }
            for (int channel = 0; channel < 2; ++channel)
            {
                const auto filtered = eq.processSample(channel, input(random));
                require(std::isfinite(filtered) && std::abs(filtered) < 100000.0f,
                        "EQ must remain bounded during extreme automation");
                const auto output = sat.processSample(channel, filtered);
                require(std::isfinite(output) && std::abs(output) < 3.0f,
                        "saturator must remain finite and bounded during automation");
            }
        }
        const auto nan = std::numeric_limits<float>::quiet_NaN();
        eq.setBand(0, nan, nan, nan);
        sat.setDrive(nan);
        sat.setTone(nan);
        require(std::isfinite(eq.processSample(0, nan)), "EQ must sanitize invalid input");
        require(std::isfinite(eq.processSample(0, std::numeric_limits<float>::max())),
                "EQ must keep extreme finite input representable as float");
        require(std::isfinite(sat.processSample(0, nan)), "saturator must sanitize invalid input");
        require(std::isfinite(sat.processSample(0, std::numeric_limits<float>::max())),
                "saturator must handle extreme finite input");
        eq.reset();
        sat.reset();
        require(eq.processSample(0, 0.0f) == 0.0f, "EQ reset must clear history");
        require(sat.processSample(0, 0.0f) == 0.0f, "saturation reset must clear history");
    }
}
}

int main()
{
    equalizerTests();
    saturationTests();
    automationAndRobustnessTests();
    std::cout << "PASS: " << assertions << " DSP assertions\n";
}
