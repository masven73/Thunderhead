#include "PluginProcessor.h"
#include "GUI/PluginEditor.h"

ThunderheadProcessor::ThunderheadProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    gain = getRawParameter (apvts, ParamID::gain);

    for (int pad = 0; pad < Pads::count; ++pad)
        padTune[(size_t) pad] = getRawParameter (apvts, padParamID (pad, ParamID::padTune));
}

juce::AudioProcessorValueTreeState::ParameterLayout ThunderheadProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    jassert (ChokeGroup::names.size() == ChokeGroup::count);

    const auto dbAttributes = AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; });

    const auto volumeAttributes = AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int)
        {
            return v <= PadVolume::minDb ? String ("-inf dB") : String (v, 1) + " dB";
        })
        .withValueFromStringFunction ([] (const String& text)
        {
            return text.containsIgnoreCase ("inf") ? PadVolume::minDb : text.getFloatValue();
        });

    // "L 50", "C", "R 50"
    const auto panAttributes = AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int)
        {
            const int percent = roundToInt (v * 100.0f);
            return percent == 0 ? String ("C") : (percent < 0 ? "L " : "R ") + String (std::abs (percent));
        })
        .withValueFromStringFunction ([] (const String& text)
        {
            const auto t = text.trim().toUpperCase();
            const auto amount = t.retainCharacters ("0123456789.").getFloatValue() / 100.0f;
            return t.startsWithChar ('L') ? -amount : (t.startsWithChar ('R') ? amount : t.getFloatValue() / 100.0f);
        });

    const auto tuneAttributes = AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int)
        {
            return (v > 0.0f ? "+" : "") + String (v, 2) + " st";
        });

    // Version hint 1: all parameters below are part of the first release
    for (int pad = 0; pad < Pads::count; ++pad)
    {
        const auto padName = "Pad " + String (pad + 1);
        auto group = std::make_unique<AudioProcessorParameterGroup> ("pad" + String (pad + 1), padName, " | ");

        group->addChild (std::make_unique<AudioParameterFloat> (ParameterID { padParamID (pad, ParamID::padVolume), 1 },
                                                                padName + " Volume",
                                                                NormalisableRange<float> (PadVolume::minDb, PadVolume::maxDb, 0.1f, 2.0f),
                                                                0.0f, volumeAttributes));

        group->addChild (std::make_unique<AudioParameterFloat> (ParameterID { padParamID (pad, ParamID::padPan), 1 },
                                                                padName + " Pan",
                                                                NormalisableRange<float> (-1.0f, 1.0f, 0.01f),
                                                                0.0f, panAttributes));

        group->addChild (std::make_unique<AudioParameterFloat> (ParameterID { padParamID (pad, ParamID::padTune), 1 },
                                                                padName + " Tune",
                                                                NormalisableRange<float> (-PadTune::maxSemitones, PadTune::maxSemitones, 0.01f),
                                                                0.0f, tuneAttributes));

        group->addChild (std::make_unique<AudioParameterChoice> (ParameterID { padParamID (pad, ParamID::padChoke), 1 },
                                                                 padName + " Choke",
                                                                 ChokeGroup::names, ChokeGroup::off));

        layout.add (std::move (group));
    }

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::gain, 1 }, "Gain",
                                                       NormalisableRange<float> (-36.0f, 6.0f, 0.1f),
                                                       0.0f, dbAttributes));
    return layout;
}

void ThunderheadProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
    keyboardState.reset();

    smoothedGain.reset (sampleRate, 0.02);
    smoothedGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (gain->load()));
}

bool ThunderheadProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void ThunderheadProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    // Add the pads clicked in the editor
    keyboardState.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);

    engine.process (buffer, midi);

    smoothedGain.setTargetValue (juce::Decibels::decibelsToGain (gain->load()));

    if (smoothedGain.isSmoothing())
    {
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const float g = smoothedGain.getNextValue();

            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                buffer.getWritePointer (ch)[i] *= g;
        }
    }
    else
    {
        buffer.applyGain (smoothedGain.getTargetValue());
    }
}

double ThunderheadProcessor::getTailLengthSeconds() const
{
    double longest = 0.0;

    for (int pad = 0; pad < Pads::count; ++pad)
    {
        const double speed = std::pow (2.0, (double) padTune[(size_t) pad]->load() / 12.0);
        longest = juce::jmax (longest, samples.getLengthSeconds (pad) / speed);
    }

    return longest;
}

//==============================================================================
void ThunderheadProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName (SampleBank::stateType), nullptr);
    state.appendChild (samples.toValueTree(), nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void ThunderheadProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            const auto samplesState = state.getChildWithName (SampleBank::stateType);
            state.removeChild (samplesState, nullptr);

            apvts.replaceState (state);
            samples.restoreFromValueTree (samplesState);   // no SAMPLES child = all pads empty
        }
    }
}

juce::AudioProcessorEditor* ThunderheadProcessor::createEditor()
{
    return new ThunderheadEditor (*this);
}

// Called by JUCE to create the plugin instance
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ThunderheadProcessor();
}
