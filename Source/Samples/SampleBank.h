#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_data_structures/juce_data_structures.h>
#include <juce_events/juce_events.h>
#include "Parameters.h"
#include "Samples/Sample.h"

//==============================================================================
// The sample on each pad: loads audio files (in the background or right away), remembers their paths
// for the plugin state, and hands the loaded audio to the audio thread without locks.
//
// Threads:
// - Everything except getSample() is for the message thread (or another non-audio thread). It may lock,
//   allocate and read files.
// - getSample() is for the audio thread: one atomic load. Voices keep a Sample::Ptr while they play.
// - Replaced samples stay in a pool until nothing uses them, then the message thread frees them
//   (releaseUnusedSamples(), run by a timer), so the audio thread never frees memory.
//
// Listeners (ChangeListener) hear about every change: a pad starting or finishing a load, cleared, ...
class SampleBank : public juce::ChangeBroadcaster,
                   private juce::Timer
{
public:
    enum class Status
    {
        empty,     // no file on the pad
        loading,   // background load running
        loaded,    // ready to play
        missing,   // the file doesn't exist (moved, deleted, project from another computer)
        failed     // the file exists but isn't readable audio
    };

    SampleBank();
    ~SampleBank() override;

    //==============================================================================
    // Loading (message thread)

    // Loads in the background. The pad keeps playing its old sample until the new one is ready.
    void loadFile (int pad, const juce::File& file);

    // Loads right away and waits for it. True if the file loaded.
    bool loadFileNow (int pad, const juce::File& file);

    // Puts the folder's audio files on the pads in name order (in the background), starting at pad 1,
    // and clears the pads left over. Returns how many files went onto pads; 0 = no audio files,
    // and then nothing changes.
    int loadFolder (const juce::File& folder);

    void clearPad (int pad);
    void clearAll();

    // Waits for background loads to finish. False if they took longer than the timeout.
    bool waitUntilLoaded (int timeoutMilliseconds) const;

    //==============================================================================
    // What is on the pads (message thread)

    juce::File getFile (int pad) const;          // also for missing/failed files; File() when empty
    Status getStatus (int pad) const;
    juce::String getSampleName (int pad) const;  // file name without extension, "" when empty

    // Length of the loaded sample, 0 when none. Lock-free, so any thread may ask.
    double getLengthSeconds (int pad) const noexcept { return lengths[(size_t) pad].load(); }

    // Where the folder/file choosers start
    juce::File getLastFolder() const;
    void setLastFolder (const juce::File& folder);

    // Files the bank loads: WAV, AIFF and FLAC
    static bool isAudioFile (const juce::File& file);
    static juce::String getFilePatterns()       { return "*.wav;*.aif;*.aiff;*.flac"; }
    static juce::Array<juce::File> findAudioFiles (const juce::File& folder);   // sorted by name

    // Longer files are cut off at this length
    static constexpr double maxLengthSeconds = 60.0;

    //==============================================================================
    // Plugin state: the file paths (not the audio). Restoring loads the files right away,
    // so a host can render straight after loading a project.
    static inline const juce::Identifier stateType { "SAMPLES" };
    juce::ValueTree toValueTree() const;
    void restoreFromValueTree (const juce::ValueTree& tree);

    //==============================================================================
    // Frees replaced samples that no voice has used for a second. Runs on a timer; public for the tests.
    void releaseUnusedSamples();
    int getNumSamplesInMemory() const;   // loaded + replaced but not yet freed

    //==============================================================================
    // Audio thread: the sample on a pad, or nullptr. Take a Sample::Ptr to it straight away
    // (within the same processBlock) to keep it alive while playing.
    Sample* getSample (int pad) const noexcept
    {
        return current[(size_t) pad].load (std::memory_order_acquire);
    }

private:
    struct Slot
    {
        juce::File file;
        Status status = Status::empty;
        juce::uint32 generation = 0;   // bumped by every change, so an older background load can't overwrite it
    };

    struct PoolEntry
    {
        Sample::Ptr sample;
        juce::uint32 unusedSince = 0;   // ms counter when it was first seen unused, 0 = in use
    };

    Sample::Ptr readFile (const juce::File& file) const;
    void setSlot (int pad, const juce::File& file, Status status, Sample::Ptr sample);   // caller holds lock
    void timerCallback() override { releaseUnusedSamples(); }

    static constexpr juce::uint32 releaseDelayMs = 1000;

    mutable juce::CriticalSection lock;   // guards slots, pool and lastFolder; never taken on the audio thread
    std::array<Slot, Pads::count> slots;
    std::array<std::atomic<Sample*>, Pads::count> current {};
    std::array<std::atomic<double>, Pads::count> lengths {};   // seconds, of the samples in current
    std::vector<PoolEntry> pool;
    juce::File lastFolder;

    mutable juce::AudioFormatManager formats;   // only read after the constructor, so safe from both threads
    std::atomic<int> pendingLoads { 0 };

    // Last member: destroyed first, which waits for a running load to finish before the rest goes
    std::unique_ptr<juce::ThreadPool> loader;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SampleBank)
};
