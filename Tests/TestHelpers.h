#pragma once

#include "PluginProcessor.h"

//==============================================================================
// Helpers shared by the tests: test samples on disk, parameters, and playing hits through the real processor.
namespace TestHelpers
{
    constexpr double testRate = 48000.0;

    //==============================================================================
    // A fresh folder in the temp directory, deleted again at the end
    struct TempFolder
    {
        TempFolder()
            : folder (juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("ThunderheadTests", {}))
        {
            folder.createDirectory();
        }

        ~TempFolder() { folder.deleteRecursively(); }

        juce::File operator[] (const juce::String& name) const { return folder.getChildFile (name); }

        const juce::File folder;
    };

    // 32-bit float WAV, so the samples read back exactly
    inline bool writeWav (const juce::File& file, const juce::AudioBuffer<float>& audio, double rate = testRate)
    {
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> out = file.createOutputStream();

        if (out == nullptr)
            return false;

        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor (out, juce::AudioFormatWriterOptions {}
                                                    .withSampleRate (rate)
                                                    .withNumChannels (audio.getNumChannels())
                                                    .withBitsPerSample (32)
                                                    .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));

        return writer != nullptr && writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
    }

    // Any other format (AIFF, FLAC), 24-bit
    inline bool writeFile (juce::AudioFormat& format, const juce::File& file, const juce::AudioBuffer<float>& audio,
                           double rate = testRate)
    {
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> out = file.createOutputStream();

        if (out == nullptr)
            return false;

        auto writer = format.createWriterFor (out, juce::AudioFormatWriterOptions {}
                                                       .withSampleRate (rate)
                                                       .withNumChannels (audio.getNumChannels())
                                                       .withBitsPerSample (24));

        return writer != nullptr && writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
    }

    //==============================================================================
    // Test sounds

    // Every sample a different value (a decaying sine), so any shift or skip shows
    inline juce::AudioBuffer<float> makeTone (int length, int channels = 1, float frequency = 440.0f, float level = 0.5f)
    {
        juce::AudioBuffer<float> audio (channels, length);

        for (int ch = 0; ch < channels; ++ch)
            for (int i = 0; i < length; ++i)
                audio.setSample (ch, i, level * std::exp (-3.0f * (float) i / (float) length)
                                        * std::sin (juce::MathConstants<float>::twoPi * frequency * (float) i / (float) testRate
                                                    + 0.3f + (float) ch));
        return audio;
    }

    inline juce::AudioBuffer<float> makeConstant (int length, float value, int channels = 1)
    {
        juce::AudioBuffer<float> audio (channels, length);

        for (int ch = 0; ch < channels; ++ch)
            juce::FloatVectorOperations::fill (audio.getWritePointer (ch), value, length);

        return audio;
    }

    //==============================================================================
    // Parameters, by real value (dB, semitones, menu index, ...)
    inline juce::RangedAudioParameter& getParameter (ThunderheadProcessor& processor, const juce::String& id)
    {
        auto* param = processor.apvts.getParameter (id);
        jassert (param != nullptr);
        return *param;
    }

    inline float getValue (ThunderheadProcessor& processor, const juce::String& id)
    {
        auto& param = getParameter (processor, id);
        return param.convertFrom0to1 (param.getValue());
    }

    inline void setValue (ThunderheadProcessor& processor, const juce::String& id, float realValue)
    {
        auto& param = getParameter (processor, id);
        param.setValueNotifyingHost (param.convertTo0to1 (realValue));
    }

    inline void setPadValue (ThunderheadProcessor& processor, int pad, const char* suffix, float realValue)
    {
        setValue (processor, padParamID (pad, suffix), realValue);
    }

    //==============================================================================
    // Playing

    inline void prepare (ThunderheadProcessor& processor, int blockSize = 512)
    {
        processor.setPlayConfigDetails (0, 2, testRate, blockSize);
        processor.prepareToPlay (testRate, blockSize);
    }

    struct Event
    {
        int time;                    // in samples from the start of the render
        juce::MidiMessage message;
    };

    inline Event hit (int time, int pad, juce::uint8 velocity = 127)
    {
        return { time, juce::MidiMessage::noteOn (10, Pads::defaultNote (pad), velocity) };
    }

    // Renders numSamples through the processor in blocks, with the events at their sample positions
    inline juce::AudioBuffer<float> render (ThunderheadProcessor& processor, int numSamples,
                                            const std::vector<Event>& events = {}, int blockSize = 512, int channels = 2)
    {
        juce::AudioBuffer<float> result (channels, numSamples);
        juce::AudioBuffer<float> block (channels, blockSize);
        juce::MidiBuffer midi;

        for (int done = 0; done < numSamples; done += blockSize)
        {
            const int n = juce::jmin (blockSize, numSamples - done);
            block.setSize (channels, n, false, false, true);
            midi.clear();

            for (const auto& e : events)
                if (e.time >= done && e.time < done + n)
                    midi.addEvent (e.message, e.time - done);

            processor.processBlock (block, midi);

            for (int ch = 0; ch < channels; ++ch)
                result.copyFrom (ch, done, block, ch, 0, n);
        }

        return result;
    }

    //==============================================================================
    // Measurements

    // Index of the first sample louder than threshold on any channel, -1 if none
    inline int firstSound (const juce::AudioBuffer<float>& audio, float threshold = 1.0e-6f)
    {
        for (int i = 0; i < audio.getNumSamples(); ++i)
            for (int ch = 0; ch < audio.getNumChannels(); ++ch)
                if (std::abs (audio.getSample (ch, i)) > threshold)
                    return i;

        return -1;
    }

    // One past the last sample louder than threshold on any channel, 0 if silent
    inline int soundEnd (const juce::AudioBuffer<float>& audio, float threshold = 1.0e-6f)
    {
        for (int i = audio.getNumSamples(); --i >= 0;)
            for (int ch = 0; ch < audio.getNumChannels(); ++ch)
                if (std::abs (audio.getSample (ch, i)) > threshold)
                    return i + 1;

        return 0;
    }

    inline float peak (const juce::AudioBuffer<float>& audio, int channel, int start = 0, int num = -1)
    {
        if (num < 0)
            num = audio.getNumSamples() - start;

        return audio.getMagnitude (channel, start, num);
    }

    // Largest change from one sample to the next: a click shows up as a big jump
    inline float maxJump (const juce::AudioBuffer<float>& audio, int channel, int start, int num)
    {
        float largest = 0.0f;

        for (int i = start + 1; i < start + num; ++i)
            largest = juce::jmax (largest, std::abs (audio.getSample (channel, i) - audio.getSample (channel, i - 1)));

        return largest;
    }

    // Largest difference between a and b (same channel) over a range, b starting at bStart
    inline float maxDifference (const juce::AudioBuffer<float>& a, int aChannel, int aStart,
                                const juce::AudioBuffer<float>& b, int bChannel, int bStart, int num)
    {
        float largest = 0.0f;

        for (int i = 0; i < num; ++i)
            largest = juce::jmax (largest, std::abs (a.getSample (aChannel, aStart + i) - b.getSample (bChannel, bStart + i)));

        return largest;
    }

    //==============================================================================
    // All components of one type in an editor (or any component), however deep they sit
    template <typename ComponentType>
    std::vector<ComponentType*> findComponents (juce::Component& parent)
    {
        std::vector<ComponentType*> found;

        for (auto* child : parent.getChildren())
        {
            if (auto* match = dynamic_cast<ComponentType*> (child))
                found.push_back (match);

            for (auto* match : findComponents<ComponentType> (*child))
                found.push_back (match);
        }

        return found;
    }
}
