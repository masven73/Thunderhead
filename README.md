# Thunderhead (JUCE)

A sample-based drum machine for Windows, as a VST3 plugin and a standalone app (with ASIO support).
16 pads, each playing a WAV, AIFF or FLAC file from your disk, with its own volume, pan, tune and choke group.
Load a whole folder as a kit in one go, or drop single samples onto the pads.
Sister project of [Northlight](https://github.com/masven73/Northlight), the synth.

## Controls

### Header
- **Load Folder...**: puts the audio files of a folder (WAV, AIFF, FLAC; not from subfolders) on the pads
  in name order, pad 1 first. Numbers sort naturally ("2 Snare" before "10 Crash"). Pads left over are cleared;
  a folder with more than 16 files fills all 16 pads with the first 16. The folder's path is shown next to the button.

### Pads
A 4x4 grid with pad 1 at the bottom left, as on hardware drum machines.
Each pad shows its number, its MIDI note and the sample's name, and lights up when it is hit (by MIDI or a click).

- **Click** a pad to play it and show its controls on the right.
- **Drop** an audio file onto a pad to load it there, or drop a folder onto any pad to load it as a kit.
- **Right-click** a pad for Load Sample... and Clear.

Pads play notes 36-51 (C1-D#2), on any MIDI channel: pad 1 = 36 (General MIDI kick), pad 2 = 37, and so on.
Velocity sets the level. Hits are one-shot: the sample always plays to its end, note-off is ignored.
Up to 32 hits sound at once; past that the oldest one makes room.

A pad whose file can't be found (moved, deleted, or a project opened on another computer) shows
**Missing** in red. The path is kept, so saving the project doesn't lose it, and the sample comes back
once the file is where it was. Samples longer than 60 s are cut off at 60 s.

### Pad
Controls for the pad clicked last. Volume, Pan and Tune are taken when the pad is hit,
so turning them changes the next hit, not one that is already sounding.
- **Load... / Clear**: load a file onto this pad, or empty it.
- **Volume**: -inf to +6 dB (default 0 dB).
- **Pan**: L 100 to R 100 (default centre). Turning one way lowers the other side; the centre leaves both at full level.
- **Tune**: -24 to +24 semitones (default 0). Like a turntable: higher also plays the sample faster and shorter.
  Samples at other sample rates than the session's play at their normal speed and pitch.
- **Choke Group**: Off or 1-8 (default Off). A hit silences every pad in the same group, itself included,
  with a 5 ms fade. Typical use: put the closed and open hi-hat in group 1, so the closed one cuts off the open one.

### Output
- **Gain**: -36 to +6 dB (default 0 dB), for the whole drum machine.

## Files
| File | What it does |
|---|---|
| `Source/Parameters.h` | Pad count and notes, parameter IDs, choke group list |
| `Source/PluginProcessor.*` | Parameters, audio entry point, plugin state (parameters + sample paths) |
| `Source/DSP/DrumEngine.*` | MIDI to pad hits, voice allocation, choke groups |
| `Source/DSP/PadVoice.h` | Plays one hit: resampling (Tune, sample rate), gain, fade-out |
| `Source/Samples/Sample.h` | One loaded audio file |
| `Source/Samples/SampleBank.*` | Loads files (in the background), folders, saved paths; hands samples to the audio thread |
| `Source/GUI/PluginEditor.*` | The window |
| `Source/GUI/PadButton.*` | One pad: drawing, clicks, drag and drop, right-click menu |
| `Source/GUI/Knob.*`, `Menu.*` | Knob and drop-down menu that can switch to another pad's parameter |
| `Source/GUI/DarkLookAndFeel.h` | Colours and knob drawing |
| `Tests/` | Unit tests |

## Building
1. Install Visual Studio 2026 with "Desktop development with C++".
2. Open `Thunderhead.slnx`, choose Debug/Release x64 and build.
   Set `Thunderhead_Standalone` as the startup project to test directly.

From the command line (Developer PowerShell for VS 2026):

    msbuild Thunderhead.slnx /m /p:Configuration=Release /p:Platform=x64

JUCE (9.0.6) is included in the `JUCE` folder, so nothing else needs downloading.

## Tests
The solution also builds `bin/<Config>/Tests/Thunderhead_Tests.exe`. Run it after a change: it checks loading
samples (formats, folders, missing and broken files, background loading, saved paths, freeing replaced samples),
the drum engine (notes, timing, velocity, Volume/Pan/Tune, sample-rate conversion, choke groups, voice limit,
samples replaced while playing, Gain, reported tail) and the plugin state. "ALL TESTS PASSED" and exit code 0
means everything passed. Pass a category to run only part of it: `Thunderhead_Tests.exe Engine`
(or `Samples`, `State`).

## Output
- `bin/<Config>/Standalone/Thunderhead.exe`
- `bin/<Config>/VST3/Thunderhead.vst3/`: copy the whole folder to `C:\Program Files\Common Files\VST3\`

Release builds link the C++ runtime in (`/MT`, set in `Thunderhead.props`), so they run on any 64-bit
Windows PC without the Visual C++ Redistributable. Debug builds still use the runtime DLLs.

## ASIO (standalone)
Options > Audio/MIDI Settings > Audio device type: ASIO, then pick your driver.

## License
Copyright (C) 2026 Mathias

Thunderhead is free software: you can redistribute it and/or modify it under the terms of the
GNU Affero General Public License as published by the Free Software Foundation, version 3 or (at your option)
any later version. It is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even
the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See [LICENSE](LICENSE) for the
full text.

Thunderhead is built with [JUCE](https://juce.com) (used under its AGPLv3 option; see `JUCE/LICENSE.md`)
and the Steinberg SDKs that come with it: the VST3 SDK (MIT licence) and the ASIO SDK (used under its GPLv3
option; see `JUCE/modules/juce_audio_devices/native/asio/LICENSE.txt`).
