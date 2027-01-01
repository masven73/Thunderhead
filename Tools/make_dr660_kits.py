"""Makes Thunderhead kits (.thkit) of the Boss DR-660 factory kits from DR660_kits.csv and its samples.

    python Tools/make_dr660_kits.py "D:/Free VSTi/DR660 Samples" "<Documents>/Thunderhead/Kits"

Samples, pads and MIDI notes come from the CSV. The 23 sounds per kit that the DR-660 only plays over MIDI are left out. The machine's levels, tunings and pans aren't
documented, so everything is neutral except the choices marked "Own choice" below.
"""

import csv
import re
import sys
from collections import defaultdict
from pathlib import Path
from xml.etree import ElementTree

OFF = 255
HI_HATS = range(167, 178)
GUIROS = (200, 201)
HI_HAT_GROUP, GUIRO_GROUP, BASS_GROUP = 1, 2, 3

LAYERED_KITS = (7, 8, 10, 11)   # "(Layer)" in their names: A and B play together
ROOM_KITS = (7, 8)              # B is the room sound of A
BASS_KITS = (26, 27)            # one bass sample on all A pads
CHEAP_KIT, POP_KIT = 9, 10
MISPRINTED_KIT = 16             # its notes for pads 17-55 are a misprint in the manual: use those of kit 0


def read_kits(samples):
    with open(samples / "DR660_kits.csv", encoding="utf-8-sig", newline="") as f:
        rows = list(csv.DictReader(f))

    kits = defaultdict(list)
    for row in rows:
        kits[int(row["Kit"])].append(row)

    if sorted(kits) != list(range(32)) or any(len(kit) != 55 for kit in kits.values()):
        sys.exit("DR660_kits.csv should have 32 kits of 55 sounds")

    for row in rows:
        if int(row["Instrument no"]) != OFF and not sample_path(samples, row).is_file():
            sys.exit(f"Missing sample: {sample_path(samples, row)}")

    for row, standard in zip(kits[MISPRINTED_KIT], kits[0]):
        if int(row["Pad no"]) > 16:
            row["MIDI note"] = standard["MIDI note"]

    for number, kit in kits.items():
        if sorted(int(row["MIDI note"]) for row in kit) != list(range(27, 82)):
            sys.exit(f"Kit {number} should use every note from 27 to 81 once")

    return kits


def sample_path(samples, row):
    return samples / row["Sample file"].replace("\\", "/")


def thunderhead_pad(pad):
    """The pad in the same place on screen: the DR-660 counts its rows from the top, Thunderhead from the bottom."""
    row, column = divmod(pad - 1, 4)
    return (3 - row) * 4 + column + 1


def settings(kit, pad, bank, instrument, doubled):
    """pad: as numbered on the DR-660. Volume (dB), tune (semitones) and choke group of one sound. Own choices: not documented by Boss."""
    volume, tune, choke = 0.0, 0.0, 0

    if instrument in HI_HATS and not (kit == CHEAP_KIT and bank == "A" and pad <= 4):   # there they're the cymbals
        choke = HI_HAT_GROUP
    elif instrument in GUIROS:
        choke = GUIRO_GROUP

    if kit in ROOM_KITS and bank == "B":
        volume = -6.0

    if kit == POP_KIT and doubled:   # the same sample twice: keep the level, and detune one to make it fatter
        volume = -6.0
        tune = 0.1 if bank == "B" else 0.0

    if kit in BASS_KITS and bank == "A":   # a rising scale, one note at a time
        tune = pad - 1.0
        choke = BASS_GROUP

    return volume, tune, choke


def make_kit(samples, number, rows):
    root = ElementTree.Element("THUNDERHEADKIT", version="1", bank="A+B" if number in LAYERED_KITS else "A")
    instruments = {int(row["Pad no"]): int(row["Instrument no"]) for row in rows}

    for row in rows:
        position = int(row["Pad no"])
        instrument = instruments[position]

        if position > 32:
            continue

        pad = (position - 1) % 16 + 1
        bank = "A" if position <= 16 else "B"
        sound = ElementTree.SubElement(root, "SOUND", pad=str(thunderhead_pad(pad)), bank=bank, note=row["MIDI note"])

        if instrument == OFF:   # empty, but keeps its note, so it doesn't get Thunderhead's default one
            continue

        volume, tune, choke = settings(number, pad, bank, instrument, instruments[pad] == instruments[pad + 16])

        for name, value in (("path", sample_path(samples, row)), ("volume", volume), ("pan", 0.0), ("tune", tune), ("choke", choke)):
            sound.set(name, str(value))

    ElementTree.indent(root)
    return root


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)

    samples, output = Path(sys.argv[1]).resolve(), Path(sys.argv[2])
    kits = read_kits(samples)
    output.mkdir(parents=True, exist_ok=True)

    for number, rows in sorted(kits.items()):
        name = re.sub(r'[<>:"/\\|?*]', "-", f"{number:02} {rows[0]['Kit name']}")
        ElementTree.ElementTree(make_kit(samples, number, rows)).write(output / f"{name}.thkit",
                                                                     encoding="utf-8", xml_declaration=True)
    print(f"{len(kits)} kits written to {output}")


if __name__ == "__main__":
    main()
