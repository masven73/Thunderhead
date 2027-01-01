# /// script
# requires-python = ">=3.10"
# dependencies = ["numpy", "soundfile"]
# ///
"""Makes Thunderhead's starter kits (Acoustic, Brushes, Electronic) from sample packs released under CC0.

    uv run Tools/make_starter_kits.py <download folder> <output folder>

Downloads only the files it needs, from fixed versions of the packs, and keeps them in the download folder.
The DrumBrute pack has to be downloaded by hand first: get "DRUMBRUTE IMPACT.zip" from
https://breadmachine.itch.io/samples-drumbrute-impact and put it in the download folder.

Every sound becomes one FLAC file: its microphones are mixed, silence at the start is cut off and the end faded out.
The kits refer to their samples by relative path, so the output folder can be copied anywhere as a whole.
"""

import sys
import urllib.parse
import urllib.request
import zipfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from xml.etree import ElementTree

import numpy as np
import soundfile

VIRTUOSITY = "sfzinstruments/virtuosity_drums/9f04cf9a734527edfbb0a4eee1f674e45bbf71bc"
SWIRLY = "sfzinstruments/karoryfer.swirly-drums/c40dafe0011cb2e54c0c220ff0fa308a11fc60f5"
VCSL = "sgossner/VCSL/7f9e4b50cf48d03092cbcb8091c77bc67cd81409"
DRUMBRUTE_ZIP = "DRUMBRUTE IMPACT.zip"

HATS = 1                  # choke group
MAX_SECONDS = 7.0
MAX_LEAD_IN = 0.01        # seconds
PEAK_DB = -1.0            # of the loudest sound of a kit


# ---------------------------------------------------------------------------------------------- where sounds come from
# A source is a list of (file, gain): the microphones to mix. Gains are the packs' own default mixes.

def virtuosity(drum, name):
    return [(f"{VIRTUOSITY}/Samples/{mic}/{drum}/{mic}_{name}.flac", 1.0) for mic in ("kickmic", "snaremic", "oh")]


def virtuosity_perc(drum, name):
    return [(f"{VIRTUOSITY}/Samples/perc/close/{drum}/{name}_Close.wav", 1.0),
            (f"{VIRTUOSITY}/Samples/perc/oh/{drum}/{name}_Overhead.wav", 1.0)]


def swirly(drum, name, ambience=0.0, mics=(("", 1.0),)):
    files = [(f"{SWIRLY}/Samples/{drum}/{name}{mic}.wav", gain) for mic, gain in mics]
    return files + ([(f"{SWIRLY}/Samples/wet/{drum}/{name}{mic}.wav", gain * ambience) for mic, gain in mics] if ambience else [])


def drumbrute(path):
    return [(f"zip:DRUMBRUTE IMPACT/{path}.wav", 1.0)]


# ---------------------------------------------------------------------------------------------- the kits
# (bank, pad, MIDI note, name, source, peak in dB or None, tune, choke group)
# Peak None = keep the level it has next to the other None sounds of the kit (recorded in the same session).
# Cymbals, pedal hats and brushed toms were recorded too quiet to be heard next to kick and snare, so they have a peak.

SNARE_MICS = (("_top", 0.63), ("_btm", 0.79))

ACOUSTIC = [
    ("A", 1, 36, "Kick", virtuosity("kick", "kick_snon_vl4_rr1"), None, 0, 0),
    ("A", 2, 38, "Snare", virtuosity("snare", "snare_center_vl33"), None, 0, 0),
    ("A", 3, 44, "Hi-Hat Pedal", virtuosity("hh", "hh_pedal_vl3_rr1"), -15, 0, HATS),
    ("A", 4, 56, "Cowbell", virtuosity_perc("cowbell", "Cowbell1_Normal_v3_rr1"), -9, 0, 0),
    ("A", 5, 37, "Side Stick", virtuosity("snare", "snare_crossstick_vl14"), None, 0, 0),
    ("A", 6, 39, "Clap", [(f"{VCSL}/Idiophones/Struck Idiophones/Claps/Clap_rr1.wav", 1.0)], -6, 0, 0),
    ("A", 7, 42, "Hi-Hat Closed", virtuosity("hh", "hh_closed_vl4_rr1"), None, 0, HATS),
    ("A", 8, 46, "Hi-Hat Open", virtuosity("hh", "hh_open_vl4_rr1"), -7, 0, HATS),
    ("A", 9, 50, "High Tom", virtuosity("htom", "htom_center_vl15"), None, 3, 0),
    ("A", 10, 48, "High Tom", virtuosity("htom", "htom_center_vl15"), None, 0, 0),
    ("A", 11, 45, "Low Tom", virtuosity("ltom", "ltom_center_vl15"), None, 3, 0),
    ("A", 12, 41, "Low Tom", virtuosity("ltom", "ltom_center_vl15"), None, 0, 0),
    ("A", 13, 49, "Crash", virtuosity("crash", "crash_crash_vl3_rr1"), -8, 0, 0),
    ("A", 14, 57, "Crash Sizzle", virtuosity("crash", "crash_sizzle_vl3_rr1"), -8, 0, 0),
    ("A", 15, 53, "Ride Bell", virtuosity("ride", "ride_bell_vl3_rr1"), -11, 0, 0),
    ("A", 16, 51, "Ride", virtuosity("ride", "ride_ride_vl3_rr1"), -9, 0, 0),
    ("B", 1, 35, "Kick Dry", virtuosity("kick", "kick_snoff_vl4_rr1"), None, 0, 0),
    ("B", 2, 40, "Snare Rimshot", virtuosity("snare", "snare_rimshot_vl11"), None, 0, 0),
    ("B", 3, 54, "Tambourine", virtuosity_perc("tambourine", "Tamb1_Shake_rr1"), -9, 0, 0),
    ("B", 4, 75, "Claves", virtuosity_perc("claves", "Claves1_Hit_v3_rr1"), -9, 0, 0),
    ("B", 5, 60, "Bongo High", virtuosity_perc("bongoh", "BongoH_Hit1_v3_rr1"), -6, 0, 0),
    ("B", 6, 61, "Bongo Low", virtuosity_perc("bongol", "BongoL_Hit1_v3_rr1"), -6, 0, 0),
    ("B", 7, 62, "Conga Mute", virtuosity_perc("conga", "Conga_17_HitHM1_71_127_rr1"), -6, 0, 0),
    ("B", 8, 63, "Conga Open", virtuosity_perc("conga", "Conga_22_HitN_101_127_rr1"), -6, 0, 0),
    ("B", 9, 64, "Tumba", virtuosity_perc("tumba", "Tumba_24_HitN_101_127_rr1"), -6, 0, 0),
    ("B", 10, 65, "Timbale High", [(f"{VIRTUOSITY}/Samples/perc/oh/timbales/timb13_vl5_rr1.wav", 1.0)], -6, 0, 0),
    ("B", 11, 66, "Timbale Low", [(f"{VIRTUOSITY}/Samples/perc/oh/timbales/timb14_vl4_rr1.wav", 1.0)], -6, 0, 0),
    ("B", 12, 67, "Agogo High", virtuosity_perc("agogo", "Agogo_High_v3_rr1"), -9, 0, 0),
    ("B", 13, 68, "Agogo Low", virtuosity_perc("agogo", "Agogo_Low_v2_rr1"), -9, 0, 0),
    ("B", 14, 69, "Cabasa", virtuosity_perc("cabasa", "Cabasa1_Rub_v2_rr1"), -12, 0, 0),
    ("B", 15, 70, "Shaker", virtuosity_perc("shaker", "LShaker_Shake1D_rr1"), -12, 0, 0),
    ("B", 16, 58, "Vibraslap", virtuosity_perc("vibraslap", "Vibraslap1_1_Hit_71_127_rr1"), -9, 0, 0),
]

BRUSHES = [
    ("A", 1, 36, "Kick", swirly("marching_kick", "marching_kick_vl20_rr1", mics=(("_reso", 0.79), ("_beater", 0.55))), None, 0, 0),
    ("A", 2, 38, "Snare", swirly("snare_main", "snare_hit_vl11_rr1", 0.4, SNARE_MICS), None, 0, 0),
    ("A", 3, 44, "Hi-Hat Pedal", swirly("hat_foot", "hh_foot_vl8_rr1", 0.1), None, 0, HATS),
    ("A", 4, 56, "Cowbell", swirly("cowbell", "cowbell_vl8_rr1"), -9, 0, 0),
    ("A", 5, 37, "Snare Edge", swirly("snare_edge", "snare_edge_vl9_rr1", 0.4, SNARE_MICS), None, 0, 0),
    ("A", 6, 39, "Snare Dig", swirly("snare_dig", "snare_dig_vl10_rr1", 0.4, SNARE_MICS), -9, 0, 0),
    ("A", 7, 42, "Hi-Hat Closed", swirly("hat_closed", "hh_closed_vl11_rr1", 0.1), None, 0, HATS),
    ("A", 8, 46, "Hi-Hat Open", swirly("hat_open", "hh_open_vl13_rr1", 0.1), None, 0, HATS),
    ("A", 9, 50, "Tom 1", swirly("tom_vhi", "tom_vhi_vl8_rr1", 0.28), -9, 0, 0),
    ("A", 10, 48, "Tom 2", swirly("tom_mhi", "tom_mhi_vl9_rr1", 0.28), -8, 0, 0),
    ("A", 11, 45, "Tom 3", swirly("tom_mlow", "tom_mlow_vl11_rr1", 0.28), -8, 0, 0),
    ("A", 12, 41, "Floor Tom", swirly("tom_floor", "tom_floor_vl11_rr1", 0.28), -8, 0, 0),
    ("A", 13, 49, "Crash", swirly("crash", "crash_vl11_rr1", 0.31), -10, 0, 0),
    ("A", 14, 55, "Splash", swirly("splash", "splash_vl11_rr1", 0.31), -11, 0, 0),
    ("A", 15, 52, "China", swirly("china", "china_vl11_rr1", 0.31), -11, 0, 0),
    ("A", 16, 51, "Ride", swirly("ride", "ride_vl14_rr1", 0.31), -10, 0, 0),
    ("B", 1, 35, "Cajon Kick", swirly("cajon_kick", "cajon_kick_vl12_rr1", mics=(("_front", 0.1), ("_rear", 0.79))), -2, 0, 0),
    ("B", 2, 33, "Kick Buzz", swirly("kick_buzz", "buzz_kick_with_snare_buzz_vl10_rr1"), -6, 0, 0),
    ("B", 3, 54, "Hi-Hat Half Open", swirly("hat_half", "hh_half_vl8_rr1", 0.1), None, 0, HATS),
    ("B", 4, 75, "Hi-Hat Foot Splash", swirly("hat_footsplash", "hh_footsplash_vl6_rr1", 0.1), None, 0, HATS),
    ("B", 5, 60, "Bongo High", swirly("hbongo", "hbongo_vl9_rr1"), -6, 0, 0),
    ("B", 6, 61, "Bongo Low", swirly("lbongo", "lbongo_vl9_rr1"), -6, 0, 0),
    ("B", 7, 62, "Djembe", swirly("djembe", "djembe_vl11_rr1"), -6, 0, 0),
    ("B", 8, 63, "Darbouka", swirly("darbouka", "darbouka_vl11_rr1"), -6, 0, 0),
    ("B", 9, 47, "Tom Extra", swirly("tom_xmed", "tom_xmed_vl9_rr1", 0.28), -8, 0, 0),
    ("B", 10, 57, "Crash Broken", swirly("crash_broken", "crash_vl11_rr1", 0.31), -10, 0, 0),
    ("B", 11, 59, "Splash Broken", swirly("splash_broken", "splash_vl11_rr1", 0.31), -11, 0, 0),
    ("B", 12, 67, "Hi-Hat Tight", swirly("hat_tight", "hh_tight_vl13_rr1", 0.1), -13, 0, HATS),
    ("B", 13, 68, None, None, None, 0, 0),
    ("B", 14, 69, None, None, None, 0, 0),
    ("B", 15, 70, None, None, None, 0, 0),
    ("B", 16, 58, None, None, None, 0, 0),
]

ELECTRONIC = [
    ("A", 1, 36, "Kick", drumbrute("0 KICK/DBBD 02"), -1, 0, 0),
    ("A", 2, 38, "Snare", drumbrute("1 SNARE/DBSD 03"), -2, 0, 0),
    ("A", 3, 44, "Hi-Hat Short", drumbrute("3 HIGH HAT/DBHH 01"), -11, 0, HATS),
    ("A", 4, 56, "Cowbell", drumbrute("5 COWBELL/DBCW 02"), -9, 0, 0),
    ("A", 5, 37, "Snare Short", drumbrute("1 SNARE/DBSD 06"), -7, 0, 0),
    ("A", 6, 39, "Snare Bright", drumbrute("1 SNARE/DBSD 08"), -4, 0, 0),
    ("A", 7, 42, "Hi-Hat Closed", drumbrute("3 HIGH HAT/DBHH 02"), -9, 0, HATS),
    ("A", 8, 46, "Hi-Hat Open", drumbrute("3 HIGH HAT/DBHH 05"), -9, 0, HATS),
    ("A", 9, 50, "Tom High Short", drumbrute("4 TOM/DBTM 01"), -4, 2, 0),
    ("A", 10, 48, "Tom High", drumbrute("4 TOM/DBTM 03"), -4, 0, 0),
    ("A", 11, 45, "Tom Low Short", drumbrute("4 TOM/DBTM 02"), -4, 2, 0),
    ("A", 12, 41, "Tom Low", drumbrute("4 TOM/DBTM 04"), -4, 0, 0),
    ("A", 13, 49, "Cymbal Long", drumbrute("2 CYMBAL/DBCY 03"), -7, 0, 0),
    ("A", 14, 57, "Hi-Hat Long", drumbrute("3 HIGH HAT/DBHH 07"), -9, 0, 0),
    ("A", 15, 53, "Cymbal Short", drumbrute("2 CYMBAL/DBCY 02"), -9, 0, 0),
    ("A", 16, 51, "Cymbal Medium", drumbrute("2 CYMBAL/DBCY 05"), -9, 0, 0),
    ("B", 1, 35, "Kick Long", drumbrute("0 KICK/DBBD 03"), -1, 0, 0),
    ("B", 2, 40, "Snare Noise", drumbrute("1 SNARE/DBSD 05"), -3, 0, 0),
    ("B", 3, 54, "Kick Short", drumbrute("0 KICK/DBBD 01"), -1, 0, 0),
    ("B", 4, 75, "Cowbell Short", drumbrute("5 COWBELL/DBCW 01"), -9, 0, 0),
] + [("B", 4 + i, note, f"FM Drum {i}", drumbrute(f"6 FM DRUM/DBFM {i:02}"), -5, 0, 0)
     for i, note in zip(range(1, 11), (60, 61, 62, 63, 64, 65, 66, 67, 68, 69))] + [
    ("B", 15, 70, "Snare Tonal", drumbrute("1 SNARE/DBSD 04"), -4, 0, 0),
    ("B", 16, 58, "Hi-Hat Metal", drumbrute("3 HIGH HAT/DBHH 10"), -9, 0, 0),
]

KITS = {"Acoustic": ACOUSTIC, "Brushes": BRUSHES, "Electronic": ELECTRONIC}

CREDITS = """Thunderhead starter kits: where the samples come from
====================================================

All samples are released by their makers under CC0 1.0 Universal (public domain dedication):
https://creativecommons.org/publicdomain/zero/1.0/
You may use, change and share them freely, also commercially. Credit isn't required, but they deserve it.

Acoustic
  Virtuosity Drums, by Versilian Studios and Karoryfer Samples. Drums played by Austin McMahon.
  https://github.com/sfzinstruments/virtuosity_drums
  Clap: VCSL, the Versilian Community Sample Library, by Versilian Studios.
  https://github.com/sgossner/VCSL

Brushes
  Swirly Drums, by Karoryfer Samples.
  https://github.com/sfzinstruments/karoryfer.swirly-drums

Electronic
  Drumbrute Impact samples, by BREADMACHINE. Recorded from an Arturia DrumBrute Impact.
  https://breadmachine.itch.io/samples-drumbrute-impact

Changes: one hit chosen per sound, microphones mixed into one file, levels adjusted, start and end trimmed.
The makers aren't connected with Thunderhead.
"""


# ---------------------------------------------------------------------------------------------- making them

def local_file(downloads, source):
    return downloads / source


def download(downloads, source):
    target = local_file(downloads, source)
    if not target.is_file():
        target.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen("https://raw.githubusercontent.com/" + urllib.parse.quote(source), timeout=60) as response:
            data = response.read()
        partial = target.with_name(target.name + ".part")
        partial.write_bytes(data)
        partial.replace(target)


def read(downloads, source):
    if source.startswith("zip:"):
        with zipfile.ZipFile(downloads / DRUMBRUTE_ZIP) as pack, pack.open(source[4:]) as file:
            return soundfile.read(file, always_2d=True)
    return soundfile.read(local_file(downloads, source), always_2d=True)


def mix(downloads, sources):
    parts = [(read(downloads, name), gain) for name, gain in sources]
    rates = {rate for (_, rate), _ in parts}
    if len(rates) != 1:
        sys.exit(f"Different sample rates in {sources}")

    channels = max(audio.shape[1] for (audio, _), _ in parts)
    result = np.zeros((max(len(audio) for (audio, _), _ in parts), channels))
    for (audio, _), gain in parts:
        result[:len(audio)] += audio * gain   # a mono microphone goes to both sides

    return result, rates.pop()


def trim(audio, rate):
    """Starts 1 ms before the hit (slow attacks: at most MAX_LEAD_IN before it gets loud), and ends where it has faded by 60 dB (or at MAX_SECONDS) with a fade-out."""
    level = np.abs(audio).max(axis=1)
    peak = level.max()
    start = max(0, int(np.argmax(level > peak * 0.02)) - rate // 1000)
    latest = int(np.argmax(level > peak * 0.25)) - int(MAX_LEAD_IN * rate)
    cut_in = latest > start
    start = max(start, latest)
    end = min(len(audio), int(np.nonzero(level > peak * 0.001)[0][-1]) + 1, start + int(MAX_SECONDS * rate))
    audio = audio[start:end].copy()

    capped = end == start + int(MAX_SECONDS * rate)
    fade = min(len(audio) // 4, rate * 2 if capped else rate // 50)
    if cut_in:
        audio[:rate // 500] *= np.linspace(0, 1, rate // 500)[:, None]
    audio[-fade:] *= (0.5 + 0.5 * np.cos(np.linspace(0, np.pi, fade)))[:, None]
    return audio


def make_kit(name, sounds, downloads, output):
    folder = output / "Samples" / name
    folder.mkdir(parents=True, exist_ok=True)

    made = {}   # by name: two pads may share a sample
    for _, _, _, sound, source, peak, _, _ in sounds:
        if sound and sound not in made:
            audio, rate = mix(downloads, source)
            made[sound] = (trim(audio, rate), rate, peak)

    # One gain for everything recorded together, so the drums keep their balance
    together = [np.abs(audio).max() for audio, _, peak in made.values() if peak is None]
    common = 10 ** (PEAK_DB / 20) / max(together) if together else 1.0

    for sound, (audio, rate, peak) in made.items():
        audio = audio * (common if peak is None else 10 ** (peak / 20) / np.abs(audio).max())
        soundfile.write(folder / f"{sound}.flac", audio, rate, subtype="PCM_24")
        print(f"  {name:10} {sound:20} {len(audio) / rate:5.2f} s  peak {20 * np.log10(np.abs(audio).max()):6.1f} dB  {rate} Hz  {audio.shape[1]} ch")

    root = ElementTree.Element("THUNDERHEADKIT", version="1", bank="A")
    for bank, pad, note, sound, _, _, tune, choke in sounds:
        element = ElementTree.SubElement(root, "SOUND", pad=str(pad), bank=bank, note=str(note))
        if sound:
            for key, value in (("path", f"Samples\\{name}\\{sound}.flac"), ("volume", 0.0), ("pan", 0.0), ("tune", float(tune)), ("choke", choke)):
                element.set(key, str(value))
    ElementTree.indent(root)
    ElementTree.ElementTree(root).write(output / f"{name}.thkit", encoding="utf-8", xml_declaration=True)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)

    downloads, output = Path(sys.argv[1]), Path(sys.argv[2])
    if not (downloads / DRUMBRUTE_ZIP).is_file():
        sys.exit(f"Put {DRUMBRUTE_ZIP} in {downloads} first (see the top of this script)")

    for name, sounds in KITS.items():
        if len({note for _, _, note, *_ in sounds}) != 32 or len({(bank, pad) for bank, pad, *_ in sounds}) != 32:
            sys.exit(f"{name}: should have 32 sounds with their own notes")

    wanted = {file for sounds in KITS.values() for sound in sounds for file, _ in (sound[4] or []) if not file.startswith("zip:")}
    with ThreadPoolExecutor(8) as pool:
        list(pool.map(lambda file: download(downloads, file), sorted(wanted)))

    for name, sounds in KITS.items():
        make_kit(name, sounds, downloads, output)
    (output / "Starter Kits - Credits.txt").write_text(CREDITS, encoding="utf-8")


if __name__ == "__main__":
    main()
