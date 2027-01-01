#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

//==============================================================================
// Loudness as the ear judges it, in LUFS (ITU-R BS.1770-4, the standard used for broadcast and streaming).
// For 48 kHz audio only: the filter coefficients are the ones printed in the standard for that rate.
namespace Loudness
{
    constexpr double renderRate = 48000.0;
    constexpr double silence    = -100.0;   // returned when there is nothing to measure

    // K-weighting: a shelf that lifts the treble (the head), then a high-pass (the ear hears low bass less)
    class KFilter
    {
    public:
        double process (double x) noexcept
        {
            return highPass.process (shelf.process (x));
        }

    private:
        struct Biquad
        {
            double b0, b1, b2, a1, a2;
            double z1 = 0.0, z2 = 0.0;

            double process (double x) noexcept
            {
                const double y = b0 * x + z1;
                z1 = b1 * x - a1 * y + z2;
                z2 = b2 * x - a2 * y;
                return y;
            }
        };

        Biquad shelf    { 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585 };
        Biquad highPass { 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 };
    };

    inline double fromPower (double power)
    {
        return power > 0.0 ? juce::jmax (silence, -0.691 + 10.0 * std::log10 (power)) : silence;
    }

    // Integrated loudness: the average of the 400 ms blocks (a new one every 100 ms), leaving out silence
    // (below -70 LUFS) and the quiet parts (more than 10 dB below the average)
    inline double measure (const juce::AudioBuffer<float>& audio)
    {
        constexpr int step = (int) (renderRate * 0.1);
        const int numSteps = audio.getNumSamples() / step;

        std::vector<double> stepPower ((size_t) numSteps, 0.0);

        for (int ch = 0; ch < audio.getNumChannels(); ++ch)
        {
            KFilter filter;
            const auto* data = audio.getReadPointer (ch);

            for (int i = 0; i < numSteps * step; ++i)
            {
                const double y = filter.process ((double) data[i]);
                stepPower[(size_t) (i / step)] += y * y / (double) step;
            }
        }

        std::vector<double> blocks;

        for (size_t i = 0; i + 4 <= stepPower.size(); ++i)
            blocks.push_back ((stepPower[i] + stepPower[i + 1] + stepPower[i + 2] + stepPower[i + 3]) / 4.0);

        auto averageAbove = [&blocks] (double threshold)
        {
            double sum = 0.0;
            int count = 0;

            for (const double power : blocks)
                if (fromPower (power) > threshold)
                {
                    sum += power;
                    ++count;
                }

            return count > 0 ? fromPower (sum / count) : silence;
        };

        const double ungated = averageAbove (-70.0);
        return ungated <= -70.0 ? silence : averageAbove (juce::jmax (-70.0, ungated - 10.0));
    }
}
