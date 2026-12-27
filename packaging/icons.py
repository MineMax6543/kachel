#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes the app icons for Windows and macOS from data/kachel.svg. Needs rsvg-convert and Pillow."""
import io
import struct
import subprocess
from pathlib import Path

from PIL import Image

data = Path(__file__).resolve().parent.parent / "data"


def png(size):
    return subprocess.run(["rsvg-convert", "-w", str(size), "-h", str(size), data / "kachel.svg"], check=True, capture_output=True).stdout


def bitmap(size):
    """Not everything in Windows can read small icons that are PNG files."""
    pixels = Image.open(io.BytesIO(pictures[size])).convert("RGBA").transpose(Image.Transpose.FLIP_TOP_BOTTOM).tobytes("raw", "BGRA")
    mask = bytes((size + 31) // 32 * 4 * size)
    return struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, len(pixels) + len(mask), 0, 0, 0, 0) + pixels + mask


pictures = {size: png(size) for size in (16, 24, 32, 48, 64, 128, 256, 512, 1024)}

entries = {size: bitmap(size) for size in (16, 24, 32, 48, 64)} | {256: pictures[256]}
offset = 6 + 16 * len(entries)
head = struct.pack("<HHH", 0, 1, len(entries))
for size, entry in entries.items():
    head += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(entry), offset)
    offset += len(entry)
(data / "kachel.ico").write_bytes(head + b"".join(entries.values()))

names = {b"ic11": 32, b"ic12": 64, b"ic07": 128, b"ic08": 256, b"ic13": 256, b"ic09": 512, b"ic14": 512, b"ic10": 1024}
body = b"".join(name + struct.pack(">I", 8 + len(pictures[size])) + pictures[size] for name, size in names.items())
(data / "kachel.icns").write_bytes(b"icns" + struct.pack(">I", 8 + len(body)) + body)
