#include "Samples/SampleBank.h"

namespace
{
    const juce::Identifier padType      { "PAD" };
    const juce::Identifier padProperty  { "pad" };    // pad number, 1..16
    const juce::Identifier pathProperty { "path" };
    const juce::Identifier lastFolderProperty { "lastFolder" };

    // A stored path, or File() if it isn't a usable absolute path (File asserts on relative ones)
    juce::File fileFromPath (const juce::String& path)
    {
        return juce::File::isAbsolutePath (path) ? juce::File (path) : juce::File();
    }
}

SampleBank::SampleBank()
{
    formats.registerBasicFormats();

    loader = std::make_unique<juce::ThreadPool> (juce::ThreadPoolOptions {}
                                                     .withThreadName ("Thunderhead sample loader")
                                                     .withNumberOfThreads (1));
    startTimer (1000);
}

SampleBank::~SampleBank()
{
    stopTimer();
    loader.reset();   // waits for a running load, drops queued ones

    for (auto& c : current)
        c.store (nullptr);
}

//==============================================================================
void SampleBank::loadFile (int pad, const juce::File& file)
{
    jassert (pad >= 0 && pad < Pads::count);
    juce::uint32 generation = 0;

    {
        const juce::ScopedLock sl (lock);
        auto& slot = slots[(size_t) pad];
        generation = ++slot.generation;
        slot.file = file;
        slot.status = Status::loading;   // the old sample keeps playing until the new one is ready
    }

    ++pendingLoads;
    sendChangeMessage();

    loader->addJob ([this, pad, file, generation]
    {
        const bool exists = file.existsAsFile();
        auto sample = exists ? readFile (file) : nullptr;

        {
            const juce::ScopedLock sl (lock);

            // Skip if the pad changed since (another file, cleared, state restored)
            if (slots[(size_t) pad].generation == generation)
                setSlot (pad, file, sample != nullptr ? Status::loaded : (exists ? Status::failed : Status::missing), sample);
        }

        --pendingLoads;
        sendChangeMessage();
    });
}

bool SampleBank::loadFileNow (int pad, const juce::File& file)
{
    jassert (pad >= 0 && pad < Pads::count);
    const bool exists = file.existsAsFile();
    auto sample = exists ? readFile (file) : nullptr;

    {
        const juce::ScopedLock sl (lock);
        ++slots[(size_t) pad].generation;
        setSlot (pad, file, sample != nullptr ? Status::loaded : (exists ? Status::failed : Status::missing), sample);
    }

    sendChangeMessage();
    return sample != nullptr;
}

int SampleBank::loadFolder (const juce::File& folder)
{
    const auto files = findAudioFiles (folder);

    if (files.isEmpty())
        return 0;

    setLastFolder (folder);

    for (int pad = 0; pad < Pads::count; ++pad)
    {
        if (pad < files.size())
            loadFile (pad, files[pad]);
        else
            clearPad (pad);
    }

    return juce::jmin (files.size(), Pads::count);
}

void SampleBank::clearPad (int pad)
{
    jassert (pad >= 0 && pad < Pads::count);

    {
        const juce::ScopedLock sl (lock);
        ++slots[(size_t) pad].generation;
        setSlot (pad, {}, Status::empty, nullptr);
    }

    sendChangeMessage();
}

void SampleBank::clearAll()
{
    for (int pad = 0; pad < Pads::count; ++pad)
        clearPad (pad);
}

bool SampleBank::waitUntilLoaded (int timeoutMilliseconds) const
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMilliseconds;

    while (pendingLoads.load() > 0)
    {
        if (juce::Time::getMillisecondCounter() >= end)
            return false;

        juce::Thread::sleep (2);
    }

    return true;
}

//==============================================================================
juce::File SampleBank::getFile (int pad) const
{
    const juce::ScopedLock sl (lock);
    return slots[(size_t) pad].file;
}

SampleBank::Status SampleBank::getStatus (int pad) const
{
    const juce::ScopedLock sl (lock);
    return slots[(size_t) pad].status;
}

juce::String SampleBank::getSampleName (int pad) const
{
    const juce::ScopedLock sl (lock);
    return slots[(size_t) pad].file.getFileNameWithoutExtension();
}

juce::File SampleBank::getLastFolder() const
{
    const juce::ScopedLock sl (lock);
    return lastFolder;
}

void SampleBank::setLastFolder (const juce::File& folder)
{
    const juce::ScopedLock sl (lock);
    lastFolder = folder;
}

bool SampleBank::isAudioFile (const juce::File& file)
{
    return file.hasFileExtension ("wav;aif;aiff;flac");
}

juce::Array<juce::File> SampleBank::findAudioFiles (const juce::File& folder)
{
    juce::Array<juce::File> files;

    if (! folder.isDirectory())
        return files;

    for (const auto& entry : juce::RangedDirectoryIterator (folder, false, "*", juce::File::findFiles))
    {
        const auto& file = entry.getFile();

        // Skip hidden files, e.g. the "._Kick.wav" files macOS leaves on USB sticks
        if (isAudioFile (file) && ! file.getFileName().startsWithChar ('.'))
            files.add (file);
    }

    // "Kick 2" before "Kick 10"
    struct NaturalOrder
    {
        static int compareElements (const juce::File& a, const juce::File& b)
        {
            return a.getFileName().compareNatural (b.getFileName());
        }
    };

    NaturalOrder order;
    files.sort (order);
    return files;
}

//==============================================================================
juce::ValueTree SampleBank::toValueTree() const
{
    juce::ValueTree tree (stateType);
    const juce::ScopedLock sl (lock);

    if (lastFolder != juce::File())
        tree.setProperty (lastFolderProperty, lastFolder.getFullPathName(), nullptr);

    // Missing and unreadable files too, so saving a project on a computer without the samples keeps them
    for (int pad = 0; pad < Pads::count; ++pad)
    {
        const auto& file = slots[(size_t) pad].file;

        if (file != juce::File())
        {
            juce::ValueTree padTree (padType);
            padTree.setProperty (padProperty, pad + 1, nullptr);
            padTree.setProperty (pathProperty, file.getFullPathName(), nullptr);
            tree.appendChild (padTree, nullptr);
        }
    }

    return tree;
}

void SampleBank::restoreFromValueTree (const juce::ValueTree& tree)
{
    setLastFolder (fileFromPath (tree.getProperty (lastFolderProperty).toString()));

    for (int pad = 0; pad < Pads::count; ++pad)
    {
        const auto padTree = tree.getChildWithProperty (padProperty, pad + 1);
        const auto file = fileFromPath (padTree.getProperty (pathProperty).toString());

        if (file != juce::File())
            loadFileNow (pad, file);   // a missing file keeps its path, shown as missing
        else
            clearPad (pad);
    }
}

//==============================================================================
void SampleBank::releaseUnusedSamples()
{
    const juce::ScopedLock sl (lock);
    const auto now = juce::jmax ((juce::uint32) 1, juce::Time::getMillisecondCounter());

    auto isOnPad = [this] (const Sample* sample)
    {
        for (const auto& c : current)
            if (c.load() == sample)
                return true;

        return false;
    };

    // A voice takes its reference within microseconds of reading the pad, so a sample that has been
    // off the pads and unreferenced for a whole second can't be picked up by the audio thread any more.
    for (auto it = pool.begin(); it != pool.end();)
    {
        const bool inUse = isOnPad (it->sample.get()) || it->sample->getReferenceCount() > 1;

        if (inUse)
            it->unusedSince = 0;
        else if (it->unusedSince == 0)
            it->unusedSince = now;
        else if (now - it->unusedSince >= releaseDelayMs)
        {
            it = pool.erase (it);   // frees it: the pool held the last reference
            continue;
        }

        ++it;
    }
}

int SampleBank::getNumSamplesInMemory() const
{
    const juce::ScopedLock sl (lock);
    return (int) pool.size();
}

//==============================================================================
Sample::Ptr SampleBank::readFile (const juce::File& file) const
{
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

    if (reader == nullptr || reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0)
        return nullptr;

    const auto maxLength = (juce::int64) (reader->sampleRate * maxLengthSeconds);
    const auto length = (int) juce::jmin (reader->lengthInSamples, maxLength);
    const int channels = reader->numChannels > 1 ? 2 : 1;   // surround files: the first two channels

    juce::AudioBuffer<float> audio (channels, length);

    if (! reader->read (&audio, 0, length, 0, true, channels > 1))
        return nullptr;

    return new Sample (std::move (audio), reader->sampleRate, file.getFileNameWithoutExtension());
}

void SampleBank::setSlot (int pad, const juce::File& file, Status status, Sample::Ptr sample)
{
    auto& slot = slots[(size_t) pad];
    slot.file = file;
    slot.status = status;

    // The pool keeps the sample alive; the one it replaces stays there until releaseUnusedSamples() frees it
    if (sample != nullptr)
        pool.push_back ({ sample, 0 });

    lengths[(size_t) pad].store (sample != nullptr ? sample->getLengthSeconds() : 0.0);
    current[(size_t) pad].store (sample.get(), std::memory_order_release);
}
