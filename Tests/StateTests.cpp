// Plugin state (what a DAW project stores): parameters and sample paths round-trip, missing files survive,
// the window's size is kept,
// and bad data is ignored.

#include "TestHelpers.h"
#include "GUI/PadButton.h"

using namespace TestHelpers;
using Status = SampleBank::Status;

class StateTests : public juce::UnitTest
{
public:
    StateTests() : juce::UnitTest ("Plugin state", "State") {}

    void runTest() override
    {
        TempFolder temp;
        writeWav (temp["Kick.wav"], makeTone (500));
        writeWav (temp["Snare.wav"], makeTone (700, 2));

        beginTest ("Parameters and samples come back on the same pads");
        {
            ThunderheadProcessor original;
            setPadValue (original, 2, ParamID::padVolume, -12.0f);
            setPadValue (original, 2, ParamID::padPan, 0.4f);
            setPadValue (original, 2, ParamID::padTune, -3.5f);
            setPadValue (original, 2, ParamID::padChoke, 2.0f);
            setPadValue (original, 2, ParamID::padOutput, 7.0f);
            setValue (original, ParamID::gain, -3.0f);
            original.samples.loadFileNow (0, temp["Kick.wav"]);
            original.samples.loadFileNow (7, temp["Snare.wav"]);
            original.samples.setLastFolder (temp.folder);

            juce::MemoryBlock data;
            original.getStateInformation (data);

            ThunderheadProcessor restored;
            restored.samples.loadFileNow (3, temp["Kick.wav"]);   // not in the state: cleared
            restored.setStateInformation (data.getData(), (int) data.getSize());

            for (auto* p : original.getParameters())
            {
                auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (p);
                expectWithinAbsoluteError (restored.apvts.getParameter (withId->paramID)->getValue(), p->getValue(), 1.0e-6f,
                                           withId->paramID);
            }

            expectWithinAbsoluteError (getValue (restored, padParamID (2, ParamID::padTune)), -3.5f, 1.0e-4f);
            expectWithinAbsoluteError (getValue (restored, padParamID (2, ParamID::padOutput)), 7.0f, 1.0e-4f);

            expect (restored.samples.getStatus (0) == Status::loaded);
            expect (restored.samples.getStatus (7) == Status::loaded);
            expect (restored.samples.getFile (7) == temp["Snare.wav"]);
            expect (restored.samples.getStatus (3) == Status::empty);
            expect (restored.samples.getLastFolder() == temp.folder);

            // Loaded right away, so a host can render straight after restoring
            expect (restored.samples.getSample (0) != nullptr);
        }

        beginTest ("A missing sample keeps its path through save and load");
        {
            ThunderheadProcessor original;
            original.samples.loadFileNow (4, temp["Kick.wav"]);

            juce::MemoryBlock data;
            original.getStateInformation (data);

            const auto moved = temp["Kick moved.wav"];
            temp["Kick.wav"].moveFileTo (moved);

            ThunderheadProcessor restored;
            restored.setStateInformation (data.getData(), (int) data.getSize());
            expect (restored.samples.getStatus (4) == Status::missing);

            juce::MemoryBlock saved;
            restored.getStateInformation (saved);
            moved.moveFileTo (temp["Kick.wav"]);   // back where the project expects it

            ThunderheadProcessor reopened;
            reopened.setStateInformation (saved.getData(), (int) saved.getSize());
            expect (reopened.samples.getStatus (4) == Status::loaded);
        }

        beginTest ("Saving twice gives the same state (no duplicated sample lists)");
        {
            ThunderheadProcessor processor;
            processor.samples.loadFileNow (0, temp["Kick.wav"]);

            juce::MemoryBlock first, second;
            processor.getStateInformation (first);
            processor.setStateInformation (first.getData(), (int) first.getSize());
            processor.getStateInformation (second);
            expect (first == second);
        }

        beginTest ("B sounds, Pad Bank, notes and the kit's name are saved");
        {
            const int b8 = Sounds::indexOf (7, Sounds::bankB);
            ThunderheadProcessor original;
            original.samples.loadFileNow (7, temp["Kick.wav"]);
            original.samples.loadFileNow (b8, temp["Snare.wav"]);
            original.samples.setKitName ("Test Kit");
            auto notes = SampleBank::getDefaultNotes();
            notes[7] = 41;
            notes[(size_t) b8] = 74;
            original.samples.setNotes (notes);
            setValue (original, ParamID::padBank, (float) PadBank::both);

            juce::MemoryBlock data;
            original.getStateInformation (data);

            ThunderheadProcessor restored;
            restored.setStateInformation (data.getData(), (int) data.getSize());
            expect (restored.samples.getFile (7) == temp["Kick.wav"]);
            expect (restored.samples.getFile (b8) == temp["Snare.wav"]);
            expectEquals (restored.samples.getKitName(), juce::String ("Test Kit"));
            expectEquals (restored.samples.getNote (7), 41);
            expectEquals (restored.samples.getNote (b8), 74);
            expectEquals (restored.samples.getNote (0), 36);
            expectWithinAbsoluteError (getValue (restored, ParamID::padBank), (float) PadBank::both, 1.0e-4f);
        }

        beginTest ("Projects saved before the B sounds existed load as they were, on Pad Bank A");
        {
            juce::ValueTree state ("PARAMETERS");
            juce::ValueTree volume ("PARAM");
            volume.setProperty ("id", "pad3Volume", nullptr);
            volume.setProperty ("value", -12.0f, nullptr);
            state.appendChild (volume, nullptr);

            juce::ValueTree samples ("SAMPLES");
            juce::ValueTree pad ("PAD");
            pad.setProperty ("pad", 3, nullptr);
            pad.setProperty ("path", temp["Kick.wav"].getFullPathName(), nullptr);
            samples.appendChild (pad, nullptr);
            state.appendChild (samples, nullptr);

            juce::MemoryBlock data;
            juce::AudioProcessor::copyXmlToBinary (*state.createXml(), data);

            ThunderheadProcessor processor;
            processor.samples.loadFileNow (Sounds::indexOf (0, Sounds::bankB), temp["Snare.wav"]);
            SampleBank::Notes notes;
            notes.fill (99);
            processor.samples.setNotes (notes);
            setValue (processor, ParamID::padBank, (float) PadBank::both);
            setValue (processor, "pad3Output", 5.0f);
            processor.setStateInformation (data.getData(), (int) data.getSize());

            expect (processor.samples.getFile (2) == temp["Kick.wav"]);
            expectEquals (processor.samples.getNote (2), 38);
            expectWithinAbsoluteError (getValue (processor, "pad3Volume"), -12.0f, 1.0e-3f);
            expectWithinAbsoluteError (getValue (processor, ParamID::padBank), (float) PadBank::a, 1.0e-4f);
            expectWithinAbsoluteError (getValue (processor, "pad3Output"), (float) OutputBus::main, 1.0e-4f);   // 1.0.0 had one output

            for (int pad1 = 0; pad1 < Pads::count; ++pad1)
                expect (processor.samples.getStatus (Sounds::indexOf (pad1, Sounds::bankB)) == Status::empty);
        }

        beginTest ("The window scales with everything in it, keeps its proportions, and reopens at the same size");
        {
            ThunderheadProcessor original;
            std::unique_ptr<juce::AudioProcessorEditor> editor (original.createEditor());
            expect (editor->isResizable());
            expectEquals (editor->getWidth(), 820);
            expectEquals (editor->getHeight(), 524);

            auto getPadAreas = [&]
            {
                std::vector<juce::Rectangle<int>> areas;
                for (auto* pad : findComponents<PadButton> (*editor))
                    areas.push_back (editor->getLocalArea (pad, pad->getLocalBounds()));
                return areas;
            };

            const auto before = getPadAreas();
            expectEquals ((int) before.size(), (int) Pads::count);

            editor->setBoundsConstrained ({ 0, 0, 1640, 1048 });
            const auto after = getPadAreas();

            for (size_t i = 0; i < before.size(); ++i)
                expect (after[i] == before[i] * 2, "pad " + juce::String ((int) i + 1));

            editor->setBoundsConstrained ({ 0, 0, 5000, 5000 });   // at most 200 %
            expectEquals (editor->getWidth(), 1640);
            editor->setBoundsConstrained ({ 0, 0, 10, 10 });       // at least 70 %
            expectEquals (editor->getWidth(), 574);
            expectEquals (editor->getHeight(), 367);

            editor->setBoundsConstrained ({ 0, 0, 1230, 786 });
            editor.reset();
            editor.reset (original.createEditor());   // closed and opened again
            expectEquals (editor->getWidth(), 1230);
            editor.reset();

            juce::MemoryBlock data;
            original.getStateInformation (data);
            ThunderheadProcessor restored;
            restored.setStateInformation (data.getData(), (int) data.getSize());
            editor.reset (restored.createEditor());
            expectEquals (editor->getWidth(), 1230);
            expectEquals (editor->getHeight(), 786);
            editor.reset();

            restored.apvts.state.setProperty ("editorScale", 50.0, nullptr);   // a nonsense size
            editor.reset (restored.createEditor());
            expectEquals (editor->getWidth(), 1640);

            // The value boxes of the knobs use the theme's colours, not JUCE's white frame
            const auto sliders = findComponents<juce::Slider> (*editor);
            expect (! sliders.empty());

            for (auto* slider : sliders)
                for (auto* valueBox : findComponents<juce::Label> (*slider))
                    expect (valueBox->findColour (juce::Label::outlineColourId).isTransparent());

            editor.reset();   // before its processor
        }

        beginTest ("Bad data changes nothing");
        {
            ThunderheadProcessor processor;
            processor.samples.loadFileNow (0, temp["Kick.wav"]);
            setValue (processor, ParamID::gain, -9.0f);

            const char junk[] = "definitely not a plugin state";
            processor.setStateInformation (junk, (int) sizeof (junk));
            processor.setStateInformation (nullptr, 0);

            expect (processor.samples.getStatus (0) == Status::loaded);
            expectWithinAbsoluteError (getValue (processor, ParamID::gain), -9.0f, 1.0e-4f);
        }
    }
};

static StateTests stateTests;
