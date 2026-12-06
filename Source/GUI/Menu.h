#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

//==============================================================================
// Drop-down menu with its name above, for a choice parameter. Like Knob, attachTo() can switch parameters.
class Menu : public juce::Component
{
public:
    explicit Menu (const juce::String& name);

    void attachTo (juce::AudioProcessorValueTreeState& state, const juce::String& paramID);

    void resized() override;
    void setTooltip (const juce::String& text) { box.setTooltip (text); }

private:
    juce::ComboBox box;
    juce::Label    label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Menu)
};
