// Kit files: saving and loading, paths, bad files, putting a kit on the pads, and stepping through the kits.
//
// To check real kits too, set the environment variable THUNDERHEAD_KITS to their folder:
// every kit in it must load with all its samples, no two sounds may share a note unless they're on the same pad,
// and the note of every sound that has a sample must play it.

#include "TestHelpers.h"
#include "GUI/ButtonRow.h"
#include "GUI/KitMenu.h"
#include "Samples/Kit.h"

namespace juce::detail
{
    bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages);   // in juce_events, without a public header
}

using namespace TestHelpers;
using Status = SampleBank::Status;

class KitTests : public juce::UnitTest
{
public:
    KitTests() : juce::UnitTest ("Kit files", "Kits") {}

    void runTest() override
    {
        TempFolder temp;
        writeWav (temp["Kick.wav"], makeTone (500));
        writeWav (temp["Room.wav"], makeTone (900));
        const int a3 = Sounds::indexOf (2, Sounds::bankA);
        const int b3 = Sounds::indexOf (2, Sounds::bankB);

        beginTest ("A saved kit brings back samples, settings and Pad Bank, and replaces what was there");
        {
            ThunderheadProcessor original;
            original.samples.loadFileNow (a3, temp["Kick.wav"]);
            original.samples.loadFileNow (b3, temp["Room.wav"]);
            setValue (original, soundParamID (b3, ParamID::padVolume), -6.0f);
            setValue (original, soundParamID (b3, ParamID::padPan), 0.25f);
            setValue (original, soundParamID (b3, ParamID::padTune), 0.1f);
            setValue (original, soundParamID (a3, ParamID::padChoke), 3.0f);
            setValue (original, ParamID::padBank, (float) PadBank::both);
            auto notes = SampleBank::getDefaultNotes();
            notes[(size_t) b3] = 70;
            original.samples.setNotes (notes);
            expect (Kit::capture (original.apvts, original.samples).save (temp["My Kit.thkit"]));

            ThunderheadProcessor other;
            other.samples.loadFileNow (9, temp["Kick.wav"]);
            setPadValue (other, 9, ParamID::padTune, 5.0f);
            setValue (other, ParamID::gain, -3.0f);

            const auto kit = Kit::load (temp["My Kit.thkit"]);
            expect (kit.has_value());
            kit->apply (other.apvts, other.samples);
            expect (other.samples.waitUntilLoaded (5000));

            expect (other.samples.getFile (a3) == temp["Kick.wav"]);
            expect (other.samples.getFile (b3) == temp["Room.wav"]);
            expect (other.samples.getStatus (b3) == Status::loaded);
            expect (other.samples.getStatus (9) == Status::empty);
            expectEquals (other.samples.getNote (a3), 38);
            expectEquals (other.samples.getNote (b3), 70);
            expectEquals (other.samples.getKitName(), juce::String ("My Kit"));

            for (auto* p : original.getParameters())
            {
                auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (p);

                if (withId->paramID != ParamID::gain)
                    expectWithinAbsoluteError (other.apvts.getParameter (withId->paramID)->getValue(), p->getValue(), 1.0e-5f,
                                               withId->paramID);
            }

            expectWithinAbsoluteError (getValue (other, ParamID::gain), -3.0f, 1.0e-4f);   // not part of a kit
        }

        beginTest ("Samples in the kit's folder move along with it; others keep their full path");
        {
            TempFolder elsewhere;
            writeWav (elsewhere["Far.wav"], makeTone (500));
            const auto folder = temp["Movable"];
            folder.getChildFile ("Samples").createDirectory();
            writeWav (folder.getChildFile ("Samples/Near.wav"), makeTone (500));

            Kit kit;
            kit.sounds[0].file = folder.getChildFile ("Samples/Near.wav");
            kit.sounds[1].file = elsewhere["Far.wav"];
            expect (kit.save (folder.getChildFile ("Kit.thkit")));
            expect (folder.moveFileTo (temp["Moved"]));

            const auto loaded = Kit::load (temp["Moved"].getChildFile ("Kit.thkit"));
            expect (loaded.has_value());
            expect (loaded->sounds[0].file == temp["Moved"].getChildFile ("Samples/Near.wav"));
            expect (loaded->sounds[0].file.existsAsFile());
            expect (loaded->sounds[1].file == elsewhere["Far.wav"]);
        }

        beginTest ("A missing sample keeps its path when the kit is saved again");
        {
            Kit kit;
            kit.sounds[5].file = temp["Gone.wav"];
            expect (kit.save (temp["Missing.thkit"]));

            ThunderheadProcessor processor;
            Kit::load (temp["Missing.thkit"])->apply (processor.apvts, processor.samples);
            expect (processor.samples.waitUntilLoaded (5000));
            expect (processor.samples.getStatus (5) == Status::missing);
            expect (Kit::capture (processor.apvts, processor.samples).sounds[5].file == temp["Gone.wav"]);
        }

        beginTest ("Files that aren't kits are refused; bad values are limited");
        {
            temp["Text.thkit"].replaceWithText ("not a kit");
            temp["Other.thkit"].replaceWithText ("<SOMETHING/>");
            expect (! Kit::load (temp["Text.thkit"]).has_value());
            expect (! Kit::load (temp["Other.thkit"]).has_value());
            expect (! Kit::load (temp["Nowhere.thkit"]).has_value());

            temp["Odd.thkit"].replaceWithText ("<THUNDERHEADKIT bank=\"Z\"><SOUND pad=\"99\" path=\"x.wav\"/><SOUND pad=\"0\"/>"
                                               "<SOUND pad=\"1\" note=\"500\" volume=\"900\" tune=\"nan\" choke=\"77\"/></THUNDERHEADKIT>");
            const auto kit = Kit::load (temp["Odd.thkit"]);
            expect (kit.has_value());

            ThunderheadProcessor processor;
            kit->apply (processor.apvts, processor.samples);
            expectEquals (processor.samples.getNote (0), 36);
            expectWithinAbsoluteError (getValue (processor, padParamID (0, ParamID::padVolume)), PadVolume::maxDb, 1.0e-4f);
            expectWithinAbsoluteError (getValue (processor, padParamID (0, ParamID::padTune)), 0.0f, 1.0e-4f);
            expectWithinAbsoluteError (getValue (processor, padParamID (0, ParamID::padChoke)), (float) (ChokeGroup::count - 1), 1.0e-4f);
            expectWithinAbsoluteError (getValue (processor, ParamID::padBank), (float) PadBank::a, 1.0e-4f);
        }

        beginTest ("Next and previous kit follow the menu: subfolders first, natural order, around at the ends");
        {
            TempFolder kits;
            const Kit kit;

            for (auto* path : { "2 Two", "10 Ten", "Sub/Same", "Zub/Same" })
                expect (kit.save (kits[juce::String (path) + Kit::fileExtension]));

            kits["1 Broken.thkit"].replaceWithText ("not a kit");   // can't load, but mustn't stop the stepping
            kits["Notes.txt"].replaceWithText ("not in the list");

            juce::String currentName, visited;
            KitMenu menu (kits.folder);
            menu.getCurrentKitName = [&] { return currentName; };
            menu.onLoad = [&] (const juce::File& file)
            {
                visited << file.getParentDirectory().getFileName().substring (0, 3) << ":" << file.getFileNameWithoutExtension() << " ";

                if (Kit::load (file).has_value())
                    currentName = file.getFileNameWithoutExtension();
            };

            const auto top = kits.folder.getFileName().substring (0, 3);
            const auto all = "Sub:Same Zub:Same " + top + ":1 Broken " + top + ":2 Two " + top + ":10 Ten ";

            for (int i = 0; i < 6; ++i)
                menu.step (1);

            expectEquals (visited, all + "Sub:Same ");

            visited.clear();
            menu.step (-1);
            expectEquals (visited, top + ":10 Ten ");

            // A kit that came with the project: goes on from its name
            visited.clear();
            currentName = "2 Two";
            menu.step (1);
            expectEquals (visited, top + ":10 Ten ");

            // No kit, or one that isn't in the list
            visited.clear();
            currentName = "Elsewhere";
            menu.step (-1);
            currentName.clear();
            menu.step (1);
            expectEquals (visited, top + ":10 Ten Sub:Same ");

            TempFolder none;
            KitMenu empty (none.folder);
            empty.step (1);   // nothing to load, and no crash
        }

        const auto realKits = juce::SystemStats::getEnvironmentVariable ("THUNDERHEAD_KITS", {});

        if (realKits.isNotEmpty())
            checkRealKits (juce::File (realKits));

        testOutputsStay();
        testNewKit();
        testShownName();
        testPadBankSwitch();
    }

private:
    void checkRealKits (const juce::File& folder)
    {
        beginTest ("The kits in " + folder.getFullPathName());

        const auto files = folder.findChildFiles (juce::File::findFiles, true, "*" + juce::String (Kit::fileExtension));
        expect (! files.isEmpty(), "no kits there");

        ThunderheadProcessor processor;
        prepare (processor);

        for (const auto& file : files)
        {
            const auto kit = Kit::load (file);
            expect (kit.has_value(), file.getFileName());

            if (! kit.has_value())
                continue;

            kit->apply (processor.apvts, processor.samples);
            expect (processor.samples.waitUntilLoaded (30000), file.getFileName());

            const auto& bank = processor.samples;

            for (int i = 0; i < Sounds::count; ++i)
            {
                const auto status = bank.getStatus (i);
                expect (status == Status::loaded || status == Status::empty, file.getFileName() + " sound " + juce::String (i));

                for (int j = 0; j < i; ++j)
                    expect (bank.getNote (i) != bank.getNote (j) || Sounds::padOf (i) == Sounds::padOf (j),
                            file.getFileName() + " note " + juce::String (bank.getNote (i)) + " twice");
            }

            for (int mode = 0; mode < PadBank::count; ++mode)
            {
                setValue (processor, ParamID::padBank, (float) mode);

                for (int sound = 0; sound < Sounds::count; ++sound)
                {
                    const int a = Sounds::indexOf (Sounds::padOf (sound), Sounds::bankA);
                    const int b = Sounds::indexOf (Sounds::padOf (sound), Sounds::bankB);
                    const int note = bank.getNote (sound);
                    const bool isPadNote = note == bank.getNote (a);
                    const bool playsA = isPadNote && mode != PadBank::b;
                    const bool playsB = ! isPadNote || mode != PadBank::a;
                    const int expectedVoices = (playsA && bank.getStatus (a) == Status::loaded ? 1 : 0)
                                             + (playsB && bank.getStatus (b) == Status::loaded ? 1 : 0);

                    processor.prepareToPlay (testRate, 512);   // stops the previous hit
                    const auto out = render (processor, 512, { { 0, juce::MidiMessage::noteOn (10, note, (juce::uint8) 127) } });
                    expectEquals (processor.getNumActiveVoices(), expectedVoices, file.getFileName());

                    if (expectedVoices > 0)
                        expectGreaterThan (peak (render (processor, 24000), 0) + peak (out, 0), 0.001f,
                                           file.getFileName() + " note " + juce::String (note));
                }
            }
        }

        logMessage (juce::String (files.size()) + " kits checked");
    }

    //==============================================================================
    // Clicks the buttons as a user does: the switch and the pads must follow at once
    void testPadBankSwitch()
    {
        beginTest ("The Pad Bank switch shows the button that was clicked, and the pads' sounds for it");

        TempFolder temp;
        writeWav (temp["Kick.wav"], makeTone (500));
        ThunderheadProcessor processor;
        processor.samples.loadFileNow (Sounds::indexOf (0, Sounds::bankB), temp["Kick.wav"]);
        const std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
        ButtonRow* padBankSwitch = nullptr;
        juce::Label* sampleLabel = nullptr;

        for (auto* row : findComponents<ButtonRow> (*editor))
            if (row->getNumChildComponents() == PadBank::count)
                padBankSwitch = row;

        for (auto* label : findComponents<juce::Label> (*editor))
            if (label->getText() == "No sample")
                sampleLabel = label;

        expect (padBankSwitch != nullptr && sampleLabel != nullptr);

        if (padBankSwitch == nullptr || sampleLabel == nullptr)
            return;

        auto getButton = [&] (int i) { return dynamic_cast<juce::TextButton*> (padBankSwitch->getChildComponent (i)); };

        auto expectShown = [&] (int mode)
        {
            for (int i = 0; i < PadBank::count; ++i)
                expect (getButton (i)->getToggleState() == (i == mode),
                        PadBank::names[i] + " wrong after choosing " + PadBank::names[mode]);

            // The selected pad edits its A sound first in A+B
            expectEquals (sampleLabel->getText(), juce::String (mode == PadBank::b ? "Kick.wav" : "No sample"));
        };

        expectShown (PadBank::a);

        for (int mode : { PadBank::b, PadBank::both, PadBank::a, PadBank::both, PadBank::b, PadBank::a })
        {
            getButton (mode)->onClick();
            expectEquals (juce::roundToInt (getRawParameter (processor.apvts, ParamID::padBank)->load()), mode);
            expectShown (mode);
        }

        setValue (processor, ParamID::padBank, (float) PadBank::b);   // from the host
        expectShown (PadBank::b);
    }

    //==============================================================================
    static juce::AlertWindow* getQuestion()
    {
        return dynamic_cast<juce::AlertWindow*> (juce::ModalComponentManager::getInstance()->getModalComponent (0));
    }

    // Message boxes and button clicks go through the message queue, which doesn't run by itself here
    static bool runMessagesUntil (const std::function<bool()>& isDone)
    {
        const auto timeout = juce::Time::getMillisecondCounter() + 5000;

        while (! isDone())
        {
            if (juce::Time::getMillisecondCounter() > timeout)
                return false;

            if (! juce::detail::dispatchNextMessageOnSystemQueue (true))
                juce::Thread::sleep (1);
        }

        return true;
    }

    static bool pressInQuestion (const juce::String& buttonText)
    {
        if (! runMessagesUntil ([] { return getQuestion() != nullptr; }))
            return false;

        for (auto* button : findComponents<juce::TextButton> (*getQuestion()))
        {
            if (button->getButtonText() == buttonText)
            {
                button->triggerClick();

                if (! runMessagesUntil ([] { return getQuestion() == nullptr; }))
                    return false;

                // The answer arrives in a message after the question has closed
                return runMessagesUntil ([] { return ! juce::detail::dispatchNextMessageOnSystemQueue (true); });
            }
        }

        return false;
    }

    void testNewKit()
    {
        beginTest ("New Kit empties all pads and resets their settings, and asks first when there are samples");

        TempFolder temp;
        writeWav (temp["Kick.wav"], makeTone (500));
        const int snareB = Sounds::indexOf (1, Sounds::bankB);
        ThunderheadProcessor processor;
        auto& bank = processor.samples;
        std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
        const auto menus = findComponents<KitMenu> (*editor);
        expectEquals ((int) menus.size(), 1);

        if (menus.empty())
            return;

        auto changeSettings = [&]
        {
            SampleBank::Notes notes;
            notes.fill (-1);
            notes[0] = 90;
            bank.setNotes (notes);
            bank.setKitName ("Old Kit");
            setValue (processor, ParamID::padBank, (float) PadBank::both);
            setValue (processor, ParamID::gain, -5.0f);

            for (int sound : { 0, snareB })
            {
                setValue (processor, soundParamID (sound, ParamID::padVolume), -9.0f);
                setValue (processor, soundParamID (sound, ParamID::padPan), 0.5f);
                setValue (processor, soundParamID (sound, ParamID::padTune), 4.0f);
                setValue (processor, soundParamID (sound, ParamID::padChoke), 2.0f);
                setValue (processor, soundParamID (sound, ParamID::padOutput), 3.0f);
            }
        };

        // No samples: at once
        changeSettings();
        menus.front()->onNew();

        for (int sound : { 0, snareB })
        {
            for (auto* suffix : { ParamID::padVolume, ParamID::padPan, ParamID::padTune, ParamID::padChoke })
                expectWithinAbsoluteError (getValue (processor, soundParamID (sound, suffix)), 0.0f, 1.0e-4f, suffix);

            expectWithinAbsoluteError (getValue (processor, soundParamID (sound, ParamID::padOutput)), 3.0f, 1.0e-4f);   // stays
        }

        expectEquals (bank.getNote (0), Pads::defaultNote (0));
        expectWithinAbsoluteError (getValue (processor, ParamID::padBank), (float) PadBank::a, 1.0e-4f);
        expectWithinAbsoluteError (getValue (processor, ParamID::gain), -5.0f, 0.06f);   // stays
        expectEquals (menus.front()->getButtonText(), juce::String ("New Kit"));

        // With a sample, even one on a B sound that isn't shown: asks, and changes nothing until the answer
        changeSettings();
        setValue (processor, ParamID::padBank, (float) PadBank::a);
        bank.loadFileNow (snareB, temp["Kick.wav"]);
        auto isEmpty = [&] (int sound) { return bank.getStatus (sound) == SampleBank::Status::empty; };

        menus.front()->onNew();
        expect (pressInQuestion ("Cancel"));
        expect (! isEmpty (snareB));
        expectEquals (bank.getKitName(), juce::String ("Old Kit"));
        expectWithinAbsoluteError (getValue (processor, soundParamID (snareB, ParamID::padVolume)), -9.0f, 0.06f);

        bank.loadFileNow (0, temp["Kick.wav"]);
        menus.front()->onNew();
        expect (pressInQuestion ("Empty Pads"));
        expect (isEmpty (0) && isEmpty (snareB));
        expectEquals (bank.getKitName(), juce::String ("New Kit"));
        expectWithinAbsoluteError (getValue (processor, soundParamID (snareB, ParamID::padVolume)), 0.0f, 1.0e-4f);

        // Closing the window closes the question
        bank.loadFileNow (0, temp["Kick.wav"]);
        menus.front()->onNew();
        expect (runMessagesUntil ([] { return getQuestion() != nullptr; }));
        editor.reset();
        expect (runMessagesUntil ([] { return getQuestion() == nullptr; }));
        expect (! isEmpty (0));
    }

    //==============================================================================
    void testOutputsStay()
    {
        beginTest ("Loading a kit leaves the outputs as they are: they belong to the project's mixer");

        ThunderheadProcessor processor;
        setPadValue (processor, 0, ParamID::padOutput, 3.0f);
        Kit().apply (processor.apvts, processor.samples);
        expectWithinAbsoluteError (getValue (processor, padParamID (0, ParamID::padOutput)), 3.0f, 1.0e-4f);
    }

    //==============================================================================
    void testShownName()
    {
        beginTest ("The editor shows the name of the kit");

        ThunderheadProcessor processor;
        const std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
        const auto menus = findComponents<KitMenu> (*editor);
        expectEquals ((int) menus.size(), 1);

        if (menus.empty())
            return;

        auto* menu = menus.front();

        expectEquals (menu->getButtonText(), juce::String ("Kits"));

        processor.samples.setKitName ("808 & 909");
        processor.samples.dispatchPendingMessages();
        expectEquals (menu->getButtonText(), juce::String ("808 & 909"));
    }
};

static KitTests kitTests;
