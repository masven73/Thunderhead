#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

//==============================================================================
// One loaded audio file: its samples (1 or 2 channels) at the file's own sample rate.
// Never changed after loading, so the audio thread can read it without locks.
//
// Reference counted: a playing voice holds a Ptr, so a sample that is replaced on its pad keeps
// playing to the end. SampleBank holds one reference too and frees the sample on the message thread
// once nothing else uses it, so the audio thread never deletes one.
class Sample : public juce::ReferenceCountedObject
{
public:
    using Ptr = juce::ReferenceCountedObjectPtr<Sample>;

    Sample (juce::AudioBuffer<float>&& audio, double rate, const juce::String& sampleName)
        : buffer (std::move (audio)), sampleRate (rate), name (sampleName)
    {
    }

    const juce::AudioBuffer<float>& getBuffer() const noexcept { return buffer; }
    int getNumSamples() const noexcept                         { return buffer.getNumSamples(); }
    int getNumChannels() const noexcept                        { return buffer.getNumChannels(); }
    double getSampleRate() const noexcept                      { return sampleRate; }
    double getLengthSeconds() const noexcept                   { return getNumSamples() / sampleRate; }
    const juce::String& getName() const noexcept               { return name; }

private:
    const juce::AudioBuffer<float> buffer;
    const double sampleRate;
    const juce::String name;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Sample)
};
