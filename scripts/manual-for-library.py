#!/usr/bin/env python3
"""Tonkori's own shelf (docs/prompts/TONKORI-LLM.md, item 11): the user's manual as plain words, for the index that Tonkori
LLM reads.

docs/manual is written for its own reader (docs/manual/UPDATING.md): keys, menu paths, ranges, defaults, presets, drawings
and pictures are marks in the text, filled in from data. Here the same data is written out, so that "how far does the
Reverb's decay go", or "what is the key for this in the Pro Tools set", is found on the page that explains it.

Usage: manual-for-library.py <docs/manual> <folder>        (one .md per chapter; only the chapters)"""
import fnmatch, html, json, os, re, sys

manual, out = sys.argv[1], sys.argv[2]
data = lambda name: json.load(open(os.path.join(manual, "ref", name + ".json"), encoding="utf-8"))
menus, fx, presets, chains = data("menus"), {p["id"]: p for p in data("fx")}, data("presets"), data("chains")

commands = {}


def walk(items, path):
    for i in items:
        if "sub" in i:
            walk(i["items"], path + [i["sub"]])
        elif "name" in i:
            commands[" > ".join(path + [i["name"]])] = i.get("keys", {})


for m in menus["menus"]:
    walk(m["items"], [m["menu"]])


def keys_of(path):
    by = {}
    for s, k in commands.get(path, {}).items():
        if k:
            by.setdefault(" or ".join(k), []).append(menus["sets"][s])
    return "; ".join(f"{k} ({'every shortcut set' if len(s) == len(menus['sets']) else ', '.join(s)})" for k, s in by.items())


def words(t):
    t = re.sub(r"\{\{(.+?)\}\}", r"\1", t)
    t = re.sub(r"\[\[(.+?)\]\]", r"\1", t)
    t = re.sub(r"!\[[^\]]*\]\([^)]*\)", "", t)
    t = re.sub(r"\[([^\]]+)\]\([^)]*\)", r"\1", t)
    t = re.sub(r"</?[a-zA-Z][^>]*>", "", t)
    return html.unescape(t.replace("**", "").replace("`", ""))


def reach(p):
    if p["kind"] == "switch":
        return "on or off, starts at " + p["def"]
    if p["kind"] == "choice":
        return "one of: " + ", ".join(p["choices"]) + "; starts at " + p["def"]
    return f"{p['lo']} to {p['hi']}, starts at {p['def']}"


def control(plug, line):
    """`id | name | what it does`; `*` stands for a band's digits, and several ids are separated by commas."""
    ids, name, what = [x.strip() for x in (line.split("|", 2) + ["", ""])[:3]]
    found = [p for i in ids.split(",") for p in plug["params"] if fnmatch.fnmatchcase(p["id"], i.strip())]
    said = list(dict.fromkeys(reach(p) for p in found))
    if len(said) > 1:                                       # bands that differ only in where they start
        spans = list(dict.fromkeys(s.split(", starts at ")[0] for s in said if ", starts at " in s))
        said = [spans[0] + ", starts at " + ", ".join(dict.fromkeys(p["def"] for p in found))] if len(spans) == 1 and all(p["kind"] == "value" for p in found) else said[:3]
    return f"- {name}" + (f" ({' / '.join(said)})" if said else "") + (f": {words(what)}" if what else "")


def facts(plug):
    f = [plug["category"], f"{plug['latency']} samples of delay at 48 kHz, compensated" if plug["latency"] else "no delay"]
    if plug["key"]: f.append("a key input")
    if plug["presets"]: f.append(f"{plug['presets']} factory presets")
    return f"{plug['name']}: {plug['blurb']}. " + ", ".join(f) + f". Find it: + > Tonkori Built-in > {plug['category']} > {plug['name']}."


def chapter(text):
    lines, block, seen = [], None, 0
    for l in text.split("\n"):
        if l.startswith("```"):
            block = None if block is not None else fx.get(l[3:].replace("fx ", "", 1).strip(), {})
            continue
        if block is not None:
            if l.strip(): lines.append(control(block, l) if block else l)
            continue
        if re.match(r"\s*\|[\s:|-]+\|\s*$", l):             # the line under a table's head
            continue
        if l.lstrip().startswith("|"):
            cells = [words(c.strip()) for c in re.split(r"(?<!\\)\|", l.strip().strip("|"))]
            lines.append("- " + ": ".join([cells[0], " | ".join(c for c in cells[1:] if c)]) if len(cells) > 1 else cells[0])
            continue
        if m := re.match(r"(#+) \{\{(.+)\}\}\s*$", l):
            k = keys_of(m[2])
            lines += [f"{m[1]} {m[2]}", "", f"Where: the menu {m[2]}."] + ([f"Keys: {k}."] if k else []) + [""]
            continue
        if m := re.search(r'data-fx="([^"]+)"', l):
            if m[1] in fx: lines.append(facts(fx[m[1]]))
            continue
        if m := re.search(r'data-fxpresets="([^"]+)"', l):
            if m[1] in presets and m[1] in fx:
                lines.append(f"Presets of {fx[m[1]]['name']}:")
                lines += [f"- {p['n']} ({p['c']}): {words(p['d'])}" for p in presets[m[1]]]
            continue
        if 'data-ref="chains"' in l:
            lines += [f"- {c['n']} ({c['c']}): {c['d']} " + ", then ".join(i[0] + (f" with {i[1]}" if len(i) > 1 and i[1] else "") for i in c["i"]) + "." for c in chains]
            continue
        if 'data-ref="processors"' in l:
            lines += [f"- {p['name']} ({p['category']}): {p['blurb']}" for p in fx.values()]
            continue
        if 'data-ref="keys"' in l or 'data-ref="menus"' in l:
            if 'data-ref="keys"' in l: lines += [f"- {c}: {keys_of(c)}" for c in commands if keys_of(c)]
            continue
        if m := re.search(r"<figcaption>(.*?)</figcaption>", l):
            lines.append("Shows: " + words(m[1]))
            continue
        lines.append(words(re.sub(r"^\s*> ?", "", l)))
    return re.sub(r"\n{3,}", "\n\n", "\n".join(lines)).strip() + "\n"


os.makedirs(out, exist_ok=True)
for f in sorted(os.listdir(os.path.join(manual, "chapters"))):
    if f.endswith(".md"):
        with open(os.path.join(manual, "chapters", f), encoding="utf-8") as t, open(os.path.join(out, f), "w", encoding="utf-8") as o:
            o.write(chapter(t.read()))
