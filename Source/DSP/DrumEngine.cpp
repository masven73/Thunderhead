#include "DSP/DrumEngine.h"

DrumEngine::DrumEngine (juce::AudioProcessorValueTreeState& state, const SampleBank& sampleBank)
    : bank (sampleBank)
{
    for (int pad = 0; pad < Pads::count; ++pad)
    {
        auto& p = padParameters[(size_t) pad];
        p.volume = getRawParameter (state, padParamID (pad, ParamID::padVolume));
        p.pan    = getRawParameter (state, padParamID (pad, ParamID::padPan));
        p.tune   = getRawParameter (state, padParamID (pad, ParamID::padTune));
        p.choke  = getRawParameter (state, padParamID (pad, ParamID::padChoke));
    }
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

void DrumEngine::process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi)
{
    const int numSamples = buffer.getNumSamples();
    int position = 0;

    for (const auto metadata : midi)
    {
        const int eventTime = juce::jlimit (0, numSamples, metadata.samplePosition);

        if (eventTime > position)
        {
            renderVoices (buffer, position, eventTime - position);
            position = eventTime;
        }

        handleMidiMessage (metadata.getMessage());
    }

    if (position < numSamples)
        renderVoices (buffer, position, numSamples - position);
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
        const int pad = Pads::padForNote (message.getNoteNumber());

        if (pad >= 0)
            hitPad (pad, message.getFloatVelocity());
    }
    else if (message.isAllNotesOff() || message.isAllSoundOff())
    {
        fadeOutAll();
    }
}

void DrumEngine::hitPad (int pad, float velocity)
{
    hitCounts[(size_t) pad].fetch_add (1, std::memory_order_relaxed);

    auto* sample = bank.getSample (pad);

    if (sample == nullptr)
        return;

    // Choke: silence the pads in the same group (this one too, so an open hi-hat doesn't pile up)
    const int group = getChokeGroup (pad);

    if (group != ChokeGroup::off)
        for (auto& voice : voices)
            if (voice.isActive() && getChokeGroup (voice.getPad()) == group)
                voice.fadeOut();

    const auto& p = padParameters[(size_t) pad];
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

    // Taking the reference here (an atomic increment) keeps the sample alive while it plays
    findVoiceForNewHit().start (Sample::Ptr (sample), pad, left, right, increment, nextStartOrder++);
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

void DrumEngine::renderVoices (juce::AudioBuffer<float>& buffer, int startSample, int numSamples)
{
    for (auto& voice : voices)
        voice.render (buffer, startSample, numSamples);
}

int DrumEngine::getChokeGroup (int pad) const noexcept
{
    return pad >= 0 ? juce::roundToInt (padParameters[(size_t) pad].choke->load()) : ChokeGroup::off;
}
