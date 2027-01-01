"""Packs Thunderhead kits together with their samples into one zip file.

    python Tools/pack_kits.py <name> <zip file> <kit or other file>...

To install it, extract the zip into <Documents>/Thunderhead/Kits. Example (the kit files can have wildcards):

    python Tools/pack_kits.py "DR-660" "DR-660 kits.zip" "<Documents>/Thunderhead/Kits/[0-3][0-9] *.thkit"

In the zip the kits find their samples by relative path, in Samples/<name>. Samples that were already in the folder
of their kit (or below it) keep their place. Files that aren't kits, such as credits, are added as they are.
The kits and samples on disk aren't changed.
"""

import glob
import os
import sys
import zipfile
from pathlib import Path
from xml.etree import ElementTree


def find_files(patterns):
    files = []
    for pattern in patterns:
        found = [pattern] if Path(pattern).is_file() else sorted(glob.glob(pattern))
        if not found:
            sys.exit(f"Not found: {pattern}")
        files += [Path(file).resolve() for file in found]
    return list(dict.fromkeys(files))


def main():
    if len(sys.argv) < 4:
        sys.exit(__doc__)

    name, target = sys.argv[1], Path(sys.argv[2])
    files = find_files(sys.argv[3:])
    content = {}   # name in the zip (lower case, as Windows sees it) -> (name in the zip, file on disk or data)

    def add(inside, source):
        if content.setdefault(inside.lower(), (inside, source))[1] != source:
            sys.exit(f"Two different files would be called {inside}")

    kits, outside = [], set()
    for file in files:
        if file.suffix.lower() != ".thkit":
            add(file.name, file)
            continue

        root = ElementTree.parse(file).getroot()
        kits.append((file, root))
        for sound in root.iter("SOUND"):
            if sound.get("path"):
                sample = Path(os.path.normpath(file.parent / sound.get("path")))   # a full path stays as it is
                if not sample.is_file():
                    sys.exit(f"{file.name}: missing sample {sample}")
                if not sample.is_relative_to(file.parent):
                    outside.add(sample)

    # Samples from elsewhere keep their subfolders below the folder they have in common
    drives = {sample.drive.lower() for sample in outside}
    if len(drives) > 1:
        sys.exit(f"The samples are on different drives: {', '.join(sorted(drives))}")
    common = Path(os.path.commonpath([sample.parent for sample in outside])) if outside else None

    for file, root in kits:
        for sound in root.iter("SOUND"):
            if sound.get("path"):
                sample = Path(os.path.normpath(file.parent / sound.get("path")))
                inside = (sample.relative_to(file.parent) if sample.is_relative_to(file.parent)
                          else Path("Samples") / name / sample.relative_to(common))
                add(inside.as_posix(), sample)
                sound.set("path", str(inside).replace("/", "\\"))
        add(file.name, ElementTree.tostring(root, encoding="utf-8", xml_declaration=True))

    target.parent.mkdir(parents=True, exist_ok=True)
    partial = target.with_name(target.name + ".part")
    with zipfile.ZipFile(partial, "w", zipfile.ZIP_DEFLATED) as pack:
        for inside, source in content.values():
            if isinstance(source, bytes):
                pack.writestr(inside, source, zipfile.ZIP_DEFLATED)
            else:
                pack.write(source, inside)
    partial.replace(target)

    print(f"{target}: {len(kits)} kits, {len(content) - len(kits)} other files, {target.stat().st_size / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
