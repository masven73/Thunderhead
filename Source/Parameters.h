#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

//==============================================================================
// The 16 pads and the MIDI notes that play them.
// Pad 1 is note 36 (C1, the General MIDI kick), pad 16 is note 51: the usual drum-pad layout.
namespace Pads
{
    inline constexpr int count     = 16;
    inline constexpr int firstNote = 36;

    inline constexpr int noteForPad (int pad) noexcept   { return firstNote + pad; }

    // -1 for notes that no pad plays
    inline constexpr int padForNote (int note) noexcept
    {
        const int pad = note - firstNote;
        return (pad >= 0 && pad < count) ? pad : -1;
    }
}

//==============================================================================
// Parameter IDs, used everywhere a parameter is looked up (processor, engine, editor).
//
// Never change the text of an ID: DAW projects store parameters by ID.
namespace ParamID
{
    inline constexpr const char* gain = "gain";

    // Per-pad parameters: the full ID is "pad1Volume" ... "pad16Volume", made by padParamID()
    inline constexpr const char* padVolume = "Volume";
    inline constexpr const char* padPan    = "Pan";
    inline constexpr const char* padTune   = "Tune";
    inline constexpr const char* padChoke  = "Choke";
}

// Full ID of a per-pad parameter, e.g. padParamID (0, ParamID::padVolume) = "pad1Volume".
// Builds a String, so call it in constructors only, never on the audio thread.
inline juce::String padParamID (int pad, const char* suffix)
{
    return "pad" + juce::String (pad + 1) + suffix;
}

//==============================================================================
// Choke groups: hitting a pad silences every pad in the same group (e.g. closed hi-hat stops open hi-hat).
// Projects store the menu index: never reorder, only add at the end.
namespace ChokeGroup
{
    enum Group { off = 0, count = 9 };   // 1..8 are groups 1..8

    inline const juce::StringArray names { "Off", "1", "2", "3", "4", "5", "6", "7", "8" };
}

// Volume knob range in dB; the bottom position is silence
namespace PadVolume
{
    inline constexpr float minDb = -48.0f;
    inline constexpr float maxDb = 6.0f;
}

// Tune knob range in semitones
namespace PadTune
{
    inline constexpr float maxSemitones = 24.0f;
}

//==============================================================================
// Fetches a parameter's value pointer once, at construction. Asserts if the ID doesn't exist.
inline std::atomic<float>* getRawParameter (juce::AudioProcessorValueTreeState& state, const juce::String& id)
{
    auto* value = state.getRawParameterValue (id);
    jassert (value != nullptr);   // an ID missing from createParameterLayout()
    return value;
}
