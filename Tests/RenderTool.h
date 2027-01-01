#pragma once

#include "PluginProcessor.h"

//==============================================================================
// Command-line tools for listening to kits and comparing them. Not tests, but they use the same processor.
//
//   Thunderhead_Tests.exe --render <kit> <midi file|beat|pads> <out.wav> [paramID=value ...]
//   Thunderhead_Tests.exe --measure <kit or folder> [out.csv]
//
// See RenderTool.cpp.
namespace RenderTool
{
    // Both return the exit code: 0 = done, 2 = wrong arguments or a file that can't be read or written
    int render (const juce::StringArray& args);
    int measure (const juce::StringArray& args);

    // The parts they're made of (for the tests) --------------------------------

    // Puts a kit on the pads and waits for its samples. Returns what went wrong, or "".
    juce::String loadKit (ThunderheadProcessor& processor, const juce::File& kitFile);

    // Two patterns that every kit can play, on the notes of its own pads; times in seconds
    juce::MidiMessageSequence makeBeat (const SampleBank& bank);   // 4 bars: kick, snare, hi-hats, a crash and a tom fill
    juce::MidiMessageSequence makePads (const SampleBank& bank);   // pads 1-16 after each other, one a second

    // Plays the events from the start, plus 2 s: 48 kHz stereo
    juce::AudioBuffer<float> play (ThunderheadProcessor& processor, const juce::MidiMessageSequence& events);
}
