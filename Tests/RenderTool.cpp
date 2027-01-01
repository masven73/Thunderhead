// Tools for listening to kits and comparing them, run from the command line:
//
//   Thunderhead_Tests.exe --render <kit> <midi file|beat|pads> <out.wav> [paramID=value ...]
//       Plays a MIDI file through a kit into a WAV file (48 kHz, 24-bit stereo, the whole file plus 2 s).
//       Instead of a MIDI file: "beat" (a 4-bar test beat) or "pads" (pads 1-16, one a second).
//       paramID=value pairs change parameters afterwards, in real values (dB, menu index, ...).
//
//   Thunderhead_Tests.exe --measure <kit or folder> [out.csv]
//       Plays "beat" and "pads" through the kit, or every kit in the folder, and lists how loud they are (LUFS)
//       and their highest peak (dBFS). Nothing is changed in the kits.
//
// <kit>: a .thkit file, or the name of a kit in Documents\Thunderhead\Kits.

#include "RenderTool.h"
#include "Loudness.h"
#include "Samples/Kit.h"
#include "TestHelpers.h"

#include <iomanip>

namespace
{
    constexpr double renderRate  = Loudness::renderRate;
    constexpr int    blockSize   = 512;
    constexpr int    drumChannel = 10;

    juce::File getFile (const juce::String& path)
    {
        return juce::File::getCurrentWorkingDirectory().getChildFile (path);
    }

    juce::File findKit (const juce::String& nameOrPath)
    {
        const auto file = getFile (nameOrPath);
        return file.hasFileExtension (Kit::fileExtension) ? file : Kit::getKitsFolder().getChildFile (nameOrPath + Kit::fileExtension);
    }

    // Starts playback again with the kit in place, so Gain starts at its value instead of gliding there
    void prepare (ThunderheadProcessor& processor)
    {
        processor.releaseResources();
        processor.setRateAndBufferSizeDetails (renderRate, blockSize);
        processor.prepareToPlay (renderRate, blockSize);
    }

    void addHit (juce::MidiMessageSequence& events, const SampleBank& bank, int pad, double time, int velocity)
    {
        events.addEvent (juce::MidiMessage::noteOn (drumChannel, bank.getNote (Sounds::indexOf (pad - 1, Sounds::bankA)),
                                                    (juce::uint8) velocity), time);
    }

    double getPeakDb (const juce::AudioBuffer<float>& audio)
    {
        return (double) juce::Decibels::gainToDecibels (audio.getMagnitude (0, audio.getNumSamples()));
    }

    bool readMidiFile (const juce::File& file, juce::MidiMessageSequence& events)
    {
        juce::MidiFile midiFile;
        juce::FileInputStream stream (file);

        if (! stream.openedOk() || ! midiFile.readFrom (stream))
            return false;

        midiFile.convertTimestampTicksToSeconds();

        for (int t = 0; t < midiFile.getNumTracks(); ++t)
            events.addSequence (*midiFile.getTrack (t), 0.0);

        return true;
    }

    bool writeWav (const juce::File& file, const juce::AudioBuffer<float>& audio)
    {
        file.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream (file.createOutputStream());
        auto writer = stream != nullptr ? wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}
                                                                           .withSampleRate (renderRate)
                                                                           .withNumChannels (audio.getNumChannels())
                                                                           .withBitsPerSample (24))
                                        : nullptr;

        return writer != nullptr && writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
    }
}

//==============================================================================
juce::String RenderTool::loadKit (ThunderheadProcessor& processor, const juce::File& kitFile)
{
    const auto kit = Kit::load (kitFile);

    if (! kit.has_value())
        return "can't read the kit " + kitFile.getFullPathName();

    kit->apply (processor.apvts, processor.samples);

    if (! processor.samples.waitUntilLoaded (30000))
        return "the samples take too long to load";

    for (int sound = 0; sound < Sounds::count; ++sound)
    {
        const auto status = processor.samples.getStatus (sound);

        if (status == SampleBank::Status::missing || status == SampleBank::Status::failed)
            return "can't read the sample " + processor.samples.getFile (sound).getFullPathName();
    }

    return {};
}

juce::MidiMessageSequence RenderTool::makeBeat (const SampleBank& bank)
{
    enum { kick = 1, snare = 2, closedHat = 7, openHat = 8, tom1 = 9, tom2 = 10, tom3 = 11, tom4 = 12, crash = 13 };   // pads

    juce::MidiMessageSequence events;
    constexpr double eighth = 60.0 / 100.0 / 2.0;   // 100 BPM

    auto hit = [&] (int pad, int bar, double eighths, int velocity)
    {
        addHit (events, bank, pad, (bar * 8 + eighths) * eighth, velocity);
    };

    for (int bar = 0; bar < 4; ++bar)
    {
        const bool fill = bar == 3;   // the last half bar

        hit (kick, bar, 0, 110);
        hit (kick, bar, 3, 90);
        hit (snare, bar, 2, 110);

        if (! fill)
        {
            hit (kick, bar, 4, 110);
            hit (snare, bar, 6, 110);
        }

        for (int i = 0; i < (fill ? 4 : 7); ++i)
            hit (closedHat, bar, i, i % 2 == 0 ? 90 : 70);

        if (! fill)
            hit (openHat, bar, 7, 90);
    }

    hit (crash, 0, 0, 100);

    for (int i = 0; i < 8; ++i)
        hit (i < 2 ? tom1 : i < 4 ? tom2 : i < 6 ? tom3 : tom4, 3, 4 + i * 0.5, 100);

    events.sort();
    return events;
}

juce::MidiMessageSequence RenderTool::makePads (const SampleBank& bank)
{
    juce::MidiMessageSequence events;

    for (int pad = 1; pad <= Pads::count; ++pad)
        addHit (events, bank, pad, pad - 1.0, 100);

    return events;
}

juce::AudioBuffer<float> RenderTool::play (ThunderheadProcessor& processor, const juce::MidiMessageSequence& events)
{
    prepare (processor);

    const int totalSamples = juce::roundToInt ((events.getEndTime() + 2.0) * renderRate);
    juce::AudioBuffer<float> output (2, totalSamples), block (2, blockSize);
    int next = 0;

    for (int done = 0; done < totalSamples; done += blockSize)
    {
        const int n = juce::jmin (blockSize, totalSamples - done);
        block.setSize (2, n, false, false, true);

        juce::MidiBuffer midi;

        for (; next < events.getNumEvents(); ++next)
        {
            const auto& message = events.getEventPointer (next)->message;
            const int position = juce::roundToInt (message.getTimeStamp() * renderRate) - done;

            if (position >= n)
                break;

            if (! message.isMetaEvent() && ! message.isSysEx())
                midi.addEvent (message, juce::jmax (0, position));
        }

        processor.processBlock (block, midi);

        for (int ch = 0; ch < 2; ++ch)
            output.copyFrom (ch, done, block, ch, 0, n);
    }

    return output;
}

//==============================================================================
int RenderTool::render (const juce::StringArray& args)
{
    if (args.size() < 3)
    {
        std::cout << "usage: --render <kit> <midi file|beat|pads> <out.wav> [paramID=value ...]" << std::endl;
        return 2;
    }

    ThunderheadProcessor processor;

    if (const auto problem = loadKit (processor, findKit (args[0])); problem.isNotEmpty())
    {
        std::cout << problem << std::endl;
        return 2;
    }

    for (int i = 3; i < args.size(); ++i)
    {
        const auto id = args[i].upToFirstOccurrenceOf ("=", false, false);

        if (! args[i].containsChar ('=') || processor.apvts.getParameter (id) == nullptr)
        {
            std::cout << "no parameter " << id << std::endl;
            return 2;
        }

        TestHelpers::setValue (processor, id, args[i].fromFirstOccurrenceOf ("=", false, false).getFloatValue());
    }

    juce::MidiMessageSequence events;

    if (args[1] == "beat")
        events = makeBeat (processor.samples);
    else if (args[1] == "pads")
        events = makePads (processor.samples);
    else if (! readMidiFile (getFile (args[1]), events))
    {
        std::cout << "can't read the MIDI file " << args[1] << std::endl;
        return 2;
    }

    const auto audio = play (processor, events);
    const auto outFile = getFile (args[2]);

    if (! writeWav (outFile, audio))
    {
        std::cout << "can't write " << args[2] << std::endl;
        return 2;
    }

    const double peak = getPeakDb (audio);
    std::cout << "wrote " << outFile.getFullPathName() << " (" << juce::String (audio.getNumSamples() / renderRate, 1) << " s, "
              << juce::String (Loudness::measure (audio), 1) << " LUFS, peak " << juce::String (peak, 1) << " dBFS"
              << (peak > 0.0 ? ", CLIPPED in the file" : "") << ")" << std::endl;
    return 0;
}

int RenderTool::measure (const juce::StringArray& args)
{
    if (args.isEmpty())
    {
        std::cout << "usage: --measure <kit or folder> [out.csv]" << std::endl;
        return 2;
    }

    juce::Array<juce::File> files;

    if (const auto folder = getFile (args[0]); folder.isDirectory())
        files = folder.findChildFiles (juce::File::findFiles, true, "*" + juce::String (Kit::fileExtension));
    else
        files.add (findKit (args[0]));

    files.sort();

    if (files.isEmpty())
    {
        std::cout << "no kits in " << args[0] << std::endl;
        return 2;
    }

    juce::String csv ("kit,beat LUFS,beat peak dBFS,pads LUFS,pads peak dBFS\n");
    std::cout << std::left << std::setw (32) << "kit" << std::right << std::setw (10) << "beat LUFS" << std::setw (10) << "peak"
              << std::setw (12) << "pads LUFS" << std::setw (10) << "peak" << std::endl;

    ThunderheadProcessor processor;
    int result = 0;

    for (const auto& file : files)
    {
        const auto name = file.getFileNameWithoutExtension();

        if (const auto problem = loadKit (processor, file); problem.isNotEmpty())
        {
            std::cout << name << ": " << problem << std::endl;
            result = 2;
            continue;
        }

        const auto beat = play (processor, makeBeat (processor.samples));
        const auto pads = play (processor, makePads (processor.samples));
        const juce::String numbers[] { juce::String (Loudness::measure (beat), 1), juce::String (getPeakDb (beat), 1),
                                       juce::String (Loudness::measure (pads), 1), juce::String (getPeakDb (pads), 1) };

        std::cout << std::left << std::setw (32) << name << std::right << std::setw (10) << numbers[0] << std::setw (10) << numbers[1]
                  << std::setw (12) << numbers[2] << std::setw (10) << numbers[3] << std::endl;

        csv << name.quoted() << "," << numbers[0] << "," << numbers[1] << "," << numbers[2] << "," << numbers[3] << "\n";
    }

    if (args.size() > 1 && ! getFile (args[1]).replaceWithText (csv))
    {
        std::cout << "can't write " << args[1] << std::endl;
        return 2;
    }

    return result;
}
