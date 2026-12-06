// Plugin state (what a DAW project stores): parameters and sample paths round-trip, missing files survive,
// and bad data is ignored.

#include "TestHelpers.h"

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
