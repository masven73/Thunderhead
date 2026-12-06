#include "GUI/PluginEditor.h"

namespace
{
    constexpr float clickVelocity = 100.0f / 127.0f;   // pads clicked with the mouse
}

ThunderheadEditor::ThunderheadEditor (ThunderheadProcessor& p)
    : AudioProcessorEditor (&p), drumProcessor (p)
{
    setLookAndFeel (&lookAndFeel);

    // Header
    loadFolderButton.setTooltip ("Puts the WAV, AIFF and FLAC files of a folder on the pads, in name order.\n"
                                 "You can also drop a folder onto any pad.");
    loadFolderButton.onClick = [this] { chooseFolder(); };
    addAndMakeVisible (loadFolderButton);

    kitLabel.setColour (juce::Label::textColourId, Theme::dimText);
    addAndMakeVisible (kitLabel);

    // Pads
    for (int pad = 0; pad < Pads::count; ++pad)
    {
        auto* button = pads.add (new PadButton (pad));
        const int note = Pads::noteForPad (pad);

        button->onPress = [this, pad, note]
        {
            selectPad (pad);
            drumProcessor.keyboardState.noteOn (10, note, clickVelocity);
        };
        button->onRelease      = [this, note] { drumProcessor.keyboardState.noteOff (10, note, 0.0f); };
        button->onLoadRequest  = [this, pad] { chooseSampleFile (pad); };
        button->onClear        = [this, pad] { drumProcessor.samples.clearPad (pad); };
        button->onFileDropped  = [this, pad] (const juce::File& file)
        {
            selectPad (pad);
            drumProcessor.samples.loadFile (pad, file);
        };
        button->onFolderDropped = [this] (const juce::File& folder) { loadFolder (folder); };

        addAndMakeVisible (button);
        shownHitCounts[(size_t) pad] = drumProcessor.getHitCount (pad);   // don't flash old hits on opening
    }

    // Selected pad
    padTitle.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    padTitle.setColour (juce::Label::textColourId, Theme::text);
    addAndMakeVisible (padTitle);

    sampleLabel.setColour (juce::Label::textColourId, Theme::dimText);
    sampleLabel.setMinimumHorizontalScale (0.7f);
    addAndMakeVisible (sampleLabel);

    loadSampleButton.setTooltip ("Load a WAV, AIFF or FLAC file onto this pad (or drop one onto the pad)");
    loadSampleButton.onClick = [this] { chooseSampleFile (drumProcessor.selectedPad); };
    addAndMakeVisible (loadSampleButton);

    clearButton.onClick = [this] { drumProcessor.samples.clearPad (drumProcessor.selectedPad); };
    addAndMakeVisible (clearButton);

    volumeKnob.setTooltip ("Level of this pad. Set when the pad is hit.");
    panKnob.setTooltip ("Left/right position of this pad");
    tuneKnob.setTooltip ("Pitch in semitones. Higher also plays the sample faster (shorter), lower slower.");
    chokeMenu.setTooltip ("Hitting a pad silences the pads in the same group, e.g. a closed hi-hat stops the open one");

    for (auto* c : std::initializer_list<juce::Component*> { &volumeKnob, &panKnob, &tuneKnob, &chokeMenu })
        addAndMakeVisible (c);

    // Output
    gainKnob.attachTo (drumProcessor.apvts, ParamID::gain);
    gainKnob.setTooltip ("Output level of the whole drum machine");
    addAndMakeVisible (gainKnob);

    drumProcessor.samples.addChangeListener (this);

    selectPad (drumProcessor.selectedPad);
    refreshPads();

    setSize (820, 524);
    startTimerHz (30);
}

ThunderheadEditor::~ThunderheadEditor()
{
    drumProcessor.samples.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

//==============================================================================
void ThunderheadEditor::paint (juce::Graphics& g)
{
    g.fillAll (Theme::background);

    auto header = getLocalBounds().removeFromTop (headerHeight);
    g.setColour (Theme::header);
    g.fillRect (header);
    g.setColour (Theme::outline);
    g.drawHorizontalLine (headerHeight - 1, 0.0f, (float) getWidth());

    g.setColour (Theme::accent);
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText ("THUNDERHEAD", header.withTrimmedLeft (18), juce::Justification::centredLeft);

    drawSection (g, padSection, "Pad");
    drawSection (g, outputSection, "Output");
}

void ThunderheadEditor::drawSection (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& title) const
{
    g.setColour (Theme::panel);
    g.fillRoundedRectangle (area.toFloat(), 8.0f);
    g.setColour (Theme::outline);
    g.drawRoundedRectangle (area.toFloat().reduced (0.5f), 8.0f, 1.0f);

    g.setColour (Theme::dimText);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawText (title.toUpperCase(), area.reduced (12, 8).removeFromTop (14), juce::Justification::centredLeft);
}

void ThunderheadEditor::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop (headerHeight).reduced (16, 12);

    header.removeFromLeft (180);   // title
    loadFolderButton.setBounds (header.removeFromLeft (120));
    header.removeFromLeft (12);
    kitLabel.setBounds (header);

    area.reduce (16, 16);

    // Right column: selected pad, then output
    auto right = area.removeFromRight (3 * Knob::width + 24);
    area.removeFromRight (16);

    padSection = right.removeFromTop (310);
    right.removeFromTop (12);
    outputSection = right;

    auto pad = padSection.reduced (12, 8);
    pad.removeFromTop (18);   // section title
    padTitle.setBounds (pad.removeFromTop (24));
    sampleLabel.setBounds (pad.removeFromTop (20));
    pad.removeFromTop (8);

    auto buttons = pad.removeFromTop (28);
    loadSampleButton.setBounds (buttons.removeFromLeft (buttons.getWidth() / 2 - 4));
    buttons.removeFromLeft (8);
    clearButton.setBounds (buttons);
    pad.removeFromTop (12);

    auto knobs = pad.removeFromTop (Knob::height);
    volumeKnob.setBounds (knobs.removeFromLeft (Knob::width));
    panKnob.setBounds (knobs.removeFromLeft (Knob::width));
    tuneKnob.setBounds (knobs.removeFromLeft (Knob::width));
    pad.removeFromTop (8);
    chokeMenu.setBounds (pad.removeFromTop (44).withSizeKeepingCentre (Knob::width + 40, 44));

    auto output = outputSection.reduced (12, 8);
    output.removeFromTop (18);
    gainKnob.setBounds (output.removeFromTop (Knob::height).withSizeKeepingCentre (Knob::width, Knob::height));

    // 4x4 grid, pad 1 bottom left (as on hardware drum machines)
    constexpr int gap = 8;
    const int padW = (area.getWidth()  - 3 * gap) / 4;
    const int padH = (area.getHeight() - 3 * gap) / 4;

    for (int i = 0; i < Pads::count; ++i)
    {
        const int column = i % 4;
        const int row = 3 - i / 4;
        pads[i]->setBounds (area.getX() + column * (padW + gap), area.getY() + row * (padH + gap), padW, padH);
    }
}

//==============================================================================
void ThunderheadEditor::timerCallback()
{
    for (int pad = 0; pad < Pads::count; ++pad)
    {
        const auto hits = drumProcessor.getHitCount (pad);

        if (hits != shownHitCounts[(size_t) pad])
        {
            shownHitCounts[(size_t) pad] = hits;
            pads[pad]->flash();
        }
        else
        {
            pads[pad]->advanceFlash();
        }
    }
}

void ThunderheadEditor::refreshPads()
{
    const auto& bank = drumProcessor.samples;

    for (int pad = 0; pad < Pads::count; ++pad)
        pads[pad]->setSample (bank.getSampleName (pad), bank.getStatus (pad));

    const int selected = drumProcessor.selectedPad;
    const auto file = bank.getFile (selected);

    switch (bank.getStatus (selected))
    {
        case SampleBank::Status::empty:   sampleLabel.setText ("No sample", juce::dontSendNotification); break;
        case SampleBank::Status::missing: sampleLabel.setText ("Missing: " + file.getFullPathName(), juce::dontSendNotification); break;
        case SampleBank::Status::failed:  sampleLabel.setText ("Can't read: " + file.getFullPathName(), juce::dontSendNotification); break;
        case SampleBank::Status::loading:
        case SampleBank::Status::loaded:
        default:                          sampleLabel.setText (file.getFileName(), juce::dontSendNotification); break;
    }

    sampleLabel.setTooltip (file.getFullPathName());
    clearButton.setEnabled (bank.getStatus (selected) != SampleBank::Status::empty);

    const auto folder = bank.getLastFolder();
    kitLabel.setText (folder != juce::File() ? folder.getFullPathName() : juce::String ("Drop a sample folder onto the pads"),
                      juce::dontSendNotification);
}

void ThunderheadEditor::selectPad (int pad)
{
    drumProcessor.selectedPad = pad;

    for (int i = 0; i < Pads::count; ++i)
        pads[i]->setSelected (i == pad);

    padTitle.setText ("Pad " + juce::String (pad + 1) + "  ("
                          + juce::MidiMessage::getMidiNoteName (Pads::noteForPad (pad), true, true, 3) + ")",
                      juce::dontSendNotification);

    auto& state = drumProcessor.apvts;
    volumeKnob.attachTo (state, padParamID (pad, ParamID::padVolume));
    panKnob.attachTo (state, padParamID (pad, ParamID::padPan));
    tuneKnob.attachTo (state, padParamID (pad, ParamID::padTune));
    chokeMenu.attachTo (state, padParamID (pad, ParamID::padChoke));

    refreshPads();
}

//==============================================================================
void ThunderheadEditor::chooseSampleFile (int pad)
{
    auto& bank = drumProcessor.samples;
    const auto current = bank.getFile (pad);
    const auto start = current.existsAsFile() ? current : bank.getLastFolder();

    fileChooser = std::make_unique<juce::FileChooser> ("Load a sample onto pad " + juce::String (pad + 1),
                                                       start, SampleBank::getFilePatterns());

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safeThis = SafePointer<ThunderheadEditor> (this), pad] (const juce::FileChooser& chooser)
                              {
                                  const auto file = chooser.getResult();

                                  if (safeThis == nullptr || file == juce::File())
                                      return;

                                  safeThis->drumProcessor.samples.setLastFolder (file.getParentDirectory());
                                  safeThis->drumProcessor.samples.loadFile (pad, file);
                                  safeThis->selectPad (pad);
                              });
}

void ThunderheadEditor::chooseFolder()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Choose a folder of drum samples",
                                                       drumProcessor.samples.getLastFolder());

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [safeThis = SafePointer<ThunderheadEditor> (this)] (const juce::FileChooser& chooser)
                              {
                                  const auto folder = chooser.getResult();

                                  if (safeThis != nullptr && folder != juce::File())
                                      safeThis->loadFolder (folder);
                              });
}

void ThunderheadEditor::loadFolder (const juce::File& folder)
{
    if (drumProcessor.samples.loadFolder (folder) == 0)
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::InfoIcon)
                                          .withTitle ("No samples found")
                                          .withMessage ("There are no WAV, AIFF or FLAC files in\n" + folder.getFullPathName())
                                          .withButton ("OK", 0)
                                          .withAssociatedComponent (this),
                                      nullptr);
    }

    refreshPads();
}
