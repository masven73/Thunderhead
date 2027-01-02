# Thunderhead

Sample-based JUCE drum machine (VST3 + standalone) for Windows. Developed with a Visual Studio solution;
`CMakeLists.txt` is for the automatic build on GitHub (see Building).
Sister project of Northlight (same layout, conventions and look). README.md has the user-facing guide and the file overview.

## Code structure

- `Source/Parameters.h`: pad count and default notes (`Pads::`), every parameter ID (`ParamID::`),
  per-pad IDs built with `padParamID (pad, ParamID::padVolume)` = "pad1Volume", and menu lists (`ChokeGroup`, `PadBank`).
  Each pad has an A and a B sound (`Sounds::`, index 0..31 = A sounds, then B sounds). Per-sound IDs come from
  `soundParamID (sound, ...)`: "pad1Volume" for A, "pad1BVolume" for B. `SampleBank` and the voices use the sound index.
  Always use these, never string literals or bare menu indices.
- `Source/PluginProcessor`: parameter layout, the audio entry point, plugin state (APVTS state + a `SAMPLES` child with the paths).
- `Source/Samples/`: `Sample` (one loaded file, immutable, reference counted) and `SampleBank` (per-pad samples,
  background loading on a 1-thread `ThreadPool`, folder loading, saved paths, status per sound) and `Kit` (`.thkit` files:
  all samples, notes, per-sound settings and Pad Bank; a new per-sound parameter must be added there too.
  Gain and the Output menus are left out on purpose: they belong to the project's mixer and stay when kits change).
- `Source/DSP/`: `DrumEngine` (MIDI → pad hits, A/B/A+B, 32 voices, choke groups, sample-accurate events) and `PadVoice`
  (one-shot playback with Hermite resampling for Tune and sample-rate conversion, 5 ms fade-out for choke/steal).
- Outputs (`OutputBus` in `Parameters.h`): 16 stereo buses, all but Main off until the host switches them on.
  `PluginProcessor::getOutputs()` gives the engine the channels of each, and Main's for those that are off. Never change their number or order.
- `Source/GUI/`: the editor and its components (`PadButton`, `KitMenu`, `ButtonRow`, `Knob`, `Menu`, `DarkLookAndFeel`).
  `Knob`/`Menu` have `attachTo()` so the pad panel can switch to the selected pad's parameters.
  The editor lays everything out at a fixed design size on a canvas component and scales the canvas to the window
  (resizable, fixed aspect ratio; the scale is the `editorScale` property of the plugin state, never in kits).
  Add new controls to `canvas`, not to the editor itself.
- `Resources/`: the app icon. Change the drawing in `MakeIcon.ps1` and run it
  (`powershell -ExecutionPolicy Bypass -File Resources\MakeIcon.ps1`); it writes `Thunderhead.ico`, `docs/icon.png` and
  `Source/GUI/AppIcon.h` (the editor header and title bar), which are never edited by hand.

Conventions:
- One class per `.h`/`.cpp` pair, named after the class. Header-only only for small or per-sample code.
- Includes are written from `Source/`: `#include "DSP/DrumEngine.h"`.
- A reusable GUI part or DSP block gets its own file instead of growing the editor or engine.
- New source files must be added to both `Thunderhead.vcxproj` (ItemGroup "Project source")
  and `Thunderhead.vcxproj.filters` (with the matching DSP/Samples/GUI filter).

## Audio thread (real-time) rules

Everything reached from `processBlock` (engine, voices) runs on the audio thread. There:
- no memory allocation, no locks, no file I/O or logging, no waiting on or calling into the GUI;
- allocate and size everything in `prepareToPlay` / `prepare`;
- read parameters through the cached `std::atomic<float>*` pointers; smooth anything that would click.

Samples cross threads like this (keep it that way):
- `SampleBank` loads files off the audio thread and publishes a `Sample*` per pad through an atomic.
  The audio thread only calls `SampleBank::getNote()` (an atomic per sound, set by kits, saved in `SAMPLES`)
  and `getSample()`, and takes a `Sample::Ptr` right away (atomic increment).
- Replaced samples stay in the bank's pool until no voice holds them and they've been off the pads for 1 s;
  `releaseUnusedSamples()` frees them on the message thread. The audio thread must never drop the last reference.
- Everything else in `SampleBank` locks and is for the message thread only.

The GUI changes sound only through parameters (APVTS attachments) and `SampleBank`'s load/clear calls,
never by touching DSP objects. Clicked pads go through `keyboardState` as MIDI notes.
Async GUI callbacks (file choosers, popup menus) use `SafePointer`. Follow the existing JUCE code style
(space before parentheses, braces on their own line, `JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR` in classes).

## Rules that keep DAW projects working

- Never rename a parameter ID or reorder menu choices: projects store IDs and indices.
  New choices go at the end of their list, in the enum and the names list.
- Never change the plugin code ("Thdr") or manufacturer code ("Msvn", shared with Northlight) in `Thunderhead.props`.
- New parameters should default to "off" (e.g. depth/mix 0) so existing projects sound unchanged.
- Version hints: everything in the first release (1.0.0) has hint 1. After it is tagged, new parameters get hint 2
  in `ParameterID { id, 2 }` (3 after the next release, and so on); existing ones keep their hint.
- Version number: `JucePlugin_Version`, `JucePlugin_VersionString` and `JucePlugin_VersionCode`
  (0xMMmmpp) in `Thunderhead.props`. Bump all three with the first new feature after a release, so the window shows which build
  is loaded; tag the commit `vX.Y.Z` when the user makes the release. Currently 1.1.0, not released yet (latest release: 1.0.0). Pushing the tag makes the workflow create a draft GitHub release with the zips (the tag must match
  the version, or the build stops); then write the notes (`gh release edit vX.Y.Z --notes-file ...`) and publish it
  (`--draft=false`) when the user says so. Add `Starter kits.zip` from the user's `Documents\Thunderhead\Kit Packages` to the release by hand as
  `Thunderhead-X.Y.Z-Starter-Kits.zip`, and its line to `SHA256SUMS.txt`. Never the DR-660, 99Sounds or R-8 kits.
- `getTailLengthSeconds()` must cover the longest possible sound after the last note (now: the longest sample at its Tune).
- The `SAMPLES` state stores absolute paths; missing files must keep their path (saved again unchanged).

## Adding a parameter

1. `ParamID` constant in `Parameters.h` (plus an enum + names if it's a menu). Per-pad: a suffix used with `padParamID()`.
2. Add it to `createParameterLayout()` in `PluginProcessor.cpp` (per-pad ones in the pad loop/group).
3. Read it where it's used: fetch its pointer once with `getRawParameter (state, ...)` (in `Parameters.h`),
   e.g. in the `DrumEngine` constructor.
4. Add its control in `GUI/PluginEditor` (per-pad: attach it in `selectPad()`) and update the README's section for that panel.

## Building

MSBuild from VS 2026 (also the VS Code tasks in `.vscode/tasks.json`):

    "C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe" Thunderhead.slnx /m /p:Configuration=Debug /p:Platform=x64 /v:minimal /nologo

Build after every change and keep it free of warnings. The standalone app must be closed before
building, or linking the .exe fails. Output: `bin\<Config>\Standalone\Thunderhead.exe` and `bin\<Config>\VST3\`.

CMake build (output in `build/`, not in git):
- `CMakeLists.txt` takes the source files from `Source/` and `Tests/` by folder, and reads plugin name, codes, version, JUCE
  modules and `JUCE_*` flags from `Thunderhead.props`. Change those in the props file only.
- Locally: `cmake -B build`, then `cmake --build build --config Release` (cmake.exe is in
  `C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\`).
- `.github/workflows/build.yml` builds, tests and runs pluginval on Windows on each push to main (not for changes to only
  docs or `Tools/`), pull requests, tags `v*` and runs started by hand. After a push, check that run (`gh run list`, `gh run view --log-failed`).
  The repository is public since 1.0.0 (2027-01-01).
- `JUCE/` is JUCE 9.0.6 as released, minus `examples/`, `docs/`, the top-level text files except LICENSE.md, and `extras/` other
  than `extras/Build` (which JUCE's CMake needs). Same copy as Northlight's. Don't edit files in it.

## Unit tests

`Thunderhead_Tests.vcxproj` builds `bin\<Config>\Tests\Thunderhead_Tests.exe`, a console app using `juce::UnitTest`
that links the same Thunderhead library as the plugin. Tests live in `Tests/`, one file per area:
- `SampleBankTests.cpp` (category Samples): formats, stereo/other rates, missing and unreadable files, background loading,
  newest request wins, folder order/filtering, Load Folder, saved paths round-trip, freeing replaced samples.
- `EngineTests.cpp` (Engine): exact playback, sample-accurate timing, note mapping, velocity, Volume/Pan/Tune,
  sample-rate conversion, mono output, separate outputs, choke groups (no click), All Notes Off, 32-voice limit,
  samples replaced/cleared while playing, Gain, reported tail.
- `StateTests.cpp` (State): parameters and sample paths round-trip, missing files survive save/load, the window's scale and limits, bad data ignored.
- `KitTests.cpp` (Kits): kit files round-trip, next/previous kit, relative paths, missing samples, bad files. With the environment variable
  `THUNDERHEAD_KITS` set to a folder, also loads and plays every kit in it (run after changing `Tools/make_dr660_kits.py` or `Tools/make_starter_kits.py`).
- `RenderToolTests.cpp` (Tools): the loudness measurement against the BS.1770 reference values, and the tools below.
- `RenderTool.cpp` is not a test: `--render <kit> <midi file|beat|pads> <out.wav> [paramID=value ...]` plays a kit into a 48 kHz WAV, and
  `--measure <kit or folder> [out.csv]` lists kits' loudness (`Loudness.h`, LUFS) and peaks. Kits aim at -18 LUFS for the beat with
  peaks below 0 dBFS (the user's decision, 2027-01-01): run `Tools/level_kits.py` after making or changing kits, before packing them.
- `TestHelpers.h`: temp folders, writing test WAV/AIFF/FLAC files, parameter setters, `render()` with hits at
  sample positions, and measurements (first sound, end, peak, jumps/clicks, differences).

Tests write their samples into a temp folder (`TempFolder`), never into the user's folders.

Run them (Debug, so assertions are on) after every change; exit code 0 and "ALL TESTS PASSED" = pass:

    bin\Debug\Tests\Thunderhead_Tests.exe              (or a category: Samples, Engine, State, Kits, Tools)

New DSP blocks get their own tests in `Tests/`; new test files go in `Thunderhead_Tests.vcxproj`.
A failing test is a finding: fix the code (or ask the user about sound/level decisions), don't loosen the test to pass.

## Testing with pluginval

After each feature, run pluginval on the Release VST3 and fix anything it reports:

    & "$env:USERPROFILE\Tools\pluginval.exe" --strictness-level 10 --validate-in-process --output-dir "bin\pluginval" "bin\Release\VST3\Thunderhead.vst3"

Exit code 0 and "SUCCESS" at the end means it passed; the reports land in `bin\pluginval\` (not in git).
pluginval is at `%USERPROFILE%\Tools\pluginval.exe`, outside the repo. If it's missing, ask the user to install it.

## Working with the user

- Commit and push only when asked. `.vscode/` is in `.gitignore`; keep it out of git.
- `ROADMAP.md` holds the plans for future versions. Remove an entry when it is built.
- Keep README.md in step with features (one section per panel, knob ranges).
