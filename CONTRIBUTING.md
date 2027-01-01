# Contributing to Thunderhead

Thanks for helping. Bug reports, ideas, fixes and new features are all welcome.

## Reporting a bug

Open an [issue](https://github.com/masven73/Thunderhead/issues) and include:
- Thunderhead's version (in the name of the zip you downloaded) and whether you use the VST3 or the standalone app;
- your Windows version and your DAW;
- what you did, what you expected, and what happened instead.

## Before you start

[ROADMAP.md](ROADMAP.md) lists what is planned. For anything bigger than a small fix (a new control or effect), please open
an issue first to talk about it, so your work fits the plan.

## Building and testing

The [README](README.md#building) explains how to build with Visual Studio. Before opening a pull request:
- the build has no compiler warnings;
- the unit tests pass: run `Thunderhead_Tests` (a Debug build, so JUCE's assertions are on). It ends with "ALL TESTS PASSED";
- if you changed how it sounds, try it by ear in the standalone app or a DAW.

Each pull request is built and tested automatically on Windows. For a first pull request, a maintainer starts that build by hand.

## Rules that keep existing projects and kits working

Users' DAW projects store parameter IDs and menu positions. Breaking them changes the sound of songs people have already made, so:
- **Never rename a parameter ID** (`ParamID::` in `Source/Parameters.h`) and never reorder menu choices.
  New menu choices go at the end of their list, in both the enum and the names list.
- **New parameters default to "off"** (a depth or mix of 0, for example), so existing projects and kits sound unchanged.
- **Version hint:** a new parameter gets the hint of the next release in `juce::ParameterID { id, hint }`. Everything in 1.0.0 has
  hint 1, so parameters for the release after it get 2. Existing parameters keep theirs.
- **New per-sound settings** must also be saved in kit files (`Source/Samples/Kit.cpp`), with a default for kits that don't have them.
- **Effects that ring on** (reverb and the like) must be counted in `getTailLengthSeconds()`, or DAWs cut the tail off.

## Samples and kits

There are no samples in this repository. Kits offered for release must be made only from samples that may be shared freely,
such as CC0, with a link to where they come from and their licence. Samples of commercial drum machines or paid libraries can't be accepted.

## Code

- Code that runs on the audio thread (everything reached from `processBlock`: engine and voices) must not allocate memory, lock, log,
  touch files or call into the GUI. Read parameters through the cached atomic pointers, and smooth changes that would click.
- The GUI changes the sound only through parameters and `SampleBank`'s load/clear calls, never by calling DSP code directly.
- Follow the existing JUCE style: a space before parentheses, braces on their own line, `JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR` in classes.
- One class per `.h`/`.cpp` pair, named after the class; includes are written from `Source/` (`#include "DSP/DrumEngine.h"`).
- New source files: add them to `Thunderhead.vcxproj` and `Thunderhead.vcxproj.filters` (Visual Studio does this
  for you with Add > Existing Item). CMake finds them by itself.
- New DSP blocks get their own tests in `Tests/` (and in `Thunderhead_Tests.vcxproj`).
