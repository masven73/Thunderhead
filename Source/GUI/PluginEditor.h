#pragma once

#include "PluginProcessor.h"
#include "GUI/DarkLookAndFeel.h"
#include "GUI/Knob.h"
#include "GUI/Menu.h"
#include "GUI/PadButton.h"

//==============================================================================
// Header with Load Folder, the 4x4 pad grid (pad 1 bottom left), and on the right the selected pad's
// controls and the output Gain. The pad knobs switch to whichever pad was clicked last.
class ThunderheadEditor : public juce::AudioProcessorEditor,
                          private juce::ChangeListener,
                          private juce::Timer
{
public:
    explicit ThunderheadEditor (ThunderheadProcessor&);
    ~ThunderheadEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refreshPads(); }
    void timerCallback() override;

    void refreshPads();
    void selectPad (int pad);
    void chooseSampleFile (int pad);
    void chooseFolder();
    void loadFolder (const juce::File& folder);
    void drawSection (juce::Graphics&, juce::Rectangle<int> area, const juce::String& title) const;

    DarkLookAndFeel lookAndFeel;   // first: must outlive all components

    ThunderheadProcessor& drumProcessor;
    juce::TooltipWindow tooltipWindow { this, 600 };

    juce::TextButton loadFolderButton { "Load Folder..." };
    juce::Label kitLabel;

    juce::OwnedArray<PadButton> pads;

    juce::Label padTitle, sampleLabel;
    juce::TextButton loadSampleButton { "Load..." }, clearButton { "Clear" };
    Knob volumeKnob { "Volume" }, panKnob { "Pan" }, tuneKnob { "Tune" };
    Menu chokeMenu { "Choke Group" };
    Knob gainKnob { "Gain" };

    juce::Rectangle<int> padSection, outputSection;   // drawn in paint()

    std::unique_ptr<juce::FileChooser> fileChooser;
    std::array<juce::uint32, Pads::count> shownHitCounts {};

    static constexpr int headerHeight = 52;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ThunderheadEditor)
};
