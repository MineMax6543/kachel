#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Copies the Tabler icons that the app uses into data/icons.

Usage: tools/tabler-icons.py <unpacked @tabler/icons package>

The app names them "tabler-<name>". They are marked the way KDE expects it, so that they take on the
colours of the theme. Icons that nothing mentions any more are removed.
"""
import pathlib
import re
import shutil
import sys

root = pathlib.Path(__file__).resolve().parent.parent
target = root / "data" / "icons"
package = pathlib.Path(sys.argv[1])

used = set()
for file in (root / "src").rglob("*"):
    if file.suffix in {".cpp", ".h", ".qml"}:
        used |= set(re.findall(r"\btabler-([a-z0-9-]+)", file.read_text()))

for old in target.glob("tabler-*.svg"):
    old.unlink()
for name in sorted(used):
    source = (package / "icons" / "outline" / f"{name}.svg").read_text()
    shapes = re.search(r"<svg[^>]*>(.*)</svg>", source, re.S)[1]
    shapes = "".join(f"  {line}\n" for line in shapes.strip("\n").splitlines() if 'd="M0 0h24v24H0z"' not in line)
    (target / f"tabler-{name}.svg").write_text(
        '<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24">\n'
        '  <style type="text/css" id="current-color-scheme">.ColorScheme-Text { color: #232629; }</style>\n'
        '  <g class="ColorScheme-Text" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">\n'
        f"{shapes}  </g>\n</svg>\n"
    )
shutil.copyfile(package / "LICENSE", target / "LICENSE.tabler")
print(len(used), "icons")
