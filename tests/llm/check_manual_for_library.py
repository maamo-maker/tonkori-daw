#!/usr/bin/env python3
"""Tonkori's own shelf, before it is indexed: scripts/manual-for-library.py turns the user's manual into plain words, with
what its reader draws from data written out (each command's keys in the four shortcut sets, each control's range and default,
each plug-in's presets). Written before that script. Usage: check_manual_for_library.py <repository>"""
import os, re, subprocess, sys, tempfile
repo = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
bad = 0


def check(ok, what):
    global bad
    bad += not ok
    print(("  PASS  " if ok else "  FAIL  ") + what)


with tempfile.TemporaryDirectory() as out:
    subprocess.run([sys.executable, os.path.join(repo, "scripts", "manual-for-library.py"), os.path.join(repo, "docs", "manual"), out], check=True)
    pages = {f: open(os.path.join(out, f), encoding="utf-8").read() for f in sorted(os.listdir(out))}
    all_ = "\n".join(pages.values())
    given = [f for f in os.listdir(os.path.join(repo, "docs", "manual", "chapters")) if f.endswith(".md")]
    check(sorted(pages) == sorted(given), f"every chapter of the manual ({len(given)}), and nothing else: not its own instructions, not a licence")
    marks = [m for m in ("{{", "}}", "[[", "]]", "```", "<div", "<figure", "<figcaption", "</", "data-ref", "|---") if m in all_]
    check(not marks, "none of the marks that only its reader understands" + (f" (left: {marks})" if marks else ""))
    clip = pages.get("m03-clip.md", "") + pages.get("m02-edit.md", "")
    check(re.search(r"^### (Clip|Edit) > .*\n+Where: .*\n?.*Keys: .*(Ableton Live|Pro Tools)", clip, re.M) is not None, "a command says where it is and its keys, in each shortcut set that has one")
    check(all_.count("\nKeys: ") >= 150, f"and that for the commands that have keys ({all_.count(chr(10) + 'Keys: ')})")
    verb = pages.get("p07-reverb.md", "")
    line = next((l for l in verb.split("\n") if l.startswith("- Decay")), "")
    check(re.search(r"\(.*to.*(default|starts at).*\)", line) is not None, f"a control says its range and where it starts: {line[:120]}")
    check("Presets of" in verb and verb.count("\n- ") > 60, "a plug-in's presets are named, each with what it is for")
    check("Shows: " in pages.get("m01-file.md", ""), "what a picture's caption says is kept as words")
    check(all(p.startswith("# ") for p in pages.values()), "every page begins with its title")
print("ALL PASS" if bad == 0 else f"{bad} FAILED")
sys.exit(bad != 0)
