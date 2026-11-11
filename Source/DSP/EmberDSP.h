#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <limits>

// This core has no host/framework dependencies and never allocates while processing.
namespace ember
{
constexpr double pi = 3.14159265358979323846;

inline double finiteClamp(double value, double lo, double hi, double fallback) noexcept
{
    return std::isfinite(value) ? std::clamp(value, lo, hi) : fallback;
}

struct Band
{
    float frequency = 1000.0f;
    float gainDb = 0.0f;
    float q = 0.70710678f;
};

struct Coefficients
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
};

inline Coefficients peakCoefficients(double sampleRate, const Band& band) noexcept
{
    const auto sr = finiteClamp(sampleRate, 8000.0, 768000.0, 44100.0);
    const auto f = finiteClamp(band.frequency, 20.0, std::min(20000.0, sr * 0.45), 1000.0);
    const auto q = finiteClamp(band.q, 0.15, 12.0, 0.70710678);
    const auto gain = finiteClamp(band.gainDb, -18.0, 18.0, 0.0);
    const auto amplitude = std::pow(10.0, gain / 40.0);
    const auto omega = 2.0 * pi * f / sr;
    const auto alpha = std::sin(omega) / (2.0 * q);
    const auto a0 = 1.0 + alpha / amplitude;
    return { (1.0 + alpha * amplitude) / a0, -2.0 * std::cos(omega) / a0,
             (1.0 - alpha * amplitude) / a0, -2.0 * std::cos(omega) / a0,
             (1.0 - alpha / amplitude) / a0 };
}

class EqBank
{
public:
    static constexpr int bandCount = 4;
    static constexpr int channelCount = 2;

    EqBank() noexcept
    {
        targets = {{ { 100.0f, 0.0f, 0.70710678f }, { 500.0f, 0.0f, 0.70710678f },
                     { 2500.0f, 0.0f, 0.70710678f }, { 10000.0f, 0.0f, 0.70710678f } }};
        prepare(44100.0);
    }

    void prepare(double newSampleRate) noexcept
    {
        sampleRate = finiteClamp(newSampleRate, 8000.0, 768000.0, 44100.0);
        smoothing = 1.0 - std::exp(-static_cast<double>(updateInterval) / (0.025 * sampleRate));
        reset();
    }

    void reset() noexcept
    {
        for (auto& channel : channels)
        {
            channel = {};
            for (int band = 0; band < bandCount; ++band)
            {
                auto& filter = channel.filters[static_cast<std::size_t>(band)];
                const auto target = sanitized(targets[static_cast<std::size_t>(band)]);
                filter.logFrequency = std::log(target.frequency);
                filter.gain = target.gainDb;
                filter.logQ = std::log(target.q);
                filter.coefficients = peakCoefficients(sampleRate, target);
            }
        }
    }

    // Call on the audio thread before processing; parameter storage belongs to the host.
    void setBand(int index, float frequency, float gainDb, float q) noexcept
    {
        if (index >= 0 && index < bandCount)
            targets[static_cast<std::size_t>(index)] = sanitized({ frequency, gainDb, q });
    }

    float processSample(int channelIndex, float input) noexcept
    {
        if (channelIndex < 0 || channelIndex >= channelCount)
            return 0.0f;
        auto& channel = channels[static_cast<std::size_t>(channelIndex)];
        if (channel.untilUpdate == 0)
        {
            for (int band = 0; band < bandCount; ++band)
            {
                auto& filter = channel.filters[static_cast<std::size_t>(band)];
                const auto& target = targets[static_cast<std::size_t>(band)];
                filter.logFrequency += smoothing * (std::log(target.frequency) - filter.logFrequency);
                filter.gain += smoothing * (target.gainDb - filter.gain);
                filter.logQ += smoothing * (std::log(target.q) - filter.logQ);
                const auto next = peakCoefficients(sampleRate, {
                    static_cast<float>(std::exp(filter.logFrequency)),
                    static_cast<float>(filter.gain), static_cast<float>(std::exp(filter.logQ)) });
                filter.step = difference(next, filter.coefficients, 1.0 / updateInterval);
            }
            channel.untilUpdate = updateInterval;
        }
        --channel.untilUpdate;

        double value = std::isfinite(input) ? static_cast<double>(input) : 0.0;
        for (auto& filter : channel.filters)
        {
            auto& c = filter.coefficients;
            c.b0 += filter.step.b0;
            c.b1 += filter.step.b1;
            c.b2 += filter.step.b2;
            c.a1 += filter.step.a1;
            c.a2 += filter.step.a2;
            const auto output = c.b0 * value + filter.z1;
            filter.z1 = c.b1 * value - c.a1 * output + filter.z2;
            filter.z2 = c.b2 * value - c.a2 * output;
            // Eliminate denormals even when used outside a host's denormal guard.
            if (std::abs(filter.z1) < 1.0e-30) filter.z1 = 0.0;
            if (std::abs(filter.z2) < 1.0e-30) filter.z2 = 0.0;
            value = output;
        }
        constexpr auto floatLimit = static_cast<double>(std::numeric_limits<float>::max());
        return std::isfinite(value)
             ? static_cast<float>(std::clamp(value, -floatLimit, floatLimit)) : 0.0f;
    }

    static double magnitude(double rate, double frequency,
                            const std::array<Band, bandCount>& bands) noexcept
    {
        const auto sr = finiteClamp(rate, 8000.0, 768000.0, 44100.0);
        const auto f = finiteClamp(frequency, 0.0, sr * 0.499, 1000.0);
        const auto z = std::polar(1.0, -2.0 * pi * f / sr);
        double result = 1.0;
        for (const auto& band : bands)
        {
            const auto c = peakCoefficients(sr, band);
            result *= std::abs((c.b0 + c.b1 * z + c.b2 * z * z)
                            / (1.0 + c.a1 * z + c.a2 * z * z));
        }
        return result;
    }

private:
    static constexpr int updateInterval = 16;
    struct Filter
    {
        Coefficients coefficients;
        Coefficients step { 0.0, 0.0, 0.0, 0.0, 0.0 };
        double z1 = 0.0, z2 = 0.0;
        double logFrequency = 0.0, gain = 0.0, logQ = 0.0;
    };
    struct Channel
    {
        std::array<Filter, bandCount> filters;
        int untilUpdate = 0;
    };
    Band sanitized(Band band) const noexcept
    {
        band.frequency = static_cast<float>(finiteClamp(band.frequency, 20.0,
            std::min(20000.0, sampleRate * 0.45), 1000.0));
        band.gainDb = static_cast<float>(finiteClamp(band.gainDb, -18.0, 18.0, 0.0));
        band.q = static_cast<float>(finiteClamp(band.q, 0.15, 12.0, 0.70710678));
        return band;
    }
    static Coefficients difference(const Coefficients& next, const Coefficients& old, double scale) noexcept
    {
        return { (next.b0 - old.b0) * scale, (next.b1 - old.b1) * scale,
                 (next.b2 - old.b2) * scale, (next.a1 - old.a1) * scale,
                 (next.a2 - old.a2) * scale };
    }

    double sampleRate = 44100.0, smoothing = 0.01;
    std::array<Band, bandCount> targets;
    std::array<Channel, channelCount> channels;
};

class Saturator
{
public:
    void prepare(double oversampledRate) noexcept
    {
        const auto sr = finiteClamp(oversampledRate, 8000.0, 3072000.0, 176400.0);
        parameterSmoothing = 1.0 - std::exp(-1.0 / (0.020 * sr));
        toneCoefficient = 1.0 - std::exp(-2.0 * pi * 900.0 / sr);
        reset();
    }

    void reset() noexcept
    {
        for (auto& channel : channels)
            channel = { driveTarget, lowGainTarget, highGainTarget, 0.0 };
    }

    void setDrive(float driveDb) noexcept
    {
        driveTarget = std::pow(10.0, finiteClamp(driveDb, 0.0, 24.0, 0.0) / 20.0);
    }

    // +/-100 is a gentle +/-3 dB bass/treble tilt around 900 Hz.
    // Positive values brighten; negative values darken. Zero is an exact unity tilt.
    void setTone(float tone) noexcept
    {
        const auto amount = finiteClamp(tone, -100.0, 100.0, 0.0) / 100.0;
        lowGainTarget = std::pow(10.0, -3.0 * amount / 20.0);
        highGainTarget = std::pow(10.0, 3.0 * amount / 20.0);
    }

    float processSample(int channelIndex, float input) noexcept
    {
        if (channelIndex < 0 || channelIndex >= 2)
            return 0.0f;
        auto& channel = channels[static_cast<std::size_t>(channelIndex)];
        channel.drive += parameterSmoothing * (driveTarget - channel.drive);
        channel.lowGain += parameterSmoothing * (lowGainTarget - channel.lowGain);
        channel.highGain += parameterSmoothing * (highGainTarget - channel.highGain);
        const auto x = std::isfinite(input) ? static_cast<double>(input) : 0.0;
        // Smooth odd transfer function: zero-in => zero-out, with no asymmetric DC bias.
        // Partial compensation balances added harmonics against the drive's gain increase.
        // At 0 dB the small-signal slope is unity; this is still gentle saturation.
        const auto saturated = std::tanh(x * channel.drive) / std::sqrt(channel.drive);
        channel.lowState += toneCoefficient * (saturated - channel.lowState);
        if (std::abs(channel.lowState) < 1.0e-30) channel.lowState = 0.0;
        return static_cast<float>(channel.lowState * channel.lowGain
             + (saturated - channel.lowState) * channel.highGain);
    }

private:
    struct Channel
    {
        double drive = 1.0, lowGain = 1.0, highGain = 1.0, lowState = 0.0;
    };
    std::array<Channel, 2> channels;
    double driveTarget = 1.0, lowGainTarget = 1.0, highGainTarget = 1.0;
    double parameterSmoothing = 0.001, toneCoefficient = 0.03;
};
} // namespace ember
