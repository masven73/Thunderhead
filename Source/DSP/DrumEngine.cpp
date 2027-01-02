#include "DSP/DrumEngine.h"

DrumEngine::DrumEngine (juce::AudioProcessorValueTreeState& state, const SampleBank& sampleBank)
    : bank (sampleBank)
{
    for (int sound = 0; sound < Sounds::count; ++sound)
    {
        auto& p = soundParameters[(size_t) sound];
        p.volume = getRawParameter (state, soundParamID (sound, ParamID::padVolume));
        p.pan    = getRawParameter (state, soundParamID (sound, ParamID::padPan));
        p.tune   = getRawParameter (state, soundParamID (sound, ParamID::padTune));
        p.choke  = getRawParameter (state, soundParamID (sound, ParamID::padChoke));
        p.output = getRawParameter (state, soundParamID (sound, ParamID::padOutput));
    }

    padBank = getRawParameter (state, ParamID::padBank);
}

void DrumEngine::prepare (double sampleRate)
{
    currentSampleRate = sampleRate;

    for (auto& voice : voices)
    {
        voice.stop();
        voice.prepare (sampleRate);
    }
}

void DrumEngine::process (const Outputs& outputs, int numSamples, const juce::MidiBuffer& midi)
{
    int position = 0;

    for (const auto metadata : midi)
    {
        const int eventTime = juce::jlimit (0, numSamples, metadata.samplePosition);

        if (eventTime > position)
        {
            renderVoices (outputs, position, eventTime - position);
            position = eventTime;
        }

        handleMidiMessage (metadata.getMessage());
    }

    if (position < numSamples)
        renderVoices (outputs, position, numSamples - position);
}

void DrumEngine::fadeOutAll() noexcept
{
    for (auto& voice : voices)
        voice.fadeOut();
}

int DrumEngine::getNumActiveVoices() const noexcept
{
    int count = 0;

    for (const auto& voice : voices)
        if (voice.isActive())
            ++count;

    return count;
}

//==============================================================================
void DrumEngine::handleMidiMessage (const juce::MidiMessage& message)
{
    if (message.isNoteOn())   // velocity 0 counts as note-off, which drums ignore
    {
        handleNote (message.getNoteNumber(), message.getFloatVelocity());
    }
    else if (message.isAllNotesOff() || message.isAllSoundOff())
    {
        fadeOutAll();
    }
}

void DrumEngine::handleNote (int note, float velocity)
{
    const int mode = juce::roundToInt (padBank->load());

    for (int pad = 0; pad < Pads::count; ++pad)
    {
        // The A note is the pad's note: Pad Bank decides what it plays. A B sound with a note of its own can always be played by it.
        if (bank.getNote (Sounds::indexOf (pad, Sounds::bankA)) == note)
            hitPad (pad, PadBank::plays (mode, Sounds::bankA), PadBank::plays (mode, Sounds::bankB), velocity);
        else if (bank.getNote (Sounds::indexOf (pad, Sounds::bankB)) == note)
            hitPad (pad, false, true, velocity);
    }
}

void DrumEngine::hitPad (int pad, bool playA, bool playB, float velocity)
{
    hitCounts[(size_t) pad].fetch_add (1, std::memory_order_relaxed);

    // Taking the references here (an atomic increment) keeps the samples alive while they play
    std::array<Sample::Ptr, Sounds::numBanks> hitSamples;

    if (playA)
        hitSamples[Sounds::bankA] = bank.getSample (Sounds::indexOf (pad, Sounds::bankA));

    if (playB)
        hitSamples[Sounds::bankB] = bank.getSample (Sounds::indexOf (pad, Sounds::bankB));

    // Choke first, for both sounds, so that they don't choke each other. Silences the sounds in the same group
    // (this one too, so an open hi-hat doesn't pile up).
    for (int b = 0; b < Sounds::numBanks; ++b)
    {
        const int group = getChokeGroup (Sounds::indexOf (pad, b));

        if (hitSamples[(size_t) b] != nullptr && group != ChokeGroup::off)
            for (auto& voice : voices)
                if (voice.isActive() && getChokeGroup (voice.getSound()) == group)
                    voice.fadeOut();
    }

    for (int b = 0; b < Sounds::numBanks; ++b)
        if (hitSamples[(size_t) b] != nullptr)
            startSound (Sounds::indexOf (pad, b), std::move (hitSamples[(size_t) b]), velocity);
}

void DrumEngine::startSound (int sound, Sample::Ptr sample, float velocity)
{
    const auto& p = soundParameters[(size_t) sound];
    const float gain = juce::Decibels::decibelsToGain (p.volume->load(), PadVolume::minDb) * velocity;

    if (gain <= 0.0f)
        return;

    // Balance: centre leaves both sides at full level, turning one way lowers the other side
    const float pan = p.pan->load();
    const float left  = gain * juce::jmin (1.0f, 1.0f - pan);
    const float right = gain * juce::jmin (1.0f, 1.0f + pan);

    // Step through the sample at its own rate, shifted by Tune
    const double increment = sample->getSampleRate() / currentSampleRate
                           * std::pow (2.0, (double) p.tune->load() / 12.0);

    const int output = juce::jlimit (0, OutputBus::count - 1, juce::roundToInt (p.output->load()));

    findVoiceForNewHit().start (std::move (sample), sound, output, left, right, increment, nextStartOrder++);
}

PadVoice& DrumEngine::findVoiceForNewHit()
{
    PadVoice* oldestFading = nullptr;
    PadVoice* oldest = nullptr;

    // Start order counts up and may wrap: compare by age (distance from nextStartOrder)
    auto age = [this] (const PadVoice& v) { return nextStartOrder - v.getStartOrder(); };

    for (auto& voice : voices)
    {
        if (! voice.isActive())
            return voice;

        if (voice.isFadingOut() && (oldestFading == nullptr || age (voice) > age (*oldestFading)))
            oldestFading = &voice;

        if (oldest == nullptr || age (voice) > age (*oldest))
            oldest = &voice;
    }

    // All busy: take a voice that is already fading out, otherwise the oldest hit
    return oldestFading != nullptr ? *oldestFading : *oldest;
}

void DrumEngine::renderVoices (const Outputs& outputs, int startSample, int numSamples)
{
    for (auto& voice : voices)
        voice.render (outputs[(size_t) voice.getOutput()], startSample, numSamples);
}

int DrumEngine::getChokeGroup (int sound) const noexcept
{
    return sound >= 0 ? juce::roundToInt (soundParameters[(size_t) sound].choke->load()) : ChokeGroup::off;
}
