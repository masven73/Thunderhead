// DrumEngine, through the processor: notes to pads, timing, velocity, Volume/Pan/Tune, sample-rate conversion,
// one-shot playback, choke groups, voice limits, samples replaced while playing, Gain and the reported tail.

#include "TestHelpers.h"

using namespace TestHelpers;

class EngineTests : public juce::UnitTest
{
public:
    EngineTests() : juce::UnitTest ("DrumEngine", "Engine") {}

    void runTest() override
    {
        TempFolder temp;
        const auto tone = makeTone (2000);
        writeWav (temp["Tone.wav"], tone);
        writeWav (temp["Stereo.wav"], makeTone (2000, 2));
        writeWav (temp["HalfRate.wav"], tone, testRate / 2.0);
        writeWav (temp["Long.wav"], makeConstant (48000, 0.5f));    // 1 s of DC: easy to see levels and fades
        writeWav (temp["Click.wav"], makeConstant (10, 0.25f));

        beginTest ("A hit plays the sample exactly, on both sides");
        {
            ThunderheadProcessor processor;
            prepare (processor);
            processor.samples.loadFileNow (0, temp["Tone.wav"]);

            const auto out = render (processor, 4000, { hit (0, 0) });
            expectEquals (maxDifference (out, 0, 0, tone, 0, 0, 2000), 0.0f);
            expectEquals (maxDifference (out, 1, 0, tone, 0, 0, 2000), 0.0f);
            expectEquals (peak (out, 0, 2000), 0.0f);   // then silence
            expectEquals (processor.getNumActiveVoices(), 0);
        }

        beginTest ("Hits are sample-accurate, also across blocks");
        {
            ThunderheadProcessor processor;
            prepare (processor);
            processor.samples.loadFileNow (0, temp["Long.wav"]);

            expectEquals (firstSound (render (processor, 2000, { hit (700, 0) })), 700);

            processor.prepareToPlay (testRate, 512);   // stops the first hit
            expectEquals (firstSound (render (processor, 2000, { hit (1023, 0) }, 64)), 1023);
        }

        beginTest ("Without a kit, notes 36-51 play pads 1-16 on any channel; other notes do nothing");
        {
            ThunderheadProcessor processor;
            prepare (processor);

            for (int pad = 0; pad < Pads::count; ++pad)
                processor.samples.loadFileNow (pad, temp["Tone.wav"]);

            expectEquals (peak (render (processor, 3000, { { 0, juce::MidiMessage::noteOn (1, 35, (juce::uint8) 127) },
                                                           { 0, juce::MidiMessage::noteOn (1, 52, (juce::uint8) 127) } }), 0), 0.0f);

            const auto first = render (processor, 3000, { { 0, juce::MidiMessage::noteOn (1, 36, (juce::uint8) 127) } });
            const auto last  = render (processor, 3000, { { 0, juce::MidiMessage::noteOn (16, 51, (juce::uint8) 127) } });
            expectGreaterThan (peak (first, 0), 0.1f);
            expectGreaterThan (peak (last, 0), 0.1f);
            expectEquals ((int) processor.getHitCount (0), 1);
            expectEquals ((int) processor.getHitCount (15), 1);
        }

        beginTest ("A pad without a sample is silent but still counts the hit");
        {
            ThunderheadProcessor processor;
            prepare (processor);

            expectEquals (peak (render (processor, 1000, { hit (0, 4) }), 0), 0.0f);
            expectEquals ((int) processor.getHitCount (4), 1);
        }

        beginTest ("Note-off doesn't stop a hit: it plays to the end");
        {
            ThunderheadProcessor processor;
            prepare (processor);
            processor.samples.loadFileNow (0, temp["Tone.wav"]);

            const auto out = render (processor, 3000, { hit (0, 0),
                                                        { 10, juce::MidiMessage::noteOff (10, Pads::defaultNote (0)) },
                                                        { 20, juce::MidiMessage::noteOn (10, Pads::defaultNote (0), (juce::uint8) 0) } });
            expectEquals (maxDifference (out, 0, 0, tone, 0, 0, 2000), 0.0f);
        }

        beginTest ("Velocity sets the level");
        {
            ThunderheadProcessor processor;
            prepare (processor);
            processor.samples.loadFileNow (0, temp["Long.wav"]);

            const auto out = render (processor, 1000, { hit (0, 0, 64) });
            expectWithinAbsoluteError (out.getSample (0, 500), 0.5f * 64.0f / 127.0f, 1.0e-6f);
        }

        beginTest ("Volume: -6 dB halves the level, the bottom position is silent");
        {
            ThunderheadProcessor processor;
            prepare (processor);
            processor.samples.loadFileNow (0, temp["Long.wav"]);

            setPadValue (processor, 0, ParamID::padVolume, -6.0f);
            expectWithinAbsoluteError (render (processor, 1000, { hit (0, 0) }).getSample (0, 500),
                                       0.5f * juce::Decibels::decibelsToGain (-6.0f), 1.0e-4f);

            processor.prepareToPlay (testRate, 512);   // stops the previous hit
            setPadValue (processor, 0, ParamID::padVolume, PadVolume::minDb);
            expectEquals (peak (render (processor, 1000, { hit (0, 0) }), 0), 0.0f);
        }

        beginTest ("Pan: centre is full level on both sides, fully left silences the right");
        {
            ThunderheadProcessor processor;
            prepare (processor);
            processor.samples.loadFileNow (0, temp["Long.wav"]);

            setPadValue (processor, 0, ParamID::padPan, -1.0f);
            auto out = render (processor, 1000, { hit (0, 0) });
            expectWithinAbsoluteError (out.getSample (0, 500), 0.5f, 1.0e-6f);
            expectEquals (peak (out, 1), 0.0f);

            processor.prepareToPlay (testRate, 512);
            setPadValue (processor, 0, ParamID::padPan, 0.5f);
            out = render (processor, 1000, { hit (0, 0) });
            expectWithinAbsoluteError (out.getSample (0, 500), 0.25f, 1.0e-6f);
            expectWithinAbsoluteError (out.getSample (1, 500), 0.5f, 1.0e-6f);
        }

        beginTest ("Volume changes apply to the next hit, without stepping a playing one");
        {
            ThunderheadProcessor processor;
            prepare (processor);
            processor.samples.loadFileNow (0, temp["Long.wav"]);

            auto out = render (processor, 1000, { hit (0, 0) });
            setPadValue (processor, 0, ParamID::padVolume, -12.0f);
            out = render (processor, 1000);
            expectWithinAbsoluteError (peak (out, 0), 0.5f, 1.0e-6f);
            expectLessThan (maxJump (out, 0, 0, 1000), 1.0e-6f);
        }

        beginTest ("Tune: +12 plays twice as fast, -12 half as fast");
        {
            ThunderheadProcessor processor;
            prepare (processor);
            processor.samples.loadFileNow (0, temp["Long.wav"]);

            setPadValue (processor, 0, ParamID::padTune, 12.0f);
            expectWithinAbsoluteError (soundEnd (render (processor, 60000, { hit (0, 0) })), 24000, 2);

            processor.prepareToPlay (testRate, 512);
            setPadValue (processor, 0, ParamID::padTune, -12.0f);
            expectWithinAbsoluteError (soundEnd (render (processor, 100000, { hit (0, 0) })), 96000, 3);
        }

        beginTest ("Samples at another rate play at their own speed");
        {
            ThunderheadProcessor processor;
            prepare (processor);
            processor.samples.loadFileNow (0, temp["HalfRate.wav"]);   // 24 kHz in a 48 kHz session

            const auto out = render (processor, 6000, { hit (0, 0) });
            expectWithinAbsoluteError (soundEnd (out), 4000, 3);

            // Every other output sample is an original sample
            for (int i = 0; i < 1990; i += 37)
                expectWithinAbsoluteError (out.getSample (0, 2 * i), tone.getSample (0, i), 1.0e-6f);
        }

        beginTest ("Stereo samples keep their sides; mono output mixes them");
        {
            ThunderheadProcessor processor;
            prepare (processor);
            processor.samples.loadFileNow (0, temp["Stereo.wav"]);
            const auto& source = processor.samples.getSample (0)->getBuffer();

            const auto out = render (processor, 2000, { hit (0, 0) });
            expectEquals (maxDifference (out, 0, 0, source, 0, 0, 2000), 0.0f);
            expectEquals (maxDifference (out, 1, 0, source, 1, 0, 2000), 0.0f);

            const auto mono = render (processor, 2000, { hit (0, 0) }, 512, 1);
            expectWithinAbsoluteError (mono.getSample (0, 300),
                                       0.5f * (source.getSample (0, 300) + source.getSample (1, 300)), 1.0e-6f);
        }

        beginTest ("Choke group: a hit fades out the other pads in its group, without a click");
        {
            ThunderheadProcessor processor;
            prepare (processor);
            processor.samples.loadFileNow (0, temp["Long.wav"]);    // "open hi-hat"
            processor.samples.loadFileNow (1, temp["Click.wav"]);   // "closed hi-hat"
            setPadValue (processor, 0, ParamID::padChoke, 1.0f);
            setPadValue (processor, 1, ParamID::padChoke, 1.0f);

            const int fade = juce::roundToInt (testRate * PadVoice::fadeOutSeconds);
            const auto out = render (processor, 4000, { hit (0, 0), hit (1000, 1) });

            expectWithinAbsoluteError (out.getSample (0, 999), 0.5f, 1.0e-6f);
            expectEquals (peak (out, 0, 1000 + fade + 1), 0.0f);
            expectLessThan (maxJump (out, 0, 1000 + 20, fade - 20), 1.5f * 0.5f / (float) fade);   // after the click sample
        }

        beginTest ("Choke group: other groups and Off don't choke");
        {
            ThunderheadProcessor processor;
            prepare (processor);
            processor.samples.loadFileNow (0, temp["Long.wav"]);
            processor.samples.loadFileNow (1, temp["Click.wav"]);
            setPadValue (processor, 0, ParamID::padChoke, 1.0f);
            setPadValue (processor, 1, ParamID::padChoke, 2.0f);
            expectWithinAbsoluteError (render (processor, 3000, { hit (0, 0), hit (1000, 1) }).getSample (0, 2500), 0.5f, 1.0e-6f);

            processor.prepareToPlay (testRate, 512);
            setPadValue (processor, 0, ParamID::padChoke, (float) ChokeGroup::off);
            setPadValue (processor, 1, ParamID::padChoke, (float) ChokeGroup::off);
            expectWithinAbsoluteError (render (processor, 3000, { hit (0, 0), hit (1000, 1) }).getSample (0, 2500), 0.5f, 1.0e-6f);
        }

        beginTest ("Repeated hits overlap, unless the pad is in a choke group");
        {
            ThunderheadProcessor processor;
            prepare (processor);
            processor.samples.loadFileNow (0, temp["Long.wav"]);

            expectWithinAbsoluteError (render (processor, 3000, { hit (0, 0), hit (1000, 0) }).getSample (0, 2500), 1.0f, 1.0e-6f);

            processor.prepareToPlay (testRate, 512);
            setPadValue (processor, 0, ParamID::padChoke, 3.0f);
            expectWithinAbsoluteError (render (processor, 3000, { hit (0, 0), hit (1000, 0) }).getSample (0, 2500), 0.5f, 1.0e-6f);
        }

        beginTest ("Pad Bank: a pad plays its A sound, its B sound, or both, each with its own settings");
        {
            ThunderheadProcessor processor;
            prepare (processor);
            const int b1 = Sounds::indexOf (0, Sounds::bankB);
            processor.samples.loadFileNow (0, temp["Long.wav"]);       // 0.5
            processor.samples.loadFileNow (b1, temp["Long.wav"]);
            setValue (processor, soundParamID (b1, ParamID::padVolume), -6.0f);
            const float levelB = 0.5f * juce::Decibels::decibelsToGain (-6.0f);

            auto levelIn = [&] (PadBank::Mode mode)
            {
                processor.prepareToPlay (testRate, 512);   // stops the previous hit
                setValue (processor, ParamID::padBank, (float) mode);
                return render (processor, 1000, { hit (0, 0) }).getSample (0, 500);
            };

            expectWithinAbsoluteError (levelIn (PadBank::a), 0.5f, 1.0e-4f);
            expectWithinAbsoluteError (levelIn (PadBank::b), levelB, 1.0e-4f);
            expectWithinAbsoluteError (levelIn (PadBank::both), 0.5f + levelB, 1.0e-4f);
            expectEquals (processor.getNumActiveVoices(), 2);

            // A pad with only one of the two just plays that one
            processor.samples.clearSound (b1);
            expectWithinAbsoluteError (levelIn (PadBank::both), 0.5f, 1.0e-4f);
            expectEquals (levelIn (PadBank::b), 0.0f);
        }

        beginTest ("Sounds with their own notes: Pad Bank sets what the A note plays, and the B note always plays the B sound");
        {
            ThunderheadProcessor processor;
            prepare (processor);
            const int b1 = Sounds::indexOf (0, Sounds::bankB);
            processor.samples.loadFileNow (0, temp["Long.wav"]);       // 0.5
            processor.samples.loadFileNow (b1, temp["Click.wav"]);     // 0.25, 10 samples

            auto notes = SampleBank::getDefaultNotes();
            notes[0] = 60;
            notes[(size_t) b1] = 61;
            processor.samples.setNotes (notes);

            auto levelOf = [&] (int note, PadBank::Mode mode)
            {
                processor.prepareToPlay (testRate, 512);   // stops the previous hit
                setValue (processor, ParamID::padBank, (float) mode);
                return render (processor, 600, { { 0, juce::MidiMessage::noteOn (1, note, (juce::uint8) 127) } }).getSample (0, 5);
            };

            for (auto mode : { PadBank::a, PadBank::b, PadBank::both })
            {
                expectWithinAbsoluteError (levelOf (60, mode), mode == PadBank::both ? 0.75f : mode == PadBank::b ? 0.25f : 0.5f, 1.0e-6f);
                expectWithinAbsoluteError (levelOf (61, mode), 0.25f, 1.0e-6f);
                expectEquals (levelOf (36, mode), 0.0f);   // the pad's default note is no longer used
            }

            expectEquals (Pads::noteText (36), juce::String ("36 C2"));
            expectEquals (Pads::noteText (38), juce::String ("38 D2"));
        }

        beginTest ("A+B: the two sounds of a hit don't choke each other, but do choke the previous hit");
        {
            ThunderheadProcessor processor;
            prepare (processor);
            const int b1 = Sounds::indexOf (0, Sounds::bankB);
            processor.samples.loadFileNow (0, temp["Long.wav"]);
            processor.samples.loadFileNow (b1, temp["Long.wav"]);
            setValue (processor, soundParamID (0, ParamID::padChoke), 1.0f);
            setValue (processor, soundParamID (b1, ParamID::padChoke), 1.0f);
            setValue (processor, ParamID::padBank, (float) PadBank::both);

            const auto out = render (processor, 4000, { hit (0, 0), hit (1000, 0) });
            expectWithinAbsoluteError (out.getSample (0, 500), 1.0f, 1.0e-4f);
            expectWithinAbsoluteError (out.getSample (0, 3000), 1.0f, 1.0e-4f);
            expectEquals (processor.getNumActiveVoices(), 2);
        }

        beginTest ("All Notes Off fades everything out");
        {
            ThunderheadProcessor processor;
            prepare (processor);
            processor.samples.loadFileNow (0, temp["Long.wav"]);

            const auto out = render (processor, 3000, { hit (0, 0), { 1000, juce::MidiMessage::allNotesOff (1) } });
            expectEquals (peak (out, 0, 1500), 0.0f);
            expectEquals (processor.getNumActiveVoices(), 0);
        }

        beginTest ("At most 32 voices; more hits take over the oldest");
        {
            ThunderheadProcessor processor;
            prepare (processor);
            processor.samples.loadFileNow (0, temp["Long.wav"]);
            setPadValue (processor, 0, ParamID::padVolume, -24.0f);

            std::vector<Event> hits;
            for (int i = 0; i < 100; ++i)
                hits.push_back (hit (i * 7, 0));

            const auto out = render (processor, 2000, hits);
            expectEquals (processor.getNumActiveVoices(), DrumEngine::numVoices);
            expectLessThan (peak (out, 0), 32.0f * 0.5f * juce::Decibels::decibelsToGain (-24.0f) + 1.0e-4f);
        }

        beginTest ("A sample replaced or cleared while playing keeps playing; new hits use the new one");
        {
            ThunderheadProcessor processor;
            prepare (processor);
            processor.samples.loadFileNow (0, temp["Long.wav"]);

            render (processor, 1000, { hit (0, 0) });
            processor.samples.loadFileNow (0, temp["Tone.wav"]);
            auto out = render (processor, 1000);
            expectWithinAbsoluteError (out.getSample (0, 500), 0.5f, 1.0e-6f);

            processor.samples.clearSound (0);
            out = render (processor, 1000);
            expectWithinAbsoluteError (out.getSample (0, 500), 0.5f, 1.0e-6f);

            // The playing sample isn't freed while it plays...
            processor.samples.releaseUnusedSamples();
            juce::Thread::sleep (1100);
            processor.samples.releaseUnusedSamples();
            expectEquals (processor.samples.getNumSamplesInMemory(), 1);

            // ...but once it's done
            render (processor, 48000);
            expectEquals (processor.getNumActiveVoices(), 0);
            processor.samples.releaseUnusedSamples();
            juce::Thread::sleep (1100);
            processor.samples.releaseUnusedSamples();
            expectEquals (processor.samples.getNumSamplesInMemory(), 0);
        }

        beginTest ("Outputs: a sound plays on its own output when that is on, otherwise on Main");
        {
            ThunderheadProcessor processor;
            prepare (processor);
            const int snareB = Sounds::indexOf (1, Sounds::bankB);
            processor.samples.loadFileNow (0, temp["Tone.wav"]);
            processor.samples.loadFileNow (1, temp["Tone.wav"]);
            processor.samples.loadFileNow (snareB, temp["Tone.wav"]);
            processor.samples.loadFileNow (2, temp["Tone.wav"]);
            setValue (processor, ParamID::padBank, (float) PadBank::both);
            setValue (processor, soundParamID (1, ParamID::padOutput), 2.0f);          // Out 3
            setValue (processor, soundParamID (snareB, ParamID::padOutput), 15.0f);    // Out 16
            setValue (processor, soundParamID (2, ParamID::padOutput), 4.0f);          // Out 5, which stays off

            // As the DAW does it: Out 3 and Out 16 switched on, Out 16 in mono
            auto layout = processor.getBusesLayout();
            expectEquals (layout.outputBuses.size(), (int) OutputBus::count);
            expectEquals (processor.getTotalNumOutputChannels(), 2);   // at first only Main is on
            layout.outputBuses.getReference (2)  = juce::AudioChannelSet::stereo();
            layout.outputBuses.getReference (15) = juce::AudioChannelSet::mono();
            expect (processor.setBusesLayout (layout));
            expectEquals (processor.getTotalNumOutputChannels(), 5);
            processor.prepareToPlay (testRate, 512);

            const auto kick = render (processor, 3000, { hit (100, 0) }, 512, 5);
            expectEquals (maxDifference (kick, 0, 100, tone, 0, 0, 2000), 0.0f);
            expectEquals (maxDifference (kick, 1, 100, tone, 0, 0, 2000), 0.0f);
            for (int ch = 2; ch < 5; ++ch)
                expectEquals (peak (kick, ch), 0.0f);

            const auto snare = render (processor, 3000, { hit (100, 1) }, 512, 5);
            for (int ch = 0; ch < 2; ++ch)
                expectEquals (peak (snare, ch), 0.0f);
            for (int ch = 2; ch < 5; ++ch)
                expectEquals (maxDifference (snare, ch, 100, tone, 0, 0, 2000), 0.0f);

            const auto hat = render (processor, 3000, { hit (100, 2) }, 512, 5);
            expectEquals (maxDifference (hat, 0, 100, tone, 0, 0, 2000), 0.0f);
            for (int ch = 2; ch < 5; ++ch)
                expectEquals (peak (hat, ch), 0.0f);

            // Gain is for all outputs
            setValue (processor, ParamID::gain, -6.0f);
            render (processor, 4800, {}, 512, 5);
            expectWithinAbsoluteError (peak (render (processor, 3000, { hit (0, 1) }, 512, 5), 2), peak (snare, 2) * 0.5012f, 1.0e-3f);
            setValue (processor, ParamID::gain, 0.0f);

            // Choke groups reach across outputs
            processor.samples.loadFileNow (0, temp["Long.wav"]);
            setPadValue (processor, 0, ParamID::padChoke, 1.0f);
            setPadValue (processor, 1, ParamID::padChoke, 1.0f);
            processor.prepareToPlay (testRate, 512);
            expectEquals (peak (render (processor, 3000, { hit (0, 0), hit (1000, 1) }, 512, 5), 0, 1300), 0.0f);

            // The main output can't be off, and surround isn't supported
            layout.outputBuses.getReference (0) = juce::AudioChannelSet::disabled();
            expect (! processor.checkBusesLayoutSupported (layout));
            layout.outputBuses.getReference (0) = juce::AudioChannelSet::stereo();
            layout.outputBuses.getReference (1) = juce::AudioChannelSet::create5point1();
            expect (! processor.checkBusesLayoutSupported (layout));
        }

        beginTest ("All 16 outputs on: every pad on a channel of its own");
        {
            ThunderheadProcessor processor;
            auto layout = processor.getBusesLayout();
            for (auto& bus : layout.outputBuses)
                bus = juce::AudioChannelSet::stereo();
            expect (processor.setBusesLayout (layout));
            processor.setRateAndBufferSizeDetails (testRate, 512);
            processor.prepareToPlay (testRate, 512);
            std::vector<Event> hits;

            for (int pad = 0; pad < Pads::count; ++pad)
            {
                processor.samples.loadFileNow (pad, temp["Tone.wav"]);
                setPadValue (processor, pad, ParamID::padOutput, (float) pad);
                hits.push_back (hit (pad * 10, pad));
            }

            const auto out = render (processor, 3000, hits, 512, 32);

            for (int ch = 0; ch < 32; ++ch)
            {
                expectEquals (maxDifference (out, ch, ch / 2 * 10, tone, 0, 0, 2000), 0.0f);
                expectEquals (peak (out, ch, 0, ch / 2 * 10 + 1), std::abs (tone.getSample (0, 0)));
            }
        }

        beginTest ("Gain scales the output");
        {
            ThunderheadProcessor processor;
            setValue (processor, ParamID::gain, -6.0f);
            prepare (processor);
            processor.samples.loadFileNow (0, temp["Long.wav"]);

            expectWithinAbsoluteError (render (processor, 1000, { hit (0, 0) }).getSample (0, 500),
                                       0.5f * juce::Decibels::decibelsToGain (-6.0f), 1.0e-5f);
        }

        beginTest ("Reported tail: the longest sample at its Tune");
        {
            ThunderheadProcessor processor;
            expectEquals (processor.getTailLengthSeconds(), 0.0);

            processor.samples.loadFileNow (0, temp["Long.wav"]);
            processor.samples.loadFileNow (1, temp["Tone.wav"]);
            expectWithinAbsoluteError (processor.getTailLengthSeconds(), 1.0, 1.0e-9);

            setPadValue (processor, 0, ParamID::padTune, -12.0f);
            expectWithinAbsoluteError (processor.getTailLengthSeconds(), 2.0, 1.0e-6);

            setPadValue (processor, 0, ParamID::padTune, 12.0f);
            expectWithinAbsoluteError (processor.getTailLengthSeconds(), 0.5, 1.0e-6);
        }
    }
};

static EngineTests engineTests;
