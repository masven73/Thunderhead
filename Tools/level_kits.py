"""Sets Thunderhead kits to about the same loudness, so stepping through them doesn't jump in volume.

    python Tools/level_kits.py <Thunderhead_Tests.exe> <kits folder> [--target -18] [--dry-run]

Measures every kit's test beat (Thunderhead_Tests.exe --measure) and moves the Volume of all sounds in the kit by the same
amount, so the balance inside the kit stays. A kit whose peaks would reach 0 dBFS at the target ends up softer than it.
Only the .thkit files change, never the samples. Running it again on levelled kits changes nothing.
"""

import argparse
import csv
import math
import re
import subprocess
import sys
import tempfile
from pathlib import Path

MIN_DB, MAX_DB = -48.0, 6.0   # the Volume knob's range (PadVolume in Source/Parameters.h)
HIGHEST_PEAK = -0.1           # dBFS


def measure(exe, folder):
    """{kit name: (loudness, highest peak)}"""
    with tempfile.TemporaryDirectory() as temp:
        out = Path(temp) / "kits.csv"
        run = subprocess.run([str(exe), "--measure", str(folder), str(out)], capture_output=True, text=True, errors="replace")
        if run.returncode != 0:
            sys.exit("Measuring failed:\n" + run.stdout)
        with open(out, encoding="utf-8", newline="") as f:
            return {name: (float(lufs), max(float(peak), float(pads_peak)))
                    for name, lufs, peak, _, pads_peak in list(csv.reader(f))[1:]}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("exe", type=Path)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--target", type=float, default=-18.0, help="loudness of the test beat in LUFS")
    parser.add_argument("--dry-run", action="store_true", help="only show what would change")
    args = parser.parse_args()

    files = sorted(args.folder.rglob("*.thkit"))
    names = [f.stem for f in files]
    if len(set(names)) != len(names):
        sys.exit("Two kits have the same name: level their folders one at a time.")

    levels = measure(args.exe.resolve(), args.folder.resolve())

    for file in files:
        loudness, peak = levels[file.stem]
        if loudness <= -70:
            print(f"{file.stem:32} silent, left as it is")
            continue

        change = min(args.target - loudness, HIGHEST_PEAK - peak)
        change = math.floor(change * 10 + 1e-6) / 10   # the knob's steps; down, to stay below the peak

        text = file.read_bytes().decode("utf-8")
        volumes = [float(v) for v in re.findall(r'\bvolume="([^"]+)"', text)]
        if len(volumes) != len(re.findall(r'\bpath="', text)):   # empty sounds have neither
            sys.exit(f"{file.name}: a sound has no volume")
        if max(volumes) + change > MAX_DB or min(volumes) + change < MIN_DB:
            sys.exit(f"{file.name}: a Volume would leave the knob's range")

        note = "  (held back by its peaks)" if HIGHEST_PEAK - peak < args.target - loudness - 0.1 else ""
        print(f"{file.stem:32} {loudness:6.1f} LUFS  {change:+5.1f} dB  -> {loudness + change:6.1f} LUFS, peak {peak + change:5.1f}{note}")

        if change and not args.dry_run:
            text = re.sub(r'\bvolume="([^"]+)"', lambda m: f'volume="{round(float(m[1]) + change, 1) + 0.0:.1f}"', text)
            file.write_bytes(text.encode("utf-8"))


if __name__ == "__main__":
    main()
