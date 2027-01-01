#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "Samples/SampleBank.h"

//==============================================================================
// A drum kit as saved in a .thkit file (XML): the Pad Bank setting, and for every sound the path of its sample
// and its MIDI note, Volume, Pan, Tune and Choke. The output Gain isn't part of a kit.
//
//   <THUNDERHEADKIT version="1" bank="A+B">
//     <SOUND pad="1" bank="A" note="36" path="D:\Samples\Kick.wav" volume="0.0" pan="0.0" tune="0.0" choke="0"/>
//
// Sounds that aren't listed are empty. Settings left out have their default value.
// Samples inside the kit file's folder are saved with a path relative to it, so that folder can be moved
// or copied as a whole; others are saved with their full path.
//
// Message thread only.
struct Kit
{
    struct Sound
    {
        juce::File file;       // File() = empty
        int note     = -1;     // -1 = the pad's default note
        float volume = 0.0f;   // dB
        float pan    = 0.0f;   // -1..1
        float tune   = 0.0f;   // semitones
        int choke    = ChokeGroup::off;
    };

    juce::String name;         // the kit file's name without extension
    int padBank = PadBank::a;
    std::array<Sound, Sounds::count> sounds;

    //==============================================================================
    // Empty if the file can't be read or isn't a kit
    static std::optional<Kit> load (const juce::File& file);
    bool save (const juce::File& file) const;

    // What is on the pads now
    static Kit capture (juce::AudioProcessorValueTreeState& state, const SampleBank& bank);

    // Puts the kit on the pads, replacing everything there. The samples load in the background.
    void apply (juce::AudioProcessorValueTreeState& state, SampleBank& bank) const;

    //==============================================================================
    static constexpr const char* fileExtension = ".thkit";

    // Where the kit menu looks: Documents\Thunderhead\Kits
    static juce::File getKitsFolder();
};
