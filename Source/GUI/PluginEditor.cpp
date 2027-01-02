#include "GUI/PluginEditor.h"
#include "GUI/AppIcon.h"

namespace
{
    constexpr float clickVelocity = 100.0f / 127.0f;   // pads clicked with the mouse

    constexpr int cancel = 0, emptyPads = 1;   // answers to the New Kit question

    // Everything is laid out at this size, then scaled to the window
    constexpr int designWidth = 820, designHeight = 524;

    // How far the window can be scaled, and where its scale is kept (in the plugin's state, so a DAW project
    // reopens it at the same size; kits don't carry it)
    constexpr double minScale = 0.7, maxScale = 2.0;
    const juce::Identifier scaleProperty ("editorScale");
}

ThunderheadEditor::ThunderheadEditor (ThunderheadProcessor& p)
    : AudioProcessorEditor (&p), drumProcessor (p)
{
    appIcon = juce::ImageCache::getFromMemory (AppIcon::png, (int) sizeof (AppIcon::png));

    canvas.onPaint = [this] (juce::Graphics& g) { paintCanvas (g); };
    addAndMakeVisible (canvas);

    // Header
    kitMenu.getCurrentKitName = [this] { return drumProcessor.samples.getKitName(); };
    kitMenu.onLoad = [this] (const juce::File& file) { loadKit (file); };
    kitMenu.onSave = [this] (const juce::File& file) { saveKit (file); };
    kitMenu.onNew  = [this] { newKit(); };
    canvas.addAndMakeVisible (kitMenu);

    previousKitButton.setTooltip ("Previous kit");
    previousKitButton.onClick = [this] { kitMenu.step (-1); };
    canvas.addAndMakeVisible (previousKitButton);

    nextKitButton.setTooltip ("Next kit");
    nextKitButton.onClick = [this] { kitMenu.step (1); };
    canvas.addAndMakeVisible (nextKitButton);

    loadFolderButton.setTooltip ("Puts the WAV, AIFF and FLAC files of a folder on the pads, in name order.\n"
                                 "You can also drop a folder onto any pad.");
    loadFolderButton.onClick = [this] { chooseFolder(); };
    canvas.addAndMakeVisible (loadFolderButton);

    padBankSwitch.setTooltip ("Which sounds the pads play: their A sounds, their B sounds, or both at once");
    padBankSwitch.onSelect = [this] (int mode) { padBankAttachment->setValueAsCompleteGesture ((float) mode); };
    canvas.addAndMakeVisible (padBankSwitch);

    // Pads
    for (int pad = 0; pad < Pads::count; ++pad)
    {
        auto* button = pads.add (new PadButton (pad));

        button->onPress = [this, pad]
        {
            selectPad (pad);
            pressedNote = getPadNote (pad);
            drumProcessor.keyboardState.noteOn (10, pressedNote, clickVelocity);
        };
        button->onRelease      = [this] { drumProcessor.keyboardState.noteOff (10, pressedNote, 0.0f); };
        button->onLoadRequest  = [this, pad] { chooseSampleFile (pad); };
        button->onClear        = [this, pad] { drumProcessor.samples.clearSound (getEditedSound (pad)); };
        button->onFileDropped  = [this, pad] (const juce::File& file)
        {
            selectPad (pad);
            drumProcessor.samples.loadFile (getEditedSound (pad), file);
        };
        button->onFolderDropped = [this] (const juce::File& folder) { loadFolder (folder); };

        canvas.addAndMakeVisible (button);
        shownHitCounts[(size_t) pad] = drumProcessor.getHitCount (pad);   // don't flash old hits on opening
    }

    // Selected pad
    padTitle.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    padTitle.setColour (juce::Label::textColourId, Theme::text);
    canvas.addAndMakeVisible (padTitle);

    editedBankSwitch.setTooltip ("Which of the pad's two sounds the controls below are for");
    editedBankSwitch.onSelect = [this] (int bank)
    {
        drumProcessor.selectedBank = bank;
        selectPad (drumProcessor.selectedPad);
    };
    canvas.addChildComponent (editedBankSwitch);

    sampleLabel.setColour (juce::Label::textColourId, Theme::dimText);
    sampleLabel.setMinimumHorizontalScale (0.7f);
    canvas.addAndMakeVisible (sampleLabel);

    loadSampleButton.setTooltip ("Load a WAV, AIFF or FLAC file onto this pad (or drop one onto the pad)");
    loadSampleButton.onClick = [this] { chooseSampleFile (drumProcessor.selectedPad); };
    canvas.addAndMakeVisible (loadSampleButton);

    clearButton.onClick = [this] { drumProcessor.samples.clearSound (getEditedSound (drumProcessor.selectedPad)); };
    canvas.addAndMakeVisible (clearButton);

    volumeKnob.setTooltip ("Level of this pad. Set when the pad is hit.");
    panKnob.setTooltip ("Left/right position of this pad");
    tuneKnob.setTooltip ("Pitch in semitones. Higher also plays the sample faster (shorter), lower slower.");
    chokeMenu.setTooltip ("Hitting a pad silences the pads in the same group, e.g. a closed hi-hat stops the open one");

    if (drumProcessor.wrapperType == juce::AudioProcessor::wrapperType_Standalone)
    {
        outputMenu.setTooltip ("Separate outputs work in a DAW. The standalone app plays everything on its one output.");
        outputMenu.setEnabled (false);
    }
    else
    {
        outputMenu.setTooltip ("The output this pad plays on, a mixer channel of its own in your DAW.\n"
                               "Switch the output on in the DAW first: until then the pad plays on Main.");
    }

    for (auto* c : std::initializer_list<juce::Component*> { &volumeKnob, &panKnob, &tuneKnob, &chokeMenu, &outputMenu })
        canvas.addAndMakeVisible (c);

    // Output
    gainKnob.attachTo (drumProcessor.apvts, ParamID::gain);
    gainKnob.setTooltip ("Output level of the whole drum machine");
    canvas.addAndMakeVisible (gainKnob);

    drumProcessor.samples.addChangeListener (this);

    // Calls back whenever Pad Bank changes, also from a kit or the host: shows the other sounds and their settings
    padBankAttachment = std::make_unique<juce::ParameterAttachment> (*drumProcessor.apvts.getParameter (ParamID::padBank),
                                                                     [this] (float) { selectPad (drumProcessor.selectedPad); });
    selectPad (drumProcessor.selectedPad);

    // Set after all children are added, so the knobs' text boxes also get the theme colours
    setLookAndFeel (&lookAndFeel);

    canvas.setBounds (0, 0, designWidth, designHeight);
    layOutCanvas();

    // Scalable window: drag the corner; the proportions stay. Starts at the size it last had.
    // (Read first: setting the limits resizes the still empty window to the smallest size.)
    const double scale = juce::jlimit (minScale, maxScale, (double) drumProcessor.apvts.state.getProperty (scaleProperty, 1.0));
    setResizable (true, true);
    setResizeLimits (juce::roundToInt (designWidth * minScale), juce::roundToInt (designHeight * minScale),
                     juce::roundToInt (designWidth * maxScale), juce::roundToInt (designHeight * maxScale));
    getConstrainer()->setFixedAspectRatio ((double) designWidth / (double) designHeight);

    setSize (juce::roundToInt (designWidth * scale), juce::roundToInt (designHeight * scale));
    sizeRestored = true;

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
    g.fillAll (Theme::background);   // the canvas covers it all (this only shows while resizing)
}

void ThunderheadEditor::paintCanvas (juce::Graphics& g)
{
    g.fillAll (Theme::background);

    auto header = canvas.getLocalBounds().removeFromTop (headerHeight);
    g.setColour (Theme::header);
    g.fillRect (header);
    g.setColour (Theme::outline);
    g.drawHorizontalLine (headerHeight - 1, 0.0f, (float) designWidth);

    // The app icon, then the name
    constexpr int iconSize = 28;
    auto titleArea = header.withTrimmedLeft (16);
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (appIcon, titleArea.removeFromLeft (iconSize).withSizeKeepingCentre (iconSize, iconSize).toFloat(),
                 juce::RectanglePlacement::centred);
    titleArea.removeFromLeft (10);

    g.setColour (Theme::accent);
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText ("THUNDERHEAD", titleArea.withTrimmedBottom (12), juce::Justification::centredLeft);

    g.setColour (Theme::dimText);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("v" JucePlugin_VersionString, titleArea.withTrimmedTop (31).withHeight (13), juce::Justification::centredLeft);

    drawSection (g, padSection, "Pad");
    drawSection (g, outputSection, "Output");
}

void ThunderheadEditor::parentHierarchyChanged()
{
    if (drumProcessor.wrapperType == juce::AudioProcessor::wrapperType_Standalone)
        if (auto* window = findParentComponentOfClass<juce::DocumentWindow>())
            window->setIcon (appIcon);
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

// The window was resized: scale the canvas to fit, and remember the scale
void ThunderheadEditor::resized()
{
    const float scale = (float) getWidth() / (float) designWidth;
    canvas.setTransform (juce::AffineTransform::scale (scale));

    if (sizeRestored)
        drumProcessor.apvts.state.setProperty (scaleProperty, scale, nullptr);
}

// Lays out everything at the design size (once: scaling the window only changes the canvas's transform)
void ThunderheadEditor::layOutCanvas()
{
    auto area = canvas.getLocalBounds();
    auto header = area.removeFromTop (headerHeight).reduced (16, 12);

    header.removeFromLeft (212);   // icon and title
    padBankSwitch.setBounds (header.removeFromRight (132));
    header.removeFromRight (12);
    previousKitButton.setBounds (header.removeFromLeft (28));
    header.removeFromLeft (6);
    loadFolderButton.setBounds (header.removeFromRight (110));
    header.removeFromRight (14);
    nextKitButton.setBounds (header.removeFromRight (28));
    header.removeFromRight (6);
    kitMenu.setBounds (header);   // the rest: kit names can be long

    area.reduce (16, 16);

    // Right column: selected pad, then output
    auto right = area.removeFromRight (3 * Knob::width + 24);
    area.removeFromRight (16);

    padSection = right.removeFromTop (310);
    right.removeFromTop (12);
    outputSection = right;

    auto pad = padSection.reduced (12, 8);
    pad.removeFromTop (18);   // section title
    auto titleRow = pad.removeFromTop (24);
    editedBankSwitch.setBounds (titleRow.removeFromRight (72));
    padTitle.setBounds (titleRow);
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

    auto menus = pad.removeFromTop (44);
    chokeMenu.setBounds (menus.removeFromLeft (menus.getWidth() / 2 - 4));
    menus.removeFromLeft (8);
    outputMenu.setBounds (menus);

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

    const int mode = getPadBankMode();

    auto getSound = [&bank] (int sound) { return PadButton::Sound { bank.getSampleName (sound), bank.getStatus (sound) }; };

    for (int pad = 0; pad < Pads::count; ++pad)
    {
        std::vector<PadButton::Sound> sounds;

        for (int b = 0; b < Sounds::numBanks; ++b)
            if (PadBank::plays (mode, b))
                sounds.push_back (getSound (Sounds::indexOf (pad, b)));

        pads[pad]->setNote (getPadNote (pad));
        pads[pad]->setSounds (sounds, getSound (getEditedSound (pad)), getEditedBank());
    }

    const int selected = getEditedSound (drumProcessor.selectedPad);

    padTitle.setText ("Pad " + juce::String (drumProcessor.selectedPad + 1) + "  (" + Pads::noteText (bank.getNote (selected)) + ")",
                      juce::dontSendNotification);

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

    // Without a kit: the folder that the samples came from
    const auto kitName = bank.getKitName();
    kitMenu.setShownName (kitName.isNotEmpty() ? kitName : bank.getLastFolder().getFileName());
}

void ThunderheadEditor::selectPad (int pad)
{
    drumProcessor.selectedPad = pad;

    for (int i = 0; i < Pads::count; ++i)
        pads[i]->setSelected (i == pad);

    const int mode = getPadBankMode();
    padBankSwitch.setSelected (mode);
    editedBankSwitch.setVisible (mode == PadBank::both);
    editedBankSwitch.setSelected (getEditedBank());

    auto& state = drumProcessor.apvts;
    const int sound = getEditedSound (pad);
    volumeKnob.attachTo (state, soundParamID (sound, ParamID::padVolume));
    panKnob.attachTo (state, soundParamID (sound, ParamID::padPan));
    tuneKnob.attachTo (state, soundParamID (sound, ParamID::padTune));
    chokeMenu.attachTo (state, soundParamID (sound, ParamID::padChoke));
    outputMenu.attachTo (state, soundParamID (sound, ParamID::padOutput));

    refreshPads();
}

int ThunderheadEditor::getPadBankMode() const
{
    // From the parameter itself: the value behind getRawParameter() is still the old one when padBankAttachment calls back
    const auto* param = drumProcessor.apvts.getParameter (ParamID::padBank);
    return juce::roundToInt (param->convertFrom0to1 (param->getValue()));
}

int ThunderheadEditor::getPadNote (int pad) const
{
    return drumProcessor.samples.getNote (Sounds::indexOf (pad, Sounds::bankA));
}

int ThunderheadEditor::getEditedBank() const
{
    switch (getPadBankMode())
    {
        case PadBank::a:  return Sounds::bankA;
        case PadBank::b:  return Sounds::bankB;
        default:          return drumProcessor.selectedBank;
    }
}

//==============================================================================
void ThunderheadEditor::chooseSampleFile (int pad)
{
    const int sound = getEditedSound (pad);
    auto& bank = drumProcessor.samples;
    const auto current = bank.getFile (sound);
    const auto start = current.existsAsFile() ? current : bank.getLastFolder();

    fileChooser = std::make_unique<juce::FileChooser> ("Load a sample onto pad " + juce::String (pad + 1),
                                                       start, SampleBank::getFilePatterns());

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safeThis = SafePointer<ThunderheadEditor> (this), pad, sound] (const juce::FileChooser& chooser)
                              {
                                  const auto file = chooser.getResult();

                                  if (safeThis == nullptr || file == juce::File())
                                      return;

                                  safeThis->drumProcessor.samples.setLastFolder (file.getParentDirectory());
                                  safeThis->drumProcessor.samples.loadFile (sound, file);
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
    if (drumProcessor.samples.loadFolder (folder, getEditedBank()) == 0)
        showMessage ("No samples found", "There are no WAV, AIFF or FLAC files in\n" + folder.getFullPathName());

    refreshPads();
}

void ThunderheadEditor::loadKit (const juce::File& file)
{
    if (const auto kit = Kit::load (file))
        kit->apply (drumProcessor.apvts, drumProcessor.samples);
    else
        showMessage ("Can't open the kit", "This isn't a Thunderhead kit file:\n" + file.getFullPathName());

    refreshPads();
}

void ThunderheadEditor::saveKit (const juce::File& file)
{
    if (Kit::capture (drumProcessor.apvts, drumProcessor.samples).save (file))
        drumProcessor.samples.setKitName (file.getFileNameWithoutExtension());
    else
        showMessage ("Can't save the kit", "Couldn't write to\n" + file.getFullPathName());
}

void ThunderheadEditor::newKit()
{
    bool anySamples = false;

    for (int sound = 0; sound < Sounds::count; ++sound)
        anySamples = anySamples || drumProcessor.samples.getStatus (sound) != SampleBank::Status::empty;

    if (! anySamples)
    {
        clearForNewKit();
        return;
    }

    newKitQuestion = juce::AlertWindow::showScopedAsync (juce::MessageBoxOptions()
                                                             .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                                             .withTitle ("New Kit")
                                                             .withMessage ("Empty all pads, A and B, and reset their settings?\n"
                                                                           "Changes you haven't saved as a kit are lost. "
                                                                           "Kit files and samples on disk aren't touched.")
                                                             .withButton ("Empty Pads", emptyPads)
                                                             .withButton ("Cancel", cancel)
                                                             .withAssociatedComponent (this),
                                                         [this] (int result)
                                                         {
                                                             if (result == emptyPads)
                                                                 clearForNewKit();
                                                         });
}

void ThunderheadEditor::clearForNewKit()
{
    Kit emptyKit;   // no samples, default settings and notes, Pad Bank A
    emptyKit.name = "New Kit";
    emptyKit.apply (drumProcessor.apvts, drumProcessor.samples);
    refreshPads();
}

void ThunderheadEditor::showMessage (const juce::String& title, const juce::String& message)
{
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::InfoIcon)
                                      .withTitle (title)
                                      .withMessage (message)
                                      .withButton ("OK", 0)
                                      .withAssociatedComponent (this),
                                  nullptr);
}
