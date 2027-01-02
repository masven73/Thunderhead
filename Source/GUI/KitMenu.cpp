#include "GUI/KitMenu.h"
#include "GUI/DarkLookAndFeel.h"

namespace
{
    constexpr int maxFolderDepth = 4;   // enough for any sensible collection, and stops at looping links

    struct NaturalOrder
    {
        static int compareElements (const juce::File& a, const juce::File& b)
        {
            return a.getFileName().compareNatural (b.getFileName());
        }
    };

    juce::Array<juce::File> findSorted (const juce::File& parent, int type, const juce::String& pattern)
    {
        auto files = parent.findChildFiles (type | juce::File::ignoreHiddenFiles, false, pattern);
        NaturalOrder order;
        files.sort (order);
        return files;
    }

    juce::Array<juce::File> findFolders (const juce::File& parent)  { return findSorted (parent, juce::File::findDirectories, "*"); }
    juce::Array<juce::File> findKits (const juce::File& parent)     { return findSorted (parent, juce::File::findFiles, "*" + juce::String (Kit::fileExtension)); }

    // All kits in the order of the menu: a folder's subfolders come before its own kits
    void addKitsInMenuOrder (juce::Array<juce::File>& kits, const juce::File& parent, int depth)
    {
        if (depth > maxFolderDepth || ! parent.isDirectory())
            return;

        for (const auto& child : findFolders (parent))
            addKitsInMenuOrder (kits, child, depth + 1);

        kits.addArray (findKits (parent));
    }
}

KitMenu::KitMenu (const juce::File& kitsFolder)
    : juce::TextButton ("Kits"), folder (kitsFolder)
{
    setTooltip ("Load or save a kit: the samples and settings of all pads.\n"
                "Lists the kits in " + folder.getFullPathName());
    onClick = [this] { showMenu(); };
}

void KitMenu::setShownName (const juce::String& name)
{
    setButtonText (name.isNotEmpty() ? name : juce::String ("Kits"));
}

void KitMenu::paintButton (juce::Graphics& g, bool isHighlighted, bool isDown)
{
    getLookAndFeel().drawButtonBackground (g, *this, findColour (buttonColourId), isHighlighted, isDown);

    auto textArea = getLocalBounds().withTrimmedLeft (10).withTrimmedRight (DarkLookAndFeel::menuArrowWidth + 4);
    g.setColour (findColour (textColourOffId));
    g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    g.drawFittedText (getButtonText(), textArea, juce::Justification::centredLeft, 1, 0.8f);

    DarkLookAndFeel::drawMenuArrow (g, getWidth(), getHeight(), Theme::accent);
}

void KitMenu::step (int direction)
{
    juce::Array<juce::File> kits;
    addKitsInMenuOrder (kits, folder, 0);

    if (kits.isEmpty())
        return;

    const auto name = getCurrentName();
    int current = name == nameAfterLoad ? kits.indexOf (lastKit) : -1;

    for (int i = 0; i < kits.size() && current < 0; ++i)
        if (kits[i].getFileNameWithoutExtension() == name)
            current = i;

    if (current < 0)
        load (direction > 0 ? kits.getFirst() : kits.getLast());
    else
        load (kits[juce::negativeAwareModulo (current + direction, kits.size())]);
}

void KitMenu::load (const juce::File& kit)
{
    if (onLoad != nullptr)
        onLoad (kit);

    lastKit = kit;
    nameAfterLoad = getCurrentName();
}

juce::String KitMenu::getCurrentName() const
{
    return getCurrentKitName != nullptr ? getCurrentKitName() : juce::String();
}

void KitMenu::showMenu()
{
    juce::PopupMenu menu;
    addKits (menu, folder, 0);

    if (menu.getNumItems() == 0)
        menu.addItem ("(no kits in the kits folder yet)", false, false, nullptr);

    // The menu calls back later, when the button (or the whole editor) may be gone
    SafePointer<KitMenu> safeThis (this);

    menu.addSeparator();
    menu.addItem ("New Kit",        [safeThis] { if (safeThis != nullptr && safeThis->onNew != nullptr) safeThis->onNew(); });
    menu.addItem ("Open Kit...",    [safeThis] { if (safeThis != nullptr) safeThis->chooseFileToOpen(); });
    menu.addItem ("Save Kit As...", [safeThis] { if (safeThis != nullptr) safeThis->chooseFileToSave(); });

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
}

void KitMenu::addKits (juce::PopupMenu& menu, const juce::File& parent, int depth)
{
    if (depth > maxFolderDepth || ! parent.isDirectory())
        return;

    for (const auto& child : findFolders (parent))
    {
        juce::PopupMenu subMenu;
        addKits (subMenu, child, depth + 1);

        if (subMenu.getNumItems() > 0)
            menu.addSubMenu (child.getFileName(), subMenu);
    }

    const auto current = getCurrentName();

    for (const auto& kit : findKits (parent))
    {
        const auto name = kit.getFileNameWithoutExtension();

        menu.addItem (name, true, name == current, [safeThis = SafePointer<KitMenu> (this), kit]
        {
            if (safeThis != nullptr)
                safeThis->load (kit);
        });
    }
}

void KitMenu::chooseFileToOpen()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Open a kit", folder, "*" + juce::String (Kit::fileExtension));

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safeThis = SafePointer<KitMenu> (this)] (const juce::FileChooser& chooser)
                              {
                                  const auto file = chooser.getResult();

                                  if (safeThis != nullptr && file != juce::File())
                                      safeThis->load (file);
                              });
}

void KitMenu::chooseFileToSave()
{
    folder.createDirectory();   // so the chooser can start there

    auto name = getCurrentName();

    if (name.isEmpty())
        name = "My Kit";

    fileChooser = std::make_unique<juce::FileChooser> ("Save the kit", folder.getChildFile (name + Kit::fileExtension),
                                                       "*" + juce::String (Kit::fileExtension));

    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safeThis = SafePointer<KitMenu> (this)] (const juce::FileChooser& chooser)
                              {
                                  const auto file = chooser.getResult();

                                  if (safeThis != nullptr && file != juce::File() && safeThis->onSave != nullptr)
                                      safeThis->onSave (file.hasFileExtension (Kit::fileExtension)
                                                            ? file
                                                            : file.getSiblingFile (file.getFileName() + Kit::fileExtension));
                              });
}
