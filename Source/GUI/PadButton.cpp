#include "GUI/PadButton.h"
#include "GUI/DarkLookAndFeel.h"
#include "Parameters.h"

PadButton::PadButton (int padIndex)
    : pad (padIndex)
{
}

void PadButton::setSample (const juce::String& name, SampleBank::Status newStatus)
{
    if (name != sampleName || newStatus != status)
    {
        sampleName = name;
        status = newStatus;
        repaint();
    }
}

void PadButton::setSelected (bool shouldBeSelected)
{
    if (selected != shouldBeSelected)
    {
        selected = shouldBeSelected;
        repaint();
    }
}

void PadButton::flash()
{
    flashLevel = 1.0f;
    repaint();
}

void PadButton::advanceFlash()
{
    if (flashLevel > 0.0f)
    {
        flashLevel = juce::jmax (0.0f, flashLevel - 0.12f);
        repaint();
    }
}

//==============================================================================
void PadButton::paint (juce::Graphics& g)
{
    using namespace juce;

    const auto bounds = getLocalBounds().toFloat().reduced (1.0f);
    const bool hasSample = status == SampleBank::Status::loaded || status == SampleBank::Status::loading;

    // Body: lighter when it has a sample, glowing amber while it sounds
    auto body = hasSample ? Theme::panel.brighter (0.15f) : Theme::panel;
    body = body.interpolatedWith (Theme::accent, 0.55f * flashLevel + (pressed ? 0.15f : 0.0f));
    g.setColour (body);
    g.fillRoundedRectangle (bounds, 8.0f);

    g.setColour (dragOver ? Theme::text : (selected ? Theme::accent : Theme::outline));
    g.drawRoundedRectangle (bounds.reduced (0.5f), 8.0f, selected || dragOver ? 2.0f : 1.0f);

    auto area = getLocalBounds().reduced (10, 8);
    auto top = area.removeFromTop (16);

    // Pad number and note
    g.setFont (FontOptions (14.0f, Font::bold));
    g.setColour (selected ? Theme::accent : Theme::text);
    g.drawText (String (pad + 1), top, Justification::centredLeft);

    g.setFont (FontOptions (12.0f));
    g.setColour (Theme::dimText);
    g.drawText (MidiMessage::getMidiNoteName (Pads::noteForPad (pad), true, true, 3), top, Justification::centredRight);

    // Sample name, or what's wrong
    String text;
    Colour colour = Theme::text;

    switch (status)
    {
        case SampleBank::Status::empty:   text = "Drop a sample";            colour = Theme::dimText;      break;
        case SampleBank::Status::loading: text = "Loading...";               colour = Theme::dimText;      break;
        case SampleBank::Status::loaded:  text = sampleName;                                               break;
        case SampleBank::Status::missing: text = "Missing:\n" + sampleName;  colour = Colour (0xffe0605a); break;
        case SampleBank::Status::failed:  text = "Can't read:\n" + sampleName; colour = Colour (0xffe0605a); break;
    }

    g.setColour (colour);
    g.setFont (FontOptions (13.0f));
    g.drawFittedText (text, area, Justification::centred, 3, 0.8f);
}

void PadButton::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        showMenu();
        return;
    }

    pressed = true;
    repaint();

    if (onPress != nullptr)
        onPress();
}

void PadButton::mouseUp (const juce::MouseEvent&)
{
    if (! pressed)
        return;

    pressed = false;
    repaint();

    if (onRelease != nullptr)
        onRelease();
}

void PadButton::showMenu()
{
    // The menu calls back later, when the pad (or the whole editor) may be gone
    SafePointer<PadButton> safeThis (this);

    juce::PopupMenu menu;
    menu.addSectionHeader ("Pad " + juce::String (pad + 1));
    menu.addItem ("Load Sample...", [safeThis]
    {
        if (safeThis != nullptr && safeThis->onLoadRequest != nullptr)
            safeThis->onLoadRequest();
    });
    menu.addItem ("Clear", status != SampleBank::Status::empty, false, [safeThis]
    {
        if (safeThis != nullptr && safeThis->onClear != nullptr)
            safeThis->onClear();
    });

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
}

//==============================================================================
bool PadButton::isInterestedInFileDrag (const juce::StringArray& files)
{
    if (files.size() != 1)
        return false;

    const juce::File file (files[0]);
    return file.isDirectory() || SampleBank::isAudioFile (file);
}

void PadButton::filesDropped (const juce::StringArray& files, int, int)
{
    setDragOver (false);
    const juce::File file (files[0]);

    if (file.isDirectory())
    {
        if (onFolderDropped != nullptr)
            onFolderDropped (file);
    }
    else if (onFileDropped != nullptr)
    {
        onFileDropped (file);
    }
}

void PadButton::setDragOver (bool isOver)
{
    dragOver = isOver;
    repaint();
}
