// The render and measure tools: the loudness measurement against the standard's own reference values,
// the patterns they play, and rendering a MIDI file to a WAV.

#include "RenderTool.h"
#include "Loudness.h"
#include "Samples/Kit.h"
#include "TestHelpers.h"

using namespace TestHelpers;

class RenderToolTests : public juce::UnitTest
{
public:
    RenderToolTests() : juce::UnitTest ("Render tool", "Tools") {}

    void runTest() override
    {
        testLoudness();
        testPatterns();
        testRender();
    }

private:
    static juce::AudioBuffer<float> makeSine (double hz, double seconds, float level, bool bothChannels)
    {
        juce::AudioBuffer<float> audio (2, (int) (seconds * Loudness::renderRate));
        audio.clear();

        for (int ch = 0; ch < (bothChannels ? 2 : 1); ++ch)
            for (int i = 0; i < audio.getNumSamples(); ++i)
                audio.setSample (ch, i, level * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / Loudness::renderRate));

        return audio;
    }

    void testLoudness()
    {
        beginTest ("Loudness: the reference values of ITU-R BS.1770");

        // A full-level 997 Hz sine on one channel is -3.01 LUFS, by definition
        expectWithinAbsoluteError (Loudness::measure (makeSine (997.0, 5.0, 1.0f, false)), -3.01, 0.05);
        expectWithinAbsoluteError (Loudness::measure (makeSine (997.0, 5.0, 1.0f, true)), 0.0, 0.05);
        expectWithinAbsoluteError (Loudness::measure (makeSine (997.0, 5.0, 0.1f, true)), -20.0, 0.05);

        // The ear hears low bass less
        expectLessThan (Loudness::measure (makeSine (30.0, 5.0, 1.0f, true)), -5.0);

        // Silence isn't counted
        auto withSilence = makeSine (997.0, 20.0, 0.1f, true);
        withSilence.clear (5 * 48000, 15 * 48000);
        expectWithinAbsoluteError (Loudness::measure (withSilence), -20.0, 0.2);

        expectWithinAbsoluteError (Loudness::measure (juce::AudioBuffer<float> (makeSine (997.0, 5.0, 0.0f, true))),
                                   Loudness::silence, 0.001);
    }

    void testPatterns()
    {
        beginTest ("The beat and the pads play the notes of the kit's own pads");

        ThunderheadProcessor processor;
        auto notes = SampleBank::getDefaultNotes();
        notes[0] = 90;   // the kick
        processor.samples.setNotes (notes);

        auto count = [] (const juce::MidiMessageSequence& events, int note)
        {
            int n = 0;
            for (const auto* event : events)
                if (event->message.isNoteOn() && event->message.getNoteNumber() == note)
                    ++n;
            return n;
        };

        const auto beat = RenderTool::makeBeat (processor.samples);
        expectEquals (count (beat, 90), 11);
        expectEquals (count (beat, 36), 0);
        expectEquals (count (beat, 37), 7);   // snare

        const auto pads = RenderTool::makePads (processor.samples);
        expectEquals (pads.getNumEvents(), (int) Pads::count);
        expectEquals (count (pads, 90), 1);
        expectEquals (count (pads, 51), 1);
    }

    void testRender()
    {
        beginTest ("Rendering a MIDI file through a kit gives the sample at the right time and level");

        TempFolder temp;
        writeWav (temp["Kick.wav"], makeTone (4800));

        ThunderheadProcessor original;
        original.samples.loadFileNow (0, temp["Kick.wav"]);
        setValue (original, padParamID (0, ParamID::padVolume), -6.0f);
        const auto kitFile = temp["Test.thkit"];
        expect (Kit::capture (original.apvts, original.samples).save (kitFile));

        juce::MidiMessageSequence track;
        track.addEvent (juce::MidiMessage::tempoMetaEvent (500000), 0.0);   // 120 BPM
        track.addEvent (juce::MidiMessage::noteOn (10, 36, (juce::uint8) 127), 960.0);
        track.addEvent (juce::MidiMessage::noteOff (10, 36), 1000.0);
        juce::MidiFile midiFile;
        midiFile.setTicksPerQuarterNote (960);
        midiFile.addTrack (track);
        {
            juce::FileOutputStream stream (temp["Hit.mid"]);
            expect (stream.openedOk() && midiFile.writeTo (stream));
        }

        const auto outFile = temp["Out.wav"];
        const auto wavPath = outFile.getFullPathName();
        expectEquals (RenderTool::render ({ kitFile.getFullPathName(), temp["Hit.mid"].getFullPathName(), wavPath }), 0);

        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (outFile.createInputStream().release(), true));
        expect (reader != nullptr);

        if (reader == nullptr)
            return;

        juce::AudioBuffer<float> audio (2, (int) reader->lengthInSamples);
        reader->read (&audio, 0, audio.getNumSamples(), 0, true, true);
        reader.reset();

        expectEquals (audio.getMagnitude (0, 24000), 0.0f);   // the hit is one beat in, at 0.5 s
        expectGreaterThan (audio.getMagnitude (24000, 4800), 0.0f);

        const auto sample = original.samples.getSample (0);
        expectWithinAbsoluteError (juce::Decibels::gainToDecibels (audio.getMagnitude (24000, 4800))
                                       - juce::Decibels::gainToDecibels (sample->getBuffer().getMagnitude (0, sample->getBuffer().getNumSamples())),
                                   -6.0f, 0.1f);

        beginTest ("Wrong arguments are reported, and leave no file behind");
        expectEquals (RenderTool::render ({ kitFile.getFullPathName() }), 2);
        expectEquals (RenderTool::render ({ temp["No.thkit"].getFullPathName(), "beat", temp["A.wav"].getFullPathName() }), 2);
        expectEquals (RenderTool::render ({ kitFile.getFullPathName(), "No.mid", temp["A.wav"].getFullPathName() }), 2);
        expectEquals (RenderTool::render ({ kitFile.getFullPathName(), "beat", temp["A.wav"].getFullPathName(), "nonsense=1" }), 2);
        expect (! temp["A.wav"].exists());
        expectEquals (RenderTool::measure ({}), 2);

        beginTest ("Measuring a folder lists every kit");
        expectEquals (RenderTool::measure ({ temp.folder.getFullPathName(), temp["Kits.csv"].getFullPathName() }), 0);
        juce::StringArray lines;
        lines.addLines (temp["Kits.csv"].loadFileAsString().trim());
        expectEquals (lines.size(), 2);
        expect (lines[1].startsWith ("\"Test\","));
    }
};

static RenderToolTests renderToolTests;
