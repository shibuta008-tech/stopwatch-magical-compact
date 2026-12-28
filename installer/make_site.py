#!/usr/bin/env python3
"""Puts the browser installer together: installer/index.html, a manifest and the built firmware.

  make_site.py <build dir> <version> <output dir>

The firmware goes in as four parts, not as the one merged file: that one also covers the settings
(NVS, 0x9000-0xDFFF) with blanks, so every update would wipe them.
"""
import json
import pathlib
import shutil
import sys

PARTS = [("bootloader.bin", 0x0, 0x8000), ("partitions.bin", 0x8000, 0x9000),
         ("boot_app0.bin", 0xE000, 0x10000), ("firmware.bin", 0x10000, 0x710000)]  # name, start, end (partitions.csv)


def main():
    build, version, out = pathlib.Path(sys.argv[1]), sys.argv[2], pathlib.Path(sys.argv[3])
    merged = (build / "firmware.factory.bin").read_bytes()
    if (build / "firmware.bin").read_bytes() != merged[0x10000:]:
        sys.exit("firmware.bin and firmware.factory.bin differ: build again")
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    for name, start, end in PARTS:
        data = merged[start:end]
        if start < 0x10000:
            data = data.rstrip(b"\xff")
            data += b"\xff" * (-len(data) % 0x1000)  # whole 4 KB sectors
        (out / name).write_bytes(data)
    manifest = {"name": "StopWatch 魔法少女コンパクト", "version": version, "new_install_prompt_erase": True,
                "builds": [{"chipFamily": "ESP32-S3", "parts": [{"path": n, "offset": s} for n, s, _ in PARTS]}]}
    (out / "manifest.json").write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", "utf-8")
    here = pathlib.Path(__file__).resolve().parent
    shutil.copy(here / "index.html", out)
    for f in [*(here.parent / "model/print").glob("*.stl"), *(here.parent / "docs" / n for n in ("effects.gif", "screens.png", "compact-closed.png", "compact-open.png"))]:
        shutil.copy(f, out)
    (out / ".nojekyll").write_text("")
    print(f"{out}: version {version}, {sum(f.stat().st_size for f in out.iterdir()) / 1e6:.1f} MB")


main()
