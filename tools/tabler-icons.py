#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Copies the Tabler icons that the app uses into data/icons, and packs all of them for the library.

Usage: tools/tabler-icons.py <unpacked @tabler/icons package>

The app names them "tabler-<name>". They are marked the way KDE expects it, so that they take on the
colours of the theme. Icons that nothing mentions any more are removed.
"""
import json
import pathlib
import re
import shutil
import sys
import zipfile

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

# All icons in white, with the same space around them as those that the app draws.
folder = "io.tabler.icons.sdIconPack/"
described = json.loads((package / "icons.json").read_text())
version = json.loads((package / "package.json").read_text())["version"]
files, listed = {}, []
for name, about in sorted(described.items()):
    for style in sorted(about["styles"], reverse=True):
        source = (package / "icons" / style / f"{name}.svg").read_text()
        shapes = re.search(r"<svg[^>]*>(.*)</svg>", source, re.S)[1]
        shapes = "".join(line.strip() for line in shapes.splitlines() if 'd="M0 0h24v24H0z"' not in line)
        look = 'fill="#fff"' if style == "filled" else 'fill="none" stroke="#fff" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"'
        file = f"{name}-filled.svg" if style == "filled" else f"{name}.svg"
        files[f"icons/{file}"] = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="-7.2 -7.2 38.4 38.4" {look}>{shapes}</svg>'
        title = name.replace("-", " ").title() + (" (Filled)" if style == "filled" else "")
        tags = [str(tag) for tag in about.get("tags", [])] + [about.get("category", "")]
        listed.append({"path": file, "name": title, "tags": [tag for tag in tags if tag]})
files["icons.json"] = json.dumps(listed, ensure_ascii=False, separators=(",", ":"))
files["icon.svg"] = files["icons/icons.svg"]
files["license.txt"] = (package / "LICENSE").read_text()
files["manifest.json"] = json.dumps(
    {"Name": "Tabler Icons", "Version": version, "Description": "Icons for almost everything", "Author": "Paweł Kuna",
     "URL": "https://tabler.io/icons", "Icon": "icon.svg", "License": "license.txt"}, ensure_ascii=False, indent=4)
target = root / "data" / "iconpacks" / "io.tabler.icons.streamDeckIconPack"
target.parent.mkdir(exist_ok=True)
with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as pack:
    for name, content in sorted(files.items()):
        pack.writestr(zipfile.ZipInfo(folder + name), content, zipfile.ZIP_DEFLATED, 9)  # without dates, so that nothing changes by itself
print(len(listed), "icons in the library,", target.stat().st_size // 1024, "KiB")
