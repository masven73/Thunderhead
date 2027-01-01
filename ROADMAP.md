# Plans for future versions

Ideas for Thunderhead, roughly in the order they'd be built. Most can reuse code or experience from its sister project
[Northlight](https://github.com/masven73/Northlight), named in each entry. Nothing here is promised or has a date.

## Next

### Automatic builds and releases on GitHub
Build, run the unit tests and run pluginval on every push. Pushing a version tag makes a draft release with the
VST3 and standalone zips and their checksums.
- From Northlight: `.github/workflows/build.yml` and `CMakeLists.txt` (reads names, codes and version from the `.props` file).
- Also needed: the JUCE files that CMake uses, which this repository leaves out (`JUCE/CMakeLists.txt`,
  `JUCE/modules/CMakeLists.txt`, the remaining modules and `JUCE/extras/Build`).
- Windows only to begin with.
- The starter kits could be added to the release as a zip of their own. Never the DR-660, 99Sounds or R-8 samples.

### Render tool
`Thunderhead_Tests.exe --render <kit> <midi file> <out.wav>`: plays a MIDI file through a kit into a WAV file,
to compare kits, or one kit before and after a change.
- From Northlight: `Tests/RenderTool.*`.

### Kits about equally loud
Measure every kit with the render tool and set the levels so that stepping through the kits doesn't jump in volume.
Northlight's presets aim at about -16 LUFS, with peaks below 0 dBFS. The target for drums is still to be chosen, by ear.

## Sound

### Reverb with a send per sound
One room for the whole kit, with a Reverb knob per sound, so the snare can have it while the kick stays dry.
- From Northlight: `DSP/Effects/Reverb.*` as it is, and most of `Tests/ReverbTests.cpp`.
- New: the sends, and the reverb's own Size, Damping and level.
- `getTailLengthSeconds()` must include the reverb's tail.

### Drive and filter per sound
Soft saturation, and a low-, high- or band-pass filter with Cutoff and Resonance.
- From Northlight: `DSP/VoiceFilter.h` and `DSP/Svf.h`.
- The pad panel needs room for the new knobs.

### Delay
Perhaps later, as a second effect with its own send.
- From Northlight: `DSP/Effects/Delay.*`, which can follow the host's tempo.

## When the repository goes public

- From Northlight: `CONTRIBUTING.md`, the issue and pull request templates, and the README's Download section.
- A screenshot in the README and a preview picture for links to the repository.

## Perhaps later

- macOS and Linux builds: the code uses nothing Windows-only, but hasn't been built there.

## Rules for all of these

- New parameters default to "off", so existing projects and kits sound unchanged. New per-sound parameters also go in the kit files.
- On/off parameters: use Northlight's `SwitchParameter.h` instead of `juce::AudioParameterBool`, which can report a value
  between off and on to the host (pluginval then fails now and then).

## Left out on purpose

Northlight's chorus, arpeggiator, LFOs, unison and drift are made for a synth and don't fit a drum machine.
