#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "DSP/PadVoice.h"
#include "Samples/SampleBank.h"

//==============================================================================
// Turns MIDI notes into pad hits and mixes the playing voices.
//
// - Every sound has a MIDI note (SampleBank::getNote()), on any MIDI channel. Velocity sets the level.
// - The A sound's note is the pad's note: Pad Bank decides whether it plays the A sound, the B sound or both.
//   A B sound with a note of its own (kits) is also played by that note, whatever Pad Bank says.
// - Hits are one-shot: the sample plays to its end, note-off is ignored.
// - Volume, Pan and Tune are taken when a pad is hit, so turning them never clicks a playing hit.
// - Choke groups: a hit fades out every playing sound in the same group, including its own.
//   The two sounds of one hit never choke each other.
// - Every sound goes to the output chosen for it, also taken when the pad is hit.
// - Events are sample-accurate within the block.
//
// Audio thread, apart from the constructor and prepare().
class DrumEngine
{
public:
    DrumEngine (juce::AudioProcessorValueTreeState& state, const SampleBank& sampleBank);

    void prepare (double sampleRate);

    // One per OutputBus. An output that is off has the main one's channels.
    using Outputs = std::array<OutputChannels, OutputBus::count>;

    // Adds the voices to the outputs, handling the MIDI events at their sample positions
    void process (const Outputs& outputs, int numSamples, const juce::MidiBuffer& midi);

    void fadeOutAll() noexcept;
    int getNumActiveVoices() const noexcept;

    // Counts the hits on each pad (with or without a sample), so the editor can flash the pads
    juce::uint32 getHitCount (int pad) const noexcept { return hitCounts[(size_t) pad].load (std::memory_order_relaxed); }

    static constexpr int numVoices = 32;

private:
    void handleMidiMessage (const juce::MidiMessage& message);
    void handleNote (int note, float velocity);
    void hitPad (int pad, bool playA, bool playB, float velocity);
    void startSound (int sound, Sample::Ptr sample, float velocity);
    PadVoice& findVoiceForNewHit();
    void renderVoices (const Outputs& outputs, int startSample, int numSamples);
    int getChokeGroup (int sound) const noexcept;

    struct SoundParameters
    {
        std::atomic<float>* volume = nullptr;   // dB
        std::atomic<float>* pan    = nullptr;   // -1..1
        std::atomic<float>* tune   = nullptr;   // semitones
        std::atomic<float>* choke  = nullptr;   // ChokeGroup index
        std::atomic<float>* output = nullptr;   // OutputBus index
    };

    const SampleBank& bank;
    std::array<SoundParameters, Sounds::count> soundParameters;
    std::atomic<float>* padBank = nullptr;   // PadBank::Mode
    std::array<PadVoice, numVoices> voices;
    std::array<std::atomic<juce::uint32>, Pads::count> hitCounts {};

    double currentSampleRate = 44100.0;
    juce::uint32 nextStartOrder = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrumEngine)
};
