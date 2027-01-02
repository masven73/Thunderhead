# Thunderhead (JUCE)

[![Build](https://github.com/masven73/Thunderhead/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/masven73/Thunderhead/actions/workflows/build.yml)

A sample-based drum machine for Windows, as a VST3 plugin and a standalone app (with ASIO support).
16 pads, each holding two sounds (A and B): WAV, AIFF or FLAC files from your disk, each with its own volume,
pan, tune and choke group. Play the A sounds, the B sounds, or both layered, and save it all as a kit.
Load a whole folder as a kit in one go, or drop single samples onto the pads.
Sister project of [Northlight](https://github.com/masven73/Northlight), the synth.

![Thunderhead 1.1.0 with the Acoustic kit](docs/screenshot.png)

## Download
Ready-built versions for Windows (64-bit) are on the [Releases page](https://github.com/masven73/Thunderhead/releases).
Nothing else needs installing.

- **VST3:** unzip `Thunderhead-<version>-Windows-VST3.zip` and copy the `Thunderhead.vst3` folder to
  `C:\Program Files\Common Files\VST3\`, then rescan plugins in your DAW.
- **Standalone:** unzip `Thunderhead-<version>-Windows-Standalone.zip` and run `Thunderhead.exe`.
- **Starter kits:** extract `Thunderhead-<version>-Starter-Kits.zip` into `Documents\Thunderhead\Kits` (create the folder if it
  isn't there). The kits **Acoustic**, **Brushes** and **Electronic** then show up when you click **Kits** at the top of the window.
  Without them the pads start out empty, ready for your own samples.

The files aren't code-signed, so Windows SmartScreen may warn the first time you run the standalone
("More info" > "Run anyway").

To check that a download is complete and unchanged, run `Get-FileHash <file>.zip` in PowerShell and compare the number with
the file's line in `SHA256SUMS.txt` on the release page.

Download additional kits from [Dropbox](https://www.dropbox.com/scl/fo/wm31pniqaxtm7m5944vv8/ACpBZ1VHQX0SQsSBegcqFIE?rlkey=rqvhcgtwtq9vq85gobut5mbqb&dl=0).

## Controls

Drag the window's corner to make it bigger or smaller (70 to 200 %). Everything scales together, and a DAW project
reopens it at the same size.

### Header
- **Kit name**: shows the kit that is loaded (without one, the name of the samples' folder, or "Kits").
  Click it for a list of the kits in `Documents\Thunderhead\Kits` (subfolders become submenus). Loading one replaces
  the samples, settings and notes of all pads, and Pad Bank; the output Gain stays. Below the list:
  - **New Kit**: empties all pads, A and B, for a kit of your own: resets Volume, Pan, Tune and Choke Group, the notes to 36-51
    and Pad Bank to A. Gain and the outputs stay. Asks first if there are samples on the pads. Nothing on disk is touched.
  - **Open Kit...**: opens a kit file from anywhere on disk.
  - **Save Kit As...**: saves the pads as a kit file (`.thkit`). It stores where the samples are, not the audio.
    Samples in the kit's own folder (or below it) are found again when that folder is moved as a whole.
- **<** and **>**: the previous and next kit of the list, going around at the ends. With no kit loaded, **>** starts
  at the first one and **<** at the last.
- **Load Folder...**: puts the audio files of a folder (WAV, AIFF, FLAC; not from subfolders) on the pads
  in name order, pad 1 first. Numbers sort naturally ("2 Snare" before "10 Crash"). Pads left over are cleared;
  a folder with more than 16 files fills all 16 pads with the first 16. The folder's name is shown
  in place of the kit's. With Pad Bank on B (or editing B in A+B) the files become the B sounds.
- **Pad Bank**: **A**, **B** or **A+B** (default A). Sets whether the pads play their A sounds, their B sounds,
  or both at once. Saved with the project and the kit.

### Pads
A 4x4 grid with pad 1 at the bottom left, as on hardware drum machines.
Each pad shows its number, its MIDI note and the name of the sample (two in A+B), and lights up when it is hit (by MIDI or a click).

- **Click** a pad to play it and show its controls on the right.
- **Drop** an audio file onto a pad to load it there, or drop a folder onto any pad to load it as a kit.
- **Right-click** a pad for Load Sample... and Clear.

Pads play on any MIDI channel, and show the note that plays them. Without a kit that is 36-51: pad 1 = 36,
pad 2 = 37, and so on. A kit can bring its own note for every sound, for example the General MIDI ones with the
kick on 36 and the snare on 38. Pad Bank decides whether a pad's note plays its
A sound, its B sound or both. In a kit the B sounds can also have notes of their own, which always play the B sound,
whatever Pad Bank says; the selected pad shows it on the right when its B sound is chosen. Notes are saved with the project. Loading a folder goes back to 36-51.

Notes are shown as number and name, such as **36 C2**, counting middle C (60) as C4. Some programs call that
note C1; the number is the same everywhere.

Velocity sets the level. Hits are one-shot: the sample always plays to its end, note-off is ignored.
Up to 32 sounds play at once (a hit in A+B can take two); past that the oldest one makes room.

A pad whose file can't be found (moved, deleted, or a project opened on another computer) shows
**Missing** in red. The path is kept, so saving the project doesn't lose it, and the sample comes back
once the file is where it was. Samples longer than 60 s are cut off at 60 s.

### Pad
Controls for the pad clicked last. Volume, Pan and Tune are taken when the pad is hit,
so turning them changes the next hit, not one that is already sounding.
The controls are for the sound that Pad Bank plays. In A+B, choose **A** or **B** next to the pad's name.
- **Load... / Clear**: load a file as this sound, or empty it.
- **Volume**: -inf to +6 dB (default 0 dB).
- **Pan**: L 100 to R 100 (default centre). Turning one way lowers the other side; the centre leaves both at full level.
- **Tune**: -24 to +24 semitones (default 0). Like a turntable: higher also plays the sample faster and shorter.
  Samples at other sample rates than the session's play at their normal speed and pitch.
- **Choke Group**: Off or 1-8 (default Off). A hit silences every sound in the same group, itself included,
  with a 5 ms fade. The two sounds of one A+B hit never silence each other. Typical use: put the closed and open hi-hat in group 1, so the closed one cuts off the open one.

- **Output**: Main or Out 2-16 (default Main). Sends the sound to an output of its own, see below. Taken when the pad is hit.

### Separate outputs in a DAW
Besides its main output, the plugin has 15 more (all stereo), so a drum can have its own mixer channel with its own EQ and effects:
1. Switch on the outputs you want in the DAW. In Cubase: the small output button on the instrument, in the VST Instruments rack
   or in the Inspector of its track. Every output gets its own channel in the MixConsole.
2. Choose the output for the pad with the **Output** menu. The A and B sound of a pad can go to different outputs.

A sound sent to an output that is off plays on Main, so nothing goes silent by mistake. Choke groups work across outputs.
The outputs are saved with the project but not in kits, so your mixer setup stays when you change kits.
The standalone app has one output, so the menu is greyed out there.

### Output
- **Gain**: -36 to +6 dB (default 0 dB), for the whole drum machine, on all outputs.

## Starter kits
`Tools/make_starter_kits.py` makes three kits from sample packs released under CC0 (free to use and share):

- **Acoustic**: drum kit and percussion, from Virtuosity Drums (clap from VCSL).
- **Brushes**: a kit played with brushes, from Swirly Drums. Pads 13-16 have no B sound.
- **Electronic**: an Arturia DrumBrute Impact, sampled by BREADMACHINE.

They come ready-made with each release (see Download). The samples aren't in this repository. To make the kits yourself, the script downloads them, except the DrumBrute pack: get `DRUMBRUTE IMPACT.zip`
from [its page](https://breadmachine.itch.io/samples-drumbrute-impact) first and put it in the download folder.
It needs [uv](https://docs.astral.sh/uv/):

    uv run Tools/make_starter_kits.py "<download folder>" "<Documents>/Thunderhead/Kits"

The kits, their samples (about 18 MB) and a credits file can be moved or shared as one folder.

## Boss DR-660 kits
`Tools/make_dr660_kits.py` makes the 32 factory kits of the Boss DR-660 from a folder with its samples and
`DR660_kits.csv` (neither is included here). It needs Python 3:

    python Tools/make_dr660_kits.py "<samples folder>" "<Documents>/Thunderhead/Kits"

The pads are laid out as on the machine, with the kick at the bottom left. The DR-660 numbers its pads from the top,
so its pad 13 is Thunderhead's pad 1. Banks and MIDI notes are the machine's own; the notes mostly follow
General MIDI (kick 36, snare 38). The machine's own levels, tunings and pans aren't documented, so the kits
won't sound identical to it. The 23 sounds per kit that the DR-660 only plays over MIDI are left out.

## Packing kits with their samples
`Tools/pack_kits.py` puts kits and all samples they use into one zip file. To install it, extract the zip into
`Documents\Thunderhead\Kits`. It needs Python 3.9 or later:

    python Tools/pack_kits.py "My Kits" "My Kits.zip" "<Documents>/Thunderhead/Kits/My *.thkit"

Only share samples whose licence allows it: the starter kits are fine, the DR-660's aren't.

## Kits about equally loud
`Tools/level_kits.py` sets all kits in a folder to about the same loudness, so stepping through them doesn't jump in volume.
It plays a test beat with every kit (`Thunderhead_Tests.exe --measure`, see Tests) and moves the Volume of all its sounds by the
same amount: to -18 LUFS, or softer where the peaks would reach 0 dBFS. Add `--dry-run` to only see what would change:

    python Tools/level_kits.py bin/Release/Tests/Thunderhead_Tests.exe "<Documents>/Thunderhead/Kits"

Run it after making kits with the scripts above, which don't level them.

## Files
| File | What it does |
|---|---|
| `Source/Parameters.h` | Pad count and notes, A/B sounds, outputs, parameter IDs, menu lists |
| `Source/PluginProcessor.*` | Parameters, audio entry point, plugin state (parameters + sample paths) |
| `Source/DSP/DrumEngine.*` | MIDI to pad hits, voice allocation, choke groups |
| `Source/DSP/PadVoice.h` | Plays one hit: resampling (Tune, sample rate), gain, fade-out |
| `Source/Samples/Sample.h` | One loaded audio file |
| `Source/Samples/SampleBank.*` | Loads files (in the background), folders, saved paths; hands samples to the audio thread |
| `Source/Samples/Kit.*` | Kit files: saving, loading, putting a kit on the pads |
| `Source/GUI/PluginEditor.*` | The window |
| `Source/GUI/PadButton.*` | One pad: drawing, clicks, drag and drop, right-click menu |
| `Source/GUI/KitMenu.*` | The Kits button and its menu |
| `Source/GUI/ButtonRow.*` | Joined buttons of which one is on (Pad Bank, A/B) |
| `Source/GUI/Knob.*`, `Menu.*` | Knob and drop-down menu that can switch to another pad's parameter |
| `Source/GUI/DarkLookAndFeel.h` | Colours and knob drawing |
| `Tests/` | Unit tests |
| `Resources/` | The app icon (`Thunderhead.ico`), built into the standalone .exe by `Thunderhead.rc`, and `MakeIcon.ps1`, which draws it |
| `CMakeLists.txt`, `.github/workflows/build.yml` | The automatic build on GitHub |
| `ROADMAP.md` | Plans for future versions |
| `docs/` | The screenshot and a preview of the icon |
| `Tools/make_dr660_kits.py` | Makes the Boss DR-660 kits |
| `Tools/make_starter_kits.py` | Makes the starter kits from CC0 sample packs |
| `Tools/level_kits.py` | Sets kits to about the same loudness |
| `Tools/pack_kits.py` | Packs kits and their samples into one zip |

## Building
1. Install Visual Studio 2026 with "Desktop development with C++".
2. Open `Thunderhead.slnx`, choose Debug/Release x64 and build.
   Set `Thunderhead_Standalone` as the startup project to test directly.

From the command line (Developer PowerShell for VS 2026):

    msbuild Thunderhead.slnx /m /p:Configuration=Release /p:Platform=x64

JUCE (9.0.6) is included in the `JUCE` folder, so nothing else needs downloading.

GitHub builds every push to `main` too (`.github/workflows/build.yml`, with CMake), runs the tests and pluginval, and
keeps the plugin and the app as zips for 14 days: Actions > the run > Artifacts. Pushing a version tag such as `v1.0.0` makes
a draft release with the zips and their checksums. The same build on your own PC (output in `build/`):

    cmake -B build
    cmake --build build --config Release

## Tests
The solution also builds `bin/<Config>/Tests/Thunderhead_Tests.exe`. Run it after a change: it checks loading
samples (formats, folders, missing and broken files, background loading, saved paths, freeing replaced samples),
the drum engine (notes, timing, velocity, Volume/Pan/Tune, sample-rate conversion, choke groups, voice limit,
Pad Bank, samples replaced while playing, Gain, reported tail), kit files and the plugin state. "ALL TESTS PASSED" and exit code 0
means everything passed. Pass a category to run only part of it: `Thunderhead_Tests.exe Engine`
(or `Samples`, `State`, `Kits`, `Tools`).

The same program has two tools for comparing kits. `<kit>` is a `.thkit` file or the name of a kit in `Documents\Thunderhead\Kits`:

    Thunderhead_Tests.exe --render <kit> <midi file|beat|pads> <out.wav> [paramID=value ...]
    Thunderhead_Tests.exe --measure <kit or folder> [out.csv]

- **--render** plays a MIDI file through a kit into a WAV file. Instead of a MIDI file, `beat` plays a 4-bar test beat
  and `pads` plays pads 1-16 after each other. Parameters can be changed, such as `padBank=1` (B) or `pad1Volume=-6`.
- **--measure** plays both through a kit, or all kits in a folder, and lists their loudness (LUFS) and highest peak (dBFS).
  It doesn't change the kits.

## Output
- `bin/<Config>/Standalone/Thunderhead.exe`
- `bin/<Config>/VST3/Thunderhead.vst3/`: copy the whole folder to `C:\Program Files\Common Files\VST3\`

Release builds link the C++ runtime in (`/MT`, set in `Thunderhead.props`), so they run on any 64-bit
Windows PC without the Visual C++ Redistributable. Debug builds still use the runtime DLLs.

## Version history

**1.1.0**
- Separate outputs: every sound can go to one of 16 outputs, each a mixer channel of its own in the DAW.
- New Kit, in the kit menu: empties all pads to start a kit of your own.
- The version number is shown in the window's header.
- Projects and kits from 1.0.0 sound the same.

**1.0.0**: first release.

## ASIO (standalone)
Options > Audio/MIDI Settings > Audio device type: ASIO, then pick your driver.

## Contributing
Bug reports and pull requests are welcome: see [CONTRIBUTING.md](CONTRIBUTING.md).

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
