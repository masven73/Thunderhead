#include "GUI/ButtonRow.h"

ButtonRow::ButtonRow (const juce::StringArray& names)
{
    for (int i = 0; i < names.size(); ++i)
    {
        auto* button = buttons.add (new juce::TextButton (names[i]));
        button->setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0)
                                   | (i < names.size() - 1 ? juce::Button::ConnectedOnRight : 0));
        button->onClick = [this, i]
        {
            if (onSelect != nullptr)
                onSelect (i);
        };
        addAndMakeVisible (button);
    }
}

void ButtonRow::setSelected (int index)
{
    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->setToggleState (i == index, juce::dontSendNotification);
}

void ButtonRow::setTooltip (const juce::String& text)
{
    for (auto* button : buttons)
        button->setTooltip (text);
}

void ButtonRow::resized()
{
    auto area = getLocalBounds();

    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->setBounds (area.removeFromLeft (area.getWidth() / (buttons.size() - i)));
}
