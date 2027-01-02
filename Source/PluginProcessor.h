#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "Parameters.h"
#include "DSP/DrumEngine.h"
#include "Samples/SampleBank.h"

class ThunderheadProcessor : public juce::AudioProcessor
{
public:
    ThunderheadProcessor();
    ~ThunderheadProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override           { return true; }
    bool producesMidi() const override          { return false; }
    bool isMidiEffect() const override          { return false; }

    // Hits play to the end of their sample after the last note: the longest sample (A or B), at its Tune
    double getTailLengthSeconds() const override;

    int getNumPrograms() override                               { return 1; }
    int getCurrentProgram() override                            { return 0; }
    void setCurrentProgram (int) override                       {}
    const juce::String getProgramName (int) override            { return {}; }
    void changeProgramName (int, const juce::String&) override  {}

    // Parameters plus the sample paths (SampleBank::toValueTree)
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    SampleBank samples;

    // Pads clicked in the editor become MIDI notes here
    juce::MidiKeyboardState keyboardState;

    // The pad the editor shows controls for; kept here so it survives closing the editor (not saved)
    int selectedPad = 0;

    // In A+B, the sound of the pad the editor shows controls for (Sounds::Bank); kept here like selectedPad
    int selectedBank = Sounds::bankA;

    // For the editor's pad flashes
    juce::uint32 getHitCount (int pad) const noexcept { return engine.getHitCount (pad); }

    // Voices playing right now (for the tests)
    int getNumActiveVoices() const noexcept { return engine.getNumActiveVoices(); }

private:
    static BusesProperties createBuses();
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    DrumEngine::Outputs getOutputs (juce::AudioBuffer<float>&) const;

    DrumEngine engine { apvts, samples };   // after samples: destroyed first, releasing the voices' samples

    std::array<std::atomic<float>*, Sounds::count> soundTune {};
    std::atomic<float>* gain = nullptr;
    juce::SmoothedValue<float> smoothedGain;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ThunderheadProcessor)
};
