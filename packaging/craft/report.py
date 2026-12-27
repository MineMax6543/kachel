# SPDX-License-Identifier: GPL-3.0-or-later
"""report.py <error|notice> <title> <file> [lines]: shows the end of a file as notes of the GitHub run.

Unlike the full log, everybody can read those.
"""
import re
import sys

kind, title, path = sys.argv[1:4]
count = int(sys.argv[4]) if len(sys.argv) > 4 else 80
with open(path, encoding="utf-8", errors="replace") as file:
    lines = [re.sub(r"\x1b\[[0-9;]*[A-Za-z]", "", line).strip("\r\n")[:300] for line in file]
parts, size = [[]], 0
for line in lines[-count:]:
    if size + len(line) > 3500:
        parts.append([])
        size = 0
    parts[-1].append(line)
    size += len(line) + 3
for number, part in enumerate(parts[-9:], 1):
    text = "\n".join(part).replace("%", "%25").replace("\r", "%0D").replace("\n", "%0A")
    print(f"::{kind} title={title} {number}::{text}", flush=True)
