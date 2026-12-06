#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

//==============================================================================
// Rotary knob with its name above and value below. attachTo() connects it to a parameter,
// and can be called again to switch parameters (the pad knobs follow the selected pad).
// Double-click resets it to the parameter's default.
class Knob : public juce::Component
{
public:
    explicit Knob (const juce::String& name);

    void attachTo (juce::AudioProcessorValueTreeState& state, const juce::String& paramID);

    static constexpr int width  = 84;
    static constexpr int height = 100;

    void resized() override;
    void setTooltip (const juce::String& text) { slider.setTooltip (text); }

private:
    juce::Slider slider;
    juce::Label  label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Knob)
};
