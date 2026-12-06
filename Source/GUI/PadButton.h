#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Samples/SampleBank.h"

//==============================================================================
// One drum pad: shows its number, note and sample, lights up when hit.
// - Click: plays it (onPress/onRelease) and selects it.
// - Right-click: menu with Load Sample... and Clear.
// - Drop an audio file on it to load that file; drop a folder to load the whole folder as a kit.
//
// It only reports what the user did through the callbacks; the editor decides what happens.
class PadButton : public juce::Component,
                  public juce::FileDragAndDropTarget
{
public:
    explicit PadButton (int padIndex);

    void setSample (const juce::String& name, SampleBank::Status status);
    void setSelected (bool shouldBeSelected);

    // Lights the pad up; advanceFlash() (from the editor's timer) fades it again
    void flash();
    void advanceFlash();

    std::function<void()> onPress, onRelease, onLoadRequest, onClear;
    std::function<void (const juce::File&)> onFileDropped;     // an audio file
    std::function<void (const juce::File&)> onFolderDropped;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override  { setDragOver (true); }
    void fileDragExit (const juce::StringArray&) override             { setDragOver (false); }
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    void setDragOver (bool isOver);
    void showMenu();

    const int pad;
    juce::String sampleName;
    SampleBank::Status status = SampleBank::Status::empty;
    bool selected = false, dragOver = false, pressed = false;
    float flashLevel = 0.0f;   // 1 right after a hit, fades to 0

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PadButton)
};
