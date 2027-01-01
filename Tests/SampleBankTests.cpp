// SampleBank: loading files (now and in the background), folders, missing/unreadable files,
// the saved paths, and freeing replaced samples.

#include "TestHelpers.h"

using namespace TestHelpers;
using Status = SampleBank::Status;

class SampleBankTests : public juce::UnitTest
{
public:
    SampleBankTests() : juce::UnitTest ("SampleBank", "Samples") {}

    void runTest() override
    {
        TempFolder temp;
        const auto tone = makeTone (1000);
        const auto stereo = makeTone (800, 2);
        writeWav (temp["Kick.wav"], tone);
        writeWav (temp["Stereo.wav"], stereo);

        beginTest ("A WAV file loads exactly, at its own sample rate");
        {
            SampleBank bank;
            expect (bank.loadFileNow (0, temp["Kick.wav"]));
            expect (bank.getStatus (0) == Status::loaded);
            expectEquals (bank.getSampleName (0), juce::String ("Kick"));
            expect (bank.getFile (0) == temp["Kick.wav"]);

            const auto* sample = bank.getSample (0);
            expect (sample != nullptr);
            expectEquals (sample->getNumSamples(), 1000);
            expectEquals (sample->getNumChannels(), 1);
            expectEquals (sample->getSampleRate(), testRate);
            expectWithinAbsoluteError (bank.getLengthSeconds (0), 1000.0 / testRate, 1.0e-9);
            expectEquals (maxDifference (sample->getBuffer(), 0, 0, tone, 0, 0, 1000), 0.0f);

            expect (bank.getSample (1) == nullptr);
            expect (bank.getStatus (1) == Status::empty);
            expectEquals (bank.getLengthSeconds (1), 0.0);
        }

        beginTest ("Stereo files keep both channels; other rates are kept as they are");
        {
            writeWav (temp["Slow.wav"], tone, 22050.0);

            SampleBank bank;
            expect (bank.loadFileNow (0, temp["Stereo.wav"]));
            expectEquals (bank.getSample (0)->getNumChannels(), 2);
            expectEquals (maxDifference (bank.getSample (0)->getBuffer(), 1, 0, stereo, 1, 0, 800), 0.0f);

            expect (bank.loadFileNow (1, temp["Slow.wav"]));
            expectEquals (bank.getSample (1)->getSampleRate(), 22050.0);
        }

        beginTest ("AIFF and FLAC files load");
        {
            juce::AiffAudioFormat aiff;
            juce::FlacAudioFormat flac;
            expect (writeFile (aiff, temp["Snare.aiff"], tone));
            expect (writeFile (flac, temp["Hat.flac"], tone));

            SampleBank bank;
            expect (bank.loadFileNow (0, temp["Snare.aiff"]));
            expect (bank.loadFileNow (1, temp["Hat.flac"]));

            for (int pad = 0; pad < 2; ++pad)
            {
                expectEquals (bank.getSample (pad)->getNumSamples(), 1000);
                expectLessThan (maxDifference (bank.getSample (pad)->getBuffer(), 0, 0, tone, 0, 0, 1000), 1.0e-5f);
            }
        }

        beginTest ("A missing file keeps its path and shows as missing");
        {
            SampleBank bank;
            bank.loadFileNow (0, temp["Kick.wav"]);

            const auto gone = temp["Gone.wav"];
            expect (! bank.loadFileNow (0, gone));
            expect (bank.getStatus (0) == Status::missing);
            expect (bank.getFile (0) == gone);
            expectEquals (bank.getSampleName (0), juce::String ("Gone"));
            expect (bank.getSample (0) == nullptr);
            expectEquals (bank.getLengthSeconds (0), 0.0);
        }

        beginTest ("A file that isn't audio shows as unreadable");
        {
            temp["Broken.wav"].replaceWithText ("not audio");

            SampleBank bank;
            expect (! bank.loadFileNow (0, temp["Broken.wav"]));
            expect (bank.getStatus (0) == Status::failed);
            expect (bank.getSample (0) == nullptr);
        }

        beginTest ("Background loading: loading first, then loaded");
        {
            SampleBank bank;
            bank.loadFile (3, temp["Kick.wav"]);
            expect (bank.getStatus (3) == Status::loading || bank.getStatus (3) == Status::loaded);
            expect (bank.waitUntilLoaded (5000));
            expect (bank.getStatus (3) == Status::loaded);
            expect (bank.getSample (3) != nullptr);

            bank.loadFile (4, temp["Gone.wav"]);
            expect (bank.waitUntilLoaded (5000));
            expect (bank.getStatus (4) == Status::missing);
        }

        beginTest ("The last change to a pad wins over an older background load");
        {
            SampleBank bank;

            bank.loadFile (0, temp["Kick.wav"]);
            bank.loadFileNow (0, temp["Stereo.wav"]);
            bank.loadFile (1, temp["Kick.wav"]);
            bank.clearSound (1);
            expect (bank.waitUntilLoaded (5000));

            expect (bank.getFile (0) == temp["Stereo.wav"]);
            expectEquals (bank.getSample (0)->getNumChannels(), 2);
            expect (bank.getStatus (1) == Status::empty);
            expect (bank.getSample (1) == nullptr);
        }

        beginTest ("Folders: audio files only, in natural name order, not from subfolders");
        {
            TempFolder kit;
            writeWav (kit["10 Crash.wav"], tone);
            writeWav (kit["2 Snare.WAV"], tone);
            writeWav (kit["1 Kick.wav"], tone);
            writeWav (kit["._1 Kick.wav"], tone);   // macOS resource file
            kit["Notes.txt"].replaceWithText ("hello");
            kit["Sub"].createDirectory();
            writeWav (kit["Sub"].getChildFile ("0 Sub.wav"), tone);

            const auto files = SampleBank::findAudioFiles (kit.folder);
            expectEquals (files.size(), 3);
            expectEquals (files[0].getFileName(), juce::String ("1 Kick.wav"));
            expectEquals (files[1].getFileName(), juce::String ("2 Snare.WAV"));
            expectEquals (files[2].getFileName(), juce::String ("10 Crash.wav"));

            expectEquals (SampleBank::findAudioFiles (temp["Nowhere"]).size(), 0);
        }

        beginTest ("Load Folder fills the pads from pad 1 and clears the rest");
        {
            TempFolder kit;
            writeWav (kit["1 Kick.wav"], tone);
            writeWav (kit["2 Snare.wav"], tone);
            writeWav (kit["3 Hat.wav"], stereo);

            SampleBank bank;
            bank.loadFileNow (8, temp["Kick.wav"]);

            expectEquals (bank.loadFolder (kit.folder), 3);
            expect (bank.waitUntilLoaded (5000));
            expectEquals (bank.getSampleName (0), juce::String ("1 Kick"));
            expectEquals (bank.getSampleName (1), juce::String ("2 Snare"));
            expectEquals (bank.getSampleName (2), juce::String ("3 Hat"));

            for (int pad = 0; pad < 3; ++pad)
                expect (bank.getStatus (pad) == Status::loaded);

            for (int pad = 3; pad < Pads::count; ++pad)
                expect (bank.getStatus (pad) == Status::empty);

            expect (bank.getLastFolder() == kit.folder);

            // A folder without audio changes nothing
            TempFolder empty;
            expectEquals (bank.loadFolder (empty.folder), 0);
            expect (bank.getStatus (0) == Status::loaded);
            expect (bank.getLastFolder() == kit.folder);
        }

        beginTest ("Load Folder into bank B leaves the A sounds alone");
        {
            TempFolder kit;
            writeWav (kit["1.wav"], tone);

            SampleBank bank;
            bank.loadFileNow (3, temp["Kick.wav"]);
            bank.loadFileNow (Sounds::indexOf (3, Sounds::bankB), temp["Kick.wav"]);
            SampleBank::Notes notes;
            notes.fill (99);
            bank.setNotes (notes);
            expectEquals (bank.loadFolder (kit.folder, Sounds::bankB), 1);
            expectEquals (bank.getNote (3), 39);   // back to the default notes
            expect (bank.waitUntilLoaded (5000));
            expect (bank.getFile (3) == temp["Kick.wav"]);
            expect (bank.getFile (Sounds::indexOf (0, Sounds::bankB)) == kit["1.wav"]);
            expect (bank.getStatus (Sounds::indexOf (3, Sounds::bankB)) == Status::empty);
        }

        beginTest ("Load Folder with more than 16 files uses the first 16");
        {
            TempFolder kit;
            const auto shortTone = makeTone (10);

            for (int i = 1; i <= 20; ++i)
                writeWav (kit["Hit " + juce::String (i) + ".wav"], shortTone);

            SampleBank bank;
            expectEquals (bank.loadFolder (kit.folder), 16);
            expect (bank.waitUntilLoaded (5000));
            expectEquals (bank.getSampleName (15), juce::String ("Hit 16"));
        }

        beginTest ("Saved paths: restored onto the same pads, missing files kept");
        {
            SampleBank bank;
            bank.loadFileNow (0, temp["Kick.wav"]);
            bank.loadFileNow (5, temp["Stereo.wav"]);
            bank.loadFileNow (9, temp["Gone.wav"]);
            bank.setLastFolder (temp.folder);

            const auto tree = bank.toValueTree();
            expectEquals (tree.getNumChildren(), 3);

            SampleBank restored;
            restored.loadFileNow (2, temp["Kick.wav"]);   // not in the saved state: cleared
            restored.restoreFromValueTree (tree);

            expect (restored.getStatus (0) == Status::loaded);
            expect (restored.getStatus (5) == Status::loaded);
            expect (restored.getStatus (9) == Status::missing);
            expect (restored.getFile (9) == temp["Gone.wav"]);
            expect (restored.getStatus (2) == Status::empty);
            expect (restored.getSample (5) != nullptr && restored.getSample (5)->getNumChannels() == 2);
            expect (restored.getLastFolder() == temp.folder);

            // Saved again, the missing file is still there
            expect (restored.toValueTree().isEquivalentTo (tree));

            // Junk paths are ignored instead of asserting
            juce::ValueTree junk (SampleBank::stateType);
            junk.appendChild (juce::ValueTree ("PAD", { { "pad", 1 }, { "path", "relative\\path.wav" } }), nullptr);
            restored.restoreFromValueTree (junk);
            expect (restored.getStatus (0) == Status::empty);
        }

        beginTest ("Replaced samples are freed after a second, the current ones stay");
        {
            SampleBank bank;
            bank.loadFileNow (0, temp["Kick.wav"]);
            bank.loadFileNow (0, temp["Stereo.wav"]);
            bank.clearSound (1);
            expectEquals (bank.getNumSamplesInMemory(), 2);

            bank.releaseUnusedSamples();   // notices the replaced one is unused
            expectEquals (bank.getNumSamplesInMemory(), 2);

            juce::Thread::sleep (1100);
            bank.releaseUnusedSamples();
            expectEquals (bank.getNumSamplesInMemory(), 1);
            expect (bank.getSample (0) != nullptr && bank.getSample (0)->getNumChannels() == 2);
        }
    }
};

static SampleBankTests sampleBankTests;
