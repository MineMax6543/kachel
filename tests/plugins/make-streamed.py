# SPDX-License-Identifier: GPL-3.0-or-later
"""Packs dev.kachel.scripted.sdPlugin the way Elgato's command line tool does: entry headers
without sizes, data descriptors without a signature. Run it after changing that plugin."""
import pathlib
import struct
import zlib

here = pathlib.Path(__file__).parent
plugin = here / "dev.kachel.scripted.sdPlugin"
body, index, count = b"", b"", 0
for path in sorted(p for p in plugin.rglob("*") if p.is_file()):
    name = path.relative_to(here).as_posix().encode()
    data = path.read_bytes()
    deflate = zlib.compressobj(9, zlib.DEFLATED, -15)
    packed = deflate.compress(data) + deflate.flush()
    crc = zlib.crc32(data)
    offset = len(body)
    common = struct.pack("<HHHHH", 45, 0x0808, 8, 0, 0x5921)
    body += b"PK\x03\x04" + common + struct.pack("<IIIHH", 0, 0, 0, len(name), 0) + name + packed
    body += struct.pack("<III", crc, len(packed), len(data))
    index += b"PK\x01\x02" + struct.pack("<H", 45) + common
    index += struct.pack("<IIIHHHHHII", crc, len(packed), len(data), len(name), 0, 0, 0, 0, 0, offset) + name
    count += 1
end = b"PK\x05\x06" + struct.pack("<HHHHIIH", 0, 0, count, count, len(index), len(body), 0)
(here / "streamed.streamDeckPlugin").write_bytes(body + index + end)
