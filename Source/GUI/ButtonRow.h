#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

//==============================================================================
// A row of joined buttons of which one is on, e.g. A | B | A+B.
// Shows what setSelected() says; a click only reports the choice through onSelect.
class ButtonRow : public juce::Component
{
public:
    explicit ButtonRow (const juce::StringArray& names);

    void setSelected (int index);
    void setTooltip (const juce::String& text);

    std::function<void (int)> onSelect;

    void resized() override;

private:
    juce::OwnedArray<juce::TextButton> buttons;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ButtonRow)
};
