#pragma once

#include "PluginProcessor.h"
#include "GUI/DarkLookAndFeel.h"
#include "GUI/ButtonRow.h"
#include "GUI/KitMenu.h"
#include "GUI/Knob.h"
#include "GUI/Menu.h"
#include "GUI/PadButton.h"

//==============================================================================
// Header with the kit menu, Load Folder and the Pad Bank switch, the 4x4 pad grid (pad 1 bottom left),
// and on the right the selected pad's controls and the output Gain. The pad knobs switch to whichever pad
// was clicked last, and to its A or B sound: the one that Pad Bank plays, or in A+B the one chosen next to the pad's name.
class ThunderheadEditor : public juce::AudioProcessorEditor,
                          private juce::ChangeListener,
                          private juce::Timer
{
public:
    explicit ThunderheadEditor (ThunderheadProcessor&);
    ~ThunderheadEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void parentHierarchyChanged() override;

private:
    // Everything is laid out at a fixed design size on this canvas, which is then scaled to the window:
    // dragging the window's corner makes everything bigger or smaller together.
    struct Canvas : public juce::Component
    {
        std::function<void (juce::Graphics&)> onPaint;
        void paint (juce::Graphics& g) override { if (onPaint) onPaint (g); }
    };

    void changeListenerCallback (juce::ChangeBroadcaster*) override { refreshPads(); }
    void timerCallback() override;

    void layOutCanvas();
    void paintCanvas (juce::Graphics&);
    void refreshPads();
    void selectPad (int pad);
    void chooseSampleFile (int pad);
    void chooseFolder();
    void loadFolder (const juce::File& folder);
    void loadKit (const juce::File& file);
    void saveKit (const juce::File& file);
    void newKit();        // asks first when there are samples on the pads
    void clearForNewKit();
    void showMessage (const juce::String& title, const juce::String& message);

    int getPadBankMode() const;                 // PadBank::Mode
    int getEditedBank() const;                  // the bank whose sounds the controls edit
    int getPadNote (int pad) const;             // the note that plays the pad, as Pad Bank is set
    int getEditedSound (int pad) const          { return Sounds::indexOf (pad, getEditedBank()); }
    void drawSection (juce::Graphics&, juce::Rectangle<int> area, const juce::String& title) const;

    DarkLookAndFeel lookAndFeel;   // first: must outlive all components

    ThunderheadProcessor& drumProcessor;
    Canvas canvas;   // holds all the controls
    juce::TooltipWindow tooltipWindow { this, 600 };

    KitMenu kitMenu { Kit::getKitsFolder() };
    juce::TextButton previousKitButton { "<" }, nextKitButton { ">" };
    juce::TextButton loadFolderButton { "Load Folder..." };
    ButtonRow padBankSwitch { PadBank::names };
    std::unique_ptr<juce::ParameterAttachment> padBankAttachment;

    juce::OwnedArray<PadButton> pads;

    juce::Label padTitle, sampleLabel;
    ButtonRow editedBankSwitch { { "A", "B" } };   // only in A+B
    juce::TextButton loadSampleButton { "Load..." }, clearButton { "Clear" };
    Knob volumeKnob { "Volume" }, panKnob { "Pan" }, tuneKnob { "Tune" };
    Menu chokeMenu { "Choke Group" }, outputMenu { "Output" };
    Knob gainKnob { "Gain" };

    juce::Image appIcon;   // next to the title, and in the standalone window's title bar
    juce::Rectangle<int> padSection, outputSection;   // drawn in paintCanvas()

    std::unique_ptr<juce::FileChooser> fileChooser;
    juce::ScopedMessageBox newKitQuestion;   // closed with the editor
    std::array<juce::uint32, Pads::count> shownHitCounts {};
    int pressedNote = -1;   // of the pad held down with the mouse: a kit loaded meanwhile may change the notes

    bool sizeRestored = false;   // the window has its saved size: from now on, resizing saves the scale

    static constexpr int headerHeight = 52;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ThunderheadEditor)
};
