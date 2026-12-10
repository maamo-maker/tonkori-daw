#!/usr/bin/env python3
"""Reads the report files a sanitizer wrote (log_path=<folder>/report -> report.<pid>) and prints them for a
build log: how many reports, each distinct one once (the ones with Tonkori's own code in them first), and a
table of how often each came up. Used by .github/workflows/checks-macos.yml."""
import collections
import glob
import os
import re
import sys

folder = sys.argv[1] if len(sys.argv) > 1 else "."
budget = int(sys.argv[2]) if len(sys.argv) > 2 else 6000          # lines of full reports to print
width = 300

reports = []                                                       # (file, text lines)
for path in sorted(glob.glob(os.path.join(folder, "report*"))):
    try:
        with open(path, errors="replace") as f:
            lines = f.read().splitlines()
    except OSError:
        continue
    current = []
    for line in lines:
        starts = ("ERROR: AddressSanitizer" in line) or ("WARNING: ThreadSanitizer" in line) or ("ERROR: ThreadSanitizer" in line)
        if starts and current and any(s in " ".join(current) for s in ("Sanitizer",)):
            reports.append((path, current))
            current = []
        current.append(line)
    if current:
        reports.append((path, current))

reports = [(p, r) for p, r in reports if any("Sanitizer" in line for line in r)]
if not reports:
    print("no sanitizer reports")
    sys.exit(0)


def key_of(lines):
    for line in lines:
        if line.startswith("SUMMARY:"):
            return re.sub(r"0x[0-9a-f]+", "0x..", line)[:260]
    for line in lines:
        if "Sanitizer" in line:
            return re.sub(r"0x[0-9a-f]+", "0x..", re.sub(r"==\d+==", "", line))[:260]
    return lines[0][:260]


def ours(lines):
    text = "\n".join(lines)
    return any(s in text for s in ("tonkori::", "MainComponent", "/src/", "Robot"))


count = collections.Counter()
first = {}
for path, lines in reports:
    k = key_of(lines)
    count[k] += 1
    first.setdefault(k, (path, lines))

print(f"{len(reports)} reports, {len(count)} distinct")
print()
print("how often, and whether Tonkori's own code is in the report:")
for k, n in count.most_common(400):
    print(f"{n:6d}  {'ours ' if ours(first[k][1]) else '     '} {k}")

printed = 0
for mine in (True, False):
    for k, n in count.most_common():
        path, lines = first[k]
        if ours(lines) != mine:
            continue
        if printed >= budget:
            break
        print()
        print(f"---------------- {n} x  ({os.path.basename(path)})")
        for line in lines[:110]:
            print(line[:width])
            printed += 1
        if len(lines) > 110:
            print(f"   ... {len(lines) - 110} more lines")
print()
print(f"({printed} lines of reports printed)")
