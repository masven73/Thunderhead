#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "DSP/PadVoice.h"
#include "Samples/SampleBank.h"

//==============================================================================
// Turns MIDI notes into pad hits and mixes the playing voices.
//
// - Note 36 + n hits pad n (see Pads::), on any MIDI channel. Velocity sets the level.
// - Hits are one-shot: the sample plays to its end, note-off is ignored.
// - Volume, Pan and Tune are taken when a pad is hit, so turning them never clicks a playing hit.
// - Choke groups: a hit fades out every playing pad in the same group, including the same pad.
// - Events are sample-accurate within the block.
//
// Audio thread, apart from the constructor and prepare().
class DrumEngine
{
public:
    DrumEngine (juce::AudioProcessorValueTreeState& state, const SampleBank& sampleBank);

    void prepare (double sampleRate);

    // Adds the voices to buffer (mono or stereo), handling the MIDI events at their sample positions
    void process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi);

    void fadeOutAll() noexcept;
    int getNumActiveVoices() const noexcept;

    // Counts the hits on each pad (with or without a sample), so the editor can flash the pads
    juce::uint32 getHitCount (int pad) const noexcept { return hitCounts[(size_t) pad].load (std::memory_order_relaxed); }

    static constexpr int numVoices = 32;

private:
    void handleMidiMessage (const juce::MidiMessage& message);
    void hitPad (int pad, float velocity);
    PadVoice& findVoiceForNewHit();
    void renderVoices (juce::AudioBuffer<float>& buffer, int startSample, int numSamples);
    int getChokeGroup (int pad) const noexcept;

    struct PadParameters
    {
        std::atomic<float>* volume = nullptr;   // dB
        std::atomic<float>* pan    = nullptr;   // -1..1
        std::atomic<float>* tune   = nullptr;   // semitones
        std::atomic<float>* choke  = nullptr;   // ChokeGroup index
    };

    const SampleBank& bank;
    std::array<PadParameters, Pads::count> padParameters;
    std::array<PadVoice, numVoices> voices;
    std::array<std::atomic<juce::uint32>, Pads::count> hitCounts {};

    double currentSampleRate = 44100.0;
    juce::uint32 nextStartOrder = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrumEngine)
};
