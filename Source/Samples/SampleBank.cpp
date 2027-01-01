#include "Samples/SampleBank.h"

namespace
{
    const juce::Identifier padType      { "PAD" };
    const juce::Identifier padProperty  { "pad" };    // pad number, 1..16
    const juce::Identifier bankProperty { "bank" };   // "B", or left out for A
    const juce::Identifier pathProperty { "path" };
    const juce::Identifier kitProperty  { "kit" };
    const juce::Identifier notesProperty { "notes" };  // all 32 notes, "49 57 53 ..."; left out when they're the default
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
    setNotes (getDefaultNotes());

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
void SampleBank::loadFile (int sound, const juce::File& file)
{
    jassert (sound >= 0 && sound < Sounds::count);
    juce::uint32 generation = 0;

    {
        const juce::ScopedLock sl (lock);
        auto& slot = slots[(size_t) sound];
        generation = ++slot.generation;
        slot.file = file;
        slot.status = Status::loading;   // the old sample keeps playing until the new one is ready
    }

    ++pendingLoads;
    sendChangeMessage();

    loader->addJob ([this, sound, file, generation]
    {
        const bool exists = file.existsAsFile();
        auto sample = exists ? readFile (file) : nullptr;

        {
            const juce::ScopedLock sl (lock);

            // Skip if the pad changed since (another file, cleared, state restored)
            if (slots[(size_t) sound].generation == generation)
                setSlot (sound, file, sample != nullptr ? Status::loaded : (exists ? Status::failed : Status::missing), sample);
        }

        --pendingLoads;
        sendChangeMessage();
    });
}

bool SampleBank::loadFileNow (int sound, const juce::File& file)
{
    jassert (sound >= 0 && sound < Sounds::count);
    const bool exists = file.existsAsFile();
    auto sample = exists ? readFile (file) : nullptr;

    {
        const juce::ScopedLock sl (lock);
        ++slots[(size_t) sound].generation;
        setSlot (sound, file, sample != nullptr ? Status::loaded : (exists ? Status::failed : Status::missing), sample);
    }

    sendChangeMessage();
    return sample != nullptr;
}

int SampleBank::loadFolder (const juce::File& folder, int bank)
{
    const auto files = findAudioFiles (folder);

    if (files.isEmpty())
        return 0;

    setLastFolder (folder);
    setKitName ({});
    setNotes (getDefaultNotes());

    for (int pad = 0; pad < Pads::count; ++pad)
    {
        const int sound = Sounds::indexOf (pad, bank);

        if (pad < files.size())
            loadFile (sound, files[pad]);
        else
            clearSound (sound);
    }

    return juce::jmin (files.size(), Pads::count);
}

void SampleBank::clearSound (int sound)
{
    jassert (sound >= 0 && sound < Sounds::count);

    {
        const juce::ScopedLock sl (lock);
        ++slots[(size_t) sound].generation;
        setSlot (sound, {}, Status::empty, nullptr);
    }

    sendChangeMessage();
}

void SampleBank::clearAll()
{
    for (int sound = 0; sound < Sounds::count; ++sound)
        clearSound (sound);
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
juce::File SampleBank::getFile (int sound) const
{
    const juce::ScopedLock sl (lock);
    return slots[(size_t) sound].file;
}

SampleBank::Status SampleBank::getStatus (int sound) const
{
    const juce::ScopedLock sl (lock);
    return slots[(size_t) sound].status;
}

juce::String SampleBank::getSampleName (int sound) const
{
    const juce::ScopedLock sl (lock);
    return slots[(size_t) sound].file.getFileNameWithoutExtension();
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

juce::String SampleBank::getKitName() const
{
    const juce::ScopedLock sl (lock);
    return kitName;
}

void SampleBank::setKitName (const juce::String& name)
{
    {
        const juce::ScopedLock sl (lock);
        kitName = name;
    }

    sendChangeMessage();
}

SampleBank::Notes SampleBank::getDefaultNotes()
{
    Notes result;

    for (int sound = 0; sound < Sounds::count; ++sound)
        result[(size_t) sound] = Pads::defaultNote (Sounds::padOf (sound));

    return result;
}

void SampleBank::setNotes (const Notes& newNotes)
{
    const auto defaults = getDefaultNotes();

    for (size_t i = 0; i < newNotes.size(); ++i)
        notes[i].store (juce::isPositiveAndBelow (newNotes[i], 128) ? newNotes[i] : defaults[i], std::memory_order_relaxed);

    sendChangeMessage();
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

    if (kitName.isNotEmpty())
        tree.setProperty (kitProperty, kitName, nullptr);

    juce::StringArray noteTexts;
    bool isDefault = true;

    for (int sound = 0; sound < Sounds::count; ++sound)
    {
        noteTexts.add (juce::String (getNote (sound)));
        isDefault = isDefault && getNote (sound) == Pads::defaultNote (Sounds::padOf (sound));
    }

    if (! isDefault)
        tree.setProperty (notesProperty, noteTexts.joinIntoString (" "), nullptr);

    // Missing and unreadable files too, so saving a project on a computer without the samples keeps them
    for (int sound = 0; sound < Sounds::count; ++sound)
    {
        const auto& file = slots[(size_t) sound].file;

        if (file != juce::File())
        {
            juce::ValueTree padTree (padType);
            padTree.setProperty (padProperty, Sounds::padOf (sound) + 1, nullptr);

            if (Sounds::bankOf (sound) == Sounds::bankB)   // no bank = A
                padTree.setProperty (bankProperty, Sounds::bankName (Sounds::bankB), nullptr);

            padTree.setProperty (pathProperty, file.getFullPathName(), nullptr);
            tree.appendChild (padTree, nullptr);
        }
    }

    return tree;
}

void SampleBank::restoreFromValueTree (const juce::ValueTree& tree)
{
    setLastFolder (fileFromPath (tree.getProperty (lastFolderProperty).toString()));
    setKitName (tree.getProperty (kitProperty).toString());

    auto newNotes = getDefaultNotes();
    const auto noteTexts = juce::StringArray::fromTokens (tree.getProperty (notesProperty).toString(), false);

    if (noteTexts.size() == Sounds::count)
        for (int sound = 0; sound < Sounds::count; ++sound)
            newNotes[(size_t) sound] = noteTexts[sound].getIntValue();

    setNotes (newNotes);

    std::array<juce::File, Sounds::count> files;

    for (const auto& padTree : tree)
    {
        const int pad = (int) padTree.getProperty (padProperty) - 1;
        const int bank = padTree.getProperty (bankProperty).toString() == Sounds::bankName (Sounds::bankB) ? Sounds::bankB
                                                                                                        : Sounds::bankA;
        if (pad >= 0 && pad < Pads::count)
            files[(size_t) Sounds::indexOf (pad, bank)] = fileFromPath (padTree.getProperty (pathProperty).toString());
    }

    for (int sound = 0; sound < Sounds::count; ++sound)
    {
        const auto& file = files[(size_t) sound];

        if (file != juce::File())
            loadFileNow (sound, file);   // a missing file keeps its path, shown as missing
        else
            clearSound (sound);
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

void SampleBank::setSlot (int sound, const juce::File& file, Status status, Sample::Ptr sample)
{
    auto& slot = slots[(size_t) sound];
    slot.file = file;
    slot.status = status;

    // The pool keeps the sample alive; the one it replaces stays there until releaseUnusedSamples() frees it
    if (sample != nullptr)
        pool.push_back ({ sample, 0 });

    lengths[(size_t) sound].store (sample != nullptr ? sample->getLengthSeconds() : 0.0);
    current[(size_t) sound].store (sample.get(), std::memory_order_release);
}
