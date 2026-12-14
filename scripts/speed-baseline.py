#!/usr/bin/env python3
"""Writes the speed baseline (group 202, src/engine/SpeedCheck.h) from a self-test log.

    python3 scripts/speed-baseline.py <self-test log> [build]      (from the repository's root)

Reads the line "SPEED <platform> {...}" that group 202 prints and writes perf/baseline-<platform>.json. A new baseline
is a decision: name it in the release notes (what got quicker, or why a slower figure is accepted)."""

import json, os, re, sys

def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    text = open(sys.argv[1], encoding="utf-8", errors="replace").read()
    found = re.findall(r"SPEED (\S+) (\{[^}]*\})", text)
    if not found:
        sys.exit("no SPEED line in " + sys.argv[1] + " (run group 202: TONKORI_ONLY=202)")
    platform, figures = found[-1]
    out = {"platform": platform, "build": sys.argv[2] if len(sys.argv) > 2 else "", "figures": json.loads(figures)}
    os.makedirs("perf", exist_ok=True)
    path = os.path.join("perf", "baseline-" + platform + ".json")
    with open(path, "w", encoding="utf-8") as f:
        json.dump(out, f, indent=1)
        f.write("\n")
    print("wrote " + path + ": " + ", ".join(k + " " + str(v) for k, v in out["figures"].items()))

if __name__ == "__main__":
    main()
