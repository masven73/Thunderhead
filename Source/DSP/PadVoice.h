#pragma once

#include "Samples/Sample.h"

// Where a voice adds its sound: one output's channels for the whole block. right is nullptr for a mono output.
struct OutputChannels
{
    float* left  = nullptr;
    float* right = nullptr;
};

//==============================================================================
// Plays one hit of a sample, once from start to end (drums ignore note-off).
// Pitch and sample-rate conversion by stepping through the sample at `increment` frames per output frame,
// with 4-point Hermite interpolation. At increment 1 the output is the sample itself.
//
// Audio thread only. Header-only: per-sample code.
class PadVoice
{
public:
    PadVoice() = default;

    void prepare (double sampleRate)
    {
        fadeLength = juce::jmax (1, juce::roundToInt (sampleRate * fadeOutSeconds));
    }

    // Gains include volume, velocity and pan. The voice keeps the sample alive until it stops.
    void start (Sample::Ptr sampleToPlay, int soundIndex, int outputBus, float leftGain, float rightGain,
                double framesPerOutputFrame, juce::uint32 order)
    {
        sample     = std::move (sampleToPlay);
        sound      = soundIndex;
        output     = outputBus;
        gainL      = leftGain;
        gainR      = rightGain;
        increment  = framesPerOutputFrame;
        position   = 0.0;
        fadeLeft   = -1;
        startOrder = order;
    }

    // Choke or all-notes-off: fades out over a few ms instead of cutting off with a click
    void fadeOut() noexcept
    {
        if (isActive() && fadeLeft < 0)
            fadeLeft = fadeLength;
    }

    void stop() noexcept
    {
        sample = nullptr;   // never the last reference (SampleBank keeps one), so nothing is freed here
        sound = -1;
    }

    bool isActive() const noexcept          { return sample != nullptr; }
    bool isFadingOut() const noexcept       { return fadeLeft >= 0; }
    int getSound() const noexcept           { return sound; }   // Sounds:: index
    int getOutput() const noexcept          { return output; }  // OutputBus index
    juce::uint32 getStartOrder() const noexcept { return startOrder; }

    // Adds this voice to out from startSample on
    void render (const OutputChannels& out, int startSample, int numSamples) noexcept
    {
        if (! isActive())
            return;

        const auto& source = sample->getBuffer();
        const int length = source.getNumSamples();
        const float* srcL = source.getReadPointer (0);
        const float* srcR = source.getReadPointer (source.getNumChannels() > 1 ? 1 : 0);

        float* outL = out.left + startSample;
        float* outR = out.right != nullptr ? out.right + startSample : nullptr;

        for (int i = 0; i < numSamples; ++i)
        {
            if (position >= (double) length || fadeLeft == 0)
            {
                stop();
                return;
            }

            float fade = 1.0f;

            if (fadeLeft > 0)
                fade = (float) fadeLeft-- / (float) fadeLength;

            const float left  = interpolate (srcL, length, position) * fade;
            const float right = srcR == srcL ? left : interpolate (srcR, length, position) * fade;

            if (outR != nullptr)
            {
                outL[i] += left * gainL;
                outR[i] += right * gainR;
            }
            else
            {
                outL[i] += 0.5f * (left * gainL + right * gainR);
            }

            position += increment;
        }
    }

    static constexpr double fadeOutSeconds = 0.005;

private:
    // 4-point, 3rd-order Hermite; silence outside the sample. Exact at whole positions.
    static float interpolate (const float* data, int length, double pos) noexcept
    {
        const int i = (int) pos;
        const auto f = (float) (pos - i);

        auto at = [data, length] (int index) { return (index >= 0 && index < length) ? data[index] : 0.0f; };

        const float x0 = at (i - 1), x1 = at (i), x2 = at (i + 1), x3 = at (i + 2);
        const float c1 = 0.5f * (x2 - x0);
        const float c2 = x0 - 2.5f * x1 + 2.0f * x2 - 0.5f * x3;
        const float c3 = 0.5f * (x3 - x0) + 1.5f * (x1 - x2);

        return ((c3 * f + c2) * f + c1) * f + x1;
    }

    Sample::Ptr sample;
    int sound = -1;
    int output = 0;
    float gainL = 1.0f, gainR = 1.0f;
    double position = 0.0, increment = 1.0;
    int fadeLength = 220, fadeLeft = -1;   // fadeLeft: samples left of the fade-out, -1 = not fading
    juce::uint32 startOrder = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PadVoice)
};
