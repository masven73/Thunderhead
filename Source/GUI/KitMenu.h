#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Samples/Kit.h"

//==============================================================================
// Button that shows the name of the kit and opens the list of kits: the kit files in the kits folder (subfolders become submenus),
// then New Kit, and Open Kit... and Save Kit As... for kits anywhere on disk.
//
// step() goes to the next or previous kit of the list, for the < and > buttons beside it.
//
// It only reports what was chosen through the callbacks; the editor loads, saves and empties the pads.
class KitMenu : public juce::TextButton
{
public:
    explicit KitMenu (const juce::File& kitsFolder);

    // +1 = next kit, -1 = previous, in menu order (kits in subfolders included) and around at the ends.
    // When no kit of the list is loaded: the first or the last one.
    void step (int direction);

    // The name on the button. Empty (no kit): "Kits".
    void setShownName (const juce::String& name);

    void paintButton (juce::Graphics&, bool isHighlighted, bool isDown) override;

    std::function<void (const juce::File&)> onLoad, onSave;
    std::function<void()> onNew;
    std::function<juce::String()> getCurrentKitName;   // ticked in the menu, and the suggested name when saving

private:
    void showMenu();
    void addKits (juce::PopupMenu& menu, const juce::File& parent, int depth);
    void load (const juce::File& kit);
    juce::String getCurrentName() const;
    void chooseFileToOpen();
    void chooseFileToSave();

    const juce::File folder;

    // The kit loaded last, and the kit name shown after that. While that name stays, step() goes on from this file:
    // the name alone isn't enough when two subfolders have kits of the same name, or a kit couldn't be read.
    juce::File lastKit;
    juce::String nameAfterLoad;

    std::unique_ptr<juce::FileChooser> fileChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KitMenu)
};
