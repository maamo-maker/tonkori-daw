#!/usr/bin/env python3
"""Writes the speed baseline (group 202, src/engine/SpeedCheck.h) from a self-test log.

    python3 scripts/speed-baseline.py <self-test log> [<self-test log> ...] [--build N]      (from the repository's root)

Reads the line "SPEED <platform> {...}" that group 202 prints and writes perf/baseline-<platform>.json. Given the logs
of several runs, each figure is the slowest of them: shared build Macs vary by about a fifth from run to run, and a
baseline from one quick run would fail the next ordinary one. A new baseline is a decision: name it in the release
notes (what got quicker, or why a slower figure is accepted)."""

import json, os, re, sys

def main():
    args = sys.argv[1:]
    build = ""
    if "--build" in args:
        i = args.index("--build")
        build = args[i + 1] if i + 1 < len(args) else ""
        del args[i:i + 2]
    if not args:
        sys.exit(__doc__)
    platform, worst = None, {}
    for log in args:
        text = open(log, encoding="utf-8", errors="replace").read()
        found = re.findall(r"SPEED (\S+) (\{[^}]*\})", text)
        if not found:
            sys.exit("no SPEED line in " + log + " (run group 202: TONKORI_ONLY=202)")
        p, figures = found[-1]
        if platform is not None and p != platform:
            sys.exit("the logs are from different platforms (" + platform + ", " + p + ")")
        platform = p
        for k, v in json.loads(figures).items():
            worst[k] = max(worst.get(k, v), v)
    out = {"platform": platform, "build": build, "runs": len(args), "figures": worst}
    os.makedirs("perf", exist_ok=True)
    path = os.path.join("perf", "baseline-" + platform + ".json")
    with open(path, "w", encoding="utf-8") as f:
        json.dump(out, f, indent=1)
        f.write("\n")
    print("wrote " + path + ": " + ", ".join(k + " " + str(v) for k, v in out["figures"].items()))

if __name__ == "__main__":
    main()
