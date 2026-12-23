#!/usr/bin/env python3
"""Checks the manual against the app's own menu table and against itself. Run after build_ref.py, before publishing.

usage: check_manual.py <manual folder>          exit 1 if anything is wrong

- every {{Menu > Item}} in a chapter is a path in ref/menus.json (Settings pages are not menus and are skipped);
- a [[key]] written straight after a menu path is that command's key in the default (Ableton Live) set;
- every chapter in manual.json has its file, and every chapter file is in manual.json;
- every link to a chapter or a section, every drawing, picture and generated table a chapter asks for, exists.
"""
import glob, json, os, re, sys

site = sys.argv[1]
J = lambda *p: json.load(open(os.path.join(site, *p), encoding='utf-8'))
manual, menus = J('manual.json'), J('ref', 'menus.json')
problems = []

paths = {}                                             # (menu, [submenu,] item) -> its keys in the default set, or None for a submenu
def walk(items, path):
    for it in items:
        if it.get('sep'): continue
        if 'items' in it:
            paths[tuple(path + [it['sub']])] = None; walk(it['items'], path + [it['sub']])
        else:
            paths[tuple(path + [it['name']])] = (it.get('keys') or {}).get('live') or []
for m in menus['menus']:
    paths[(m['menu'],)] = None; walk(m['items'], [m['menu']])

chapters = [c for p in manual['parts'] for c in p['chapters']]
ids = {c['id'] for c in chapters}
slug = lambda s: re.sub(r'-+', '-', re.sub(r'[^a-z0-9]+', '-', s.lower())).strip('-')
text, heads = {}, {}
for c in chapters:
    f = os.path.join(site, 'chapters', c['file'])
    if not os.path.exists(f): problems.append(f"manual.json names {c['file']}, which is not in chapters/"); continue
    text[c['id']] = open(f, encoding='utf-8').read()
    heads[c['id']] = {slug(h) for h in re.findall(r'^##\s+(.+)$', text[c['id']], flags=re.M)}
    if c.get('art') and not os.path.exists(os.path.join(site, c['art'])): problems.append(f"{c['file']}: its plate {c['art']} is missing")
listed = {c['file'] for c in chapters}
for f in sorted(glob.glob(os.path.join(site, 'chapters', '*.md'))):
    if os.path.basename(f) not in listed: problems.append(f"chapters/{os.path.basename(f)} is not in manual.json")

n_paths = 0
for c in chapters:
    t, name = text.get(c['id'], ''), c['file']
    for m in re.finditer(r'\{\{([^}]+)\}\}(?:\s*\[\[([^\]]+)\]\])?', t):
        p = tuple(x.strip() for x in m.group(1).split('>'))
        if p[0] == 'Settings' or (len(p) > 2 and 'Settings...' in p[:2]): continue       # a page of the Settings window
        n_paths += 1
        if p not in paths: problems.append(f"{name}: no such menu path: {' > '.join(p)}"); continue
        if m.group(2) and paths[p] is not None and not any(k.strip() in paths[p] for k in m.group(2).split(' / ')):
            problems.append(f"{name}: {' > '.join(p)} is {paths[p] or 'without a key'} in the default set, not {m.group(2)}")
    for h in re.findall(r'\]\(#([^)]+)\)', t):
        ch, _, sec = h.partition('--')
        if ch != 'cover' and (ch not in ids or (sec and sec not in heads.get(ch, ()))): problems.append(f"{name}: a link to #{h}, which is not there")
    for a in re.findall(r'data-(?:fig|img)="([^"]+)"', t):
        if not os.path.exists(os.path.join(site, a)): problems.append(f"{name}: {a} is missing")
    for r in re.findall(r'data-ref="([^"]+)"', t):
        if r not in ('menus', 'keys', 'schemes', 'measures', 'changes'): problems.append(f"{name}: no generated table named {r}")

src = J('ref', 'edition.json'); ed = manual['edition']
if (ed.get('build'), ed.get('version')) != (src.get('build'), src.get('version')):
    problems.append(f"manual.json says version {ed.get('version')}, build {ed.get('build')}; the tables were read from version {src.get('version')}, build {src.get('build')}")

for p in problems: print('  ' + p)
print(f"check_manual: {len(chapters)} chapters, {n_paths} menu paths, {len(problems)} problem{'' if len(problems) == 1 else 's'}")
sys.exit(1 if problems else 0)
