#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

//==============================================================================
// The 16 pads and the MIDI notes that play them.
// Without a kit, pad 1 is note 36 and pad 16 is note 51, the usual layout of drum-pad controllers.
// A kit can give every sound its own note (SampleBank::getNote()).
namespace Pads
{
    inline constexpr int count     = 16;
    inline constexpr int firstNote = 36;

    inline constexpr int defaultNote (int pad) noexcept  { return firstNote + pad; }

    // "36 C2". The number comes first because programs differ in how they count octaves;
    // the name uses standard pitch notation, where middle C (60) is C4.
    inline juce::String noteText (int note)
    {
        return juce::String (note) + " " + juce::MidiMessage::getMidiNoteName (note, true, true, 4);
    }
}

//==============================================================================
// Every pad holds two sounds, A and B, each with its own sample, settings and MIDI note. The Pad Bank setting
// decides whether the pads play their A sounds, their B sounds, or both at once.
//
// Sounds are numbered 0..31: first the A sounds of pads 1-16, then the B sounds.
namespace Sounds
{
    enum Bank { bankA = 0, bankB = 1 };

    inline constexpr int numBanks = 2;
    inline constexpr int count    = Pads::count * numBanks;

    inline constexpr int indexOf (int pad, int bank) noexcept  { return bank * Pads::count + pad; }
    inline constexpr int padOf (int sound) noexcept            { return sound % Pads::count; }
    inline constexpr int bankOf (int sound) noexcept           { return sound / Pads::count; }

    inline juce::String bankName (int bank)                    { return bank == bankB ? "B" : "A"; }
}

// Pad Bank setting. Projects store the menu index: never reorder, only add at the end.
namespace PadBank
{
    enum Mode { a = 0, b, both, count };

    inline const juce::StringArray names { "A", "B", "A+B" };

    inline constexpr bool plays (int mode, int bank) noexcept
    {
        return mode == both || mode == (bank == Sounds::bankB ? b : a);
    }
}

//==============================================================================
// Parameter IDs, used everywhere a parameter is looked up (processor, engine, editor).
//
// Never change the text of an ID: DAW projects store parameters by ID.
namespace ParamID
{
    inline constexpr const char* gain    = "gain";
    inline constexpr const char* padBank = "padBank";   // PadBank::Mode

    // Per-pad parameters: the full ID is "pad1Volume" ... "pad16Volume" for the A sounds
    // and "pad1BVolume" ... "pad16BVolume" for the B sounds, made by padParamID() or soundParamID()
    inline constexpr const char* padVolume = "Volume";
    inline constexpr const char* padPan    = "Pan";
    inline constexpr const char* padTune   = "Tune";
    inline constexpr const char* padChoke  = "Choke";
    inline constexpr const char* padOutput = "Output";   // OutputBus index
}

// Full ID of a per-pad parameter, e.g. padParamID (0, ParamID::padVolume) = "pad1Volume".
// Builds a String, so call it in constructors only, never on the audio thread.
inline juce::String padParamID (int pad, const char* suffix)
{
    return "pad" + juce::String (pad + 1) + suffix;
}

// The same for a sound (0..31, see Sounds::): "pad1Volume" for the A sound of pad 1, "pad1BVolume" for its B sound
inline juce::String soundParamID (int sound, const char* suffix)
{
    return "pad" + juce::String (Sounds::padOf (sound) + 1)
         + (Sounds::bankOf (sound) == Sounds::bankB ? "B" : "") + suffix;
}

//==============================================================================
// Choke groups: hitting a pad silences every sound in the same group (e.g. closed hi-hat stops open hi-hat).
// Projects store the menu index: never reorder, only add at the end.
namespace ChokeGroup
{
    enum Group { off = 0, count = 9 };   // 1..8 are groups 1..8

    inline const juce::StringArray names { "Off", "1", "2", "3", "4", "5", "6", "7", "8" };
}

// The plugin's outputs, each a mixer channel of its own in the DAW: the main one, and 15 that are off until the DAW
// switches them on. A sound sent to an output that is off plays on the main one (also in the standalone app, which has no others).
// Projects store the menu index: never reorder, only add at the end.
namespace OutputBus
{
    enum Bus { main = 0, count = 16 };

    inline const juce::StringArray names { "Main", "Out 2", "Out 3", "Out 4", "Out 5", "Out 6", "Out 7", "Out 8",
                                           "Out 9", "Out 10", "Out 11", "Out 12", "Out 13", "Out 14", "Out 15", "Out 16" };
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
