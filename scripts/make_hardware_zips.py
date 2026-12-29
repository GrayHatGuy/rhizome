#!/usr/bin/env python3
"""Packs the camera hardware for a GitHub release.

  python scripts/make_hardware_zips.py OUTPUT_FOLDER

Writes rhizome-camera-stl.zip, rhizome-camera-step.zip and rhizome-camera-all.zip. The README's
download buttons link to these names in the latest release, so attach all three to every release.
"""
import sys, zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent / "hardware" / "camera"
TEXT = ["README.md", "BOM.md", "LICENSE.txt"]


def pack(out, name, files):
    with zipfile.ZipFile(out / name, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for f in sorted(files):                      # a fixed date: the same files give the same zip
            i = zipfile.ZipInfo("rhizome-camera/" + f.relative_to(ROOT).as_posix(), (2026, 1, 1, 0, 0, 0))
            i.compress_type, i.external_attr = zipfile.ZIP_DEFLATED, 0o644 << 16
            z.writestr(i, f.read_bytes())
    print("%s: %d files, %d KB" % (name, len(files), (out / name).stat().st_size // 1024))


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    text = [ROOT / t for t in TEXT]
    for kind in ("stl", "step"):
        files = list((ROOT / kind).glob("*." + kind))
        if not files:
            sys.exit("No ." + kind + " files in " + kind)
        pack(out, "rhizome-camera-%s.zip" % kind, files + text)
    pack(out, "rhizome-camera-all.zip", [f for f in ROOT.rglob("*") if f.is_file()])


if __name__ == "__main__":
    main()
