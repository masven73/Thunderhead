#include "GUI/PadButton.h"
#include "GUI/DarkLookAndFeel.h"
#include "Parameters.h"

PadButton::PadButton (int padIndex)
    : pad (padIndex)
{
}

void PadButton::setSounds (const std::vector<Sound>& soundsToShow, const Sound& editedSound, int editedBank)
{
    edited = editedSound;
    bank = editedBank;

    if (sounds != soundsToShow)
    {
        sounds = soundsToShow;
        repaint();
    }
}

void PadButton::setNote (int midiNote)
{
    if (note != midiNote)
    {
        note = midiNote;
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
    const bool hasSample = std::any_of (sounds.begin(), sounds.end(), [] (const Sound& s)
    {
        return s.status == SampleBank::Status::loaded || s.status == SampleBank::Status::loading;
    });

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
    g.drawText (Pads::noteText (note), top, Justification::centredRight);

    // Sample names, or what's wrong. Of two sounds, only the ones that have a sample.
    std::vector<Sound> shown;
    std::copy_if (sounds.begin(), sounds.end(), std::back_inserter (shown),
                  [] (const Sound& sound) { return sound.status != SampleBank::Status::empty; });

    g.setFont (FontOptions (13.0f));

    if (shown.empty())
    {
        g.setColour (Theme::dimText);
        g.drawFittedText ("Drop a sample", area, Justification::centred, 3, 0.8f);
        return;
    }

    const int height = area.getHeight() / (int) shown.size();
    const int maxLines = shown.size() > 1 ? 1 : 3;

    for (const auto& sound : shown)
    {
        String text;
        Colour colour = Theme::text;
        const Colour errorColour (0xffe0605a);
        const String separator (maxLines > 1 ? "\n" : " ");

        switch (sound.status)
        {
            case SampleBank::Status::empty:   break;
            case SampleBank::Status::loading: text = "Loading...";                            colour = Theme::dimText; break;
            case SampleBank::Status::loaded:  text = sound.name;                                                       break;
            case SampleBank::Status::missing: text = "Missing:" + separator + sound.name;     colour = errorColour;    break;
            case SampleBank::Status::failed:  text = "Can't read:" + separator + sound.name;  colour = errorColour;    break;
        }

        g.setColour (colour);
        g.drawFittedText (text, area.removeFromTop (height), Justification::centred, maxLines, 0.8f);
    }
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
    menu.addSectionHeader ("Pad " + juce::String (pad + 1) + ", sound " + Sounds::bankName (bank));
    menu.addItem ("Load Sample...", [safeThis]
    {
        if (safeThis != nullptr && safeThis->onLoadRequest != nullptr)
            safeThis->onLoadRequest();
    });
    menu.addItem ("Clear", edited.status != SampleBank::Status::empty, false, [safeThis]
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
