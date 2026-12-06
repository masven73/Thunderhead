#include "GUI/Menu.h"

Menu::Menu (const juce::String& name)
{
    addAndMakeVisible (box);

    label.setText (name, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setFont (juce::Font (juce::FontOptions (13.0f)));
    addAndMakeVisible (label);
}

void Menu::attachTo (juce::AudioProcessorValueTreeState& state, const juce::String& paramID)
{
    attachment.reset();

    // The attachment selects by item index, so fill the box with the parameter's own choices
    box.clear (juce::dontSendNotification);

    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (paramID)))
        box.addItemList (choice->choices, 1);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (state, paramID, box);
}

void Menu::resized()
{
    auto r = getLocalBounds();
    label.setBounds (r.removeFromTop (18));
    box.setBounds (r.removeFromTop (24));
}
