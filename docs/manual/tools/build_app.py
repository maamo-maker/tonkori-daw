#!/usr/bin/env python3
"""The manual's data and pictures, from the app itself.

The app, run with `--robot manual dir=RUN` (and TONKORI_MANUAL_PICS=1), writes into RUN what it really has: plugins.json
(every processor, its controls and presets), menus.json (its menus as they open) and pics/ (its windows, in Paper and Ink).
This turns them into the reader's files:

    python3 build_app.py --run RUN [--run RUN2 ...] --repo REPO --site docs/manual

  ref/fx.json       every processor: what it is, its delay, its controls with ranges and defaults, where the manual describes it
  ref/presets.json  every factory preset, with its description and the technique it rests on
  ref/chains.json   the factory chains
  ref/menus.json    the menus, now with the submenus the app builds as it runs (build_ref.py must have been run first)
  shots/*.webp      the pictures, and ref/shots.json with their sizes
"""
import argparse, glob, json, os, re, sys
ap = argparse.ArgumentParser()
ap.add_argument('--run', action='append', required=True)
ap.add_argument('--repo', required=True)
ap.add_argument('--site', required=True)
ap.add_argument('--no-pictures', action='store_true')
ap.add_argument('--plugins-only', action='store_true', help='the processors, their presets and the chains; the menus and the pictures stay')
ap.add_argument('--leave-out', default='', help='pictures to leave out, separated by commas')
A = ap.parse_args()
ref = os.path.join(A.site, 'ref')
load = lambda p: json.load(open(p, encoding='utf-8'))
def save(name, data):
    with open(os.path.join(ref, name), 'w', encoding='utf-8') as f: json.dump(data, f, ensure_ascii=False, separators=(',', ':'))
def first(name):
    for r in A.run:
        p = os.path.join(r, name)
        if os.path.exists(p): return load(p)
    sys.exit(name + ' is in none of the run folders')

# ---------------------------------------------------------------- where each processor is described
slug = lambda s: re.sub(r'^-|-$', '', re.sub(r'[^a-z0-9]+', '-', s.lower()))[:60]
manual = load(os.path.join(A.site, 'manual.json'))
where = {}
for part in manual['parts']:
    for c in part['chapters']:
        sec = ''
        for line in open(os.path.join(A.site, 'chapters', c['file']), encoding='utf-8'):
            h = re.match(r'##\s+(.*)$', line)
            if h: sec = slug(re.sub(r'[\[\]{}*`]', '', h.group(1)))
            m = re.search(r'data-fx="([^"]+)"', line)
            if m: where[m.group(1)] = c['id'] + '--' + sec

# ---------------------------------------------------------------- the processors
minus = lambda s: re.sub(r'^-(?=[\d.])', '\u2212', s.strip())
def tidy(s):
    s = minus(re.sub(r'\s+', ' ', str(s)))
    s = re.sub(r'(\d)\.0+(?= |$|%)', r'\1', s)                      # 10.0 Hz -> 10 Hz
    s = re.sub(r'(\d\.\d*?[1-9])0+(?= |$|%)', r'\1', s)              # 0.50 -> 0.5
    s = re.sub(r'(\d) ?%', r'\1%', s)
    s = re.sub(r'^\+0(?= |$)', '0', s)
    return s
common = {'bypass', 'inGain', 'outGain', 'inOn', 'outOn', 'tkBypass', 'tkIn', 'tkOut'}
fx, presets = [], {}
for p in first('plugins.json'):
    params = []
    for q in p['params']:
        d = {'id': q['id'], 'name': q['name'], 'kind': q['kind'], 'def': tidy(q['defText'])}
        if q['kind'] == 'choice': d['choices'] = q['choices']
        elif q['kind'] != 'switch': d['lo'], d['hi'] = tidy(q['loText']), tidy(q['hiText'])
        params.append(d)
    e = {k: p[k] for k in ('id', 'name', 'category', 'blurb', 'kind') if p.get(k)}
    e.update(latency=p.get('latency', 0), key=bool(p.get('sidechain')), presets=len(p['presets']), shown=p.get('shownPreset', ''),
             formerly=p.get('formerly', ''), at=where.get(p['id'], ''), params=params)
    for k in ('face', 'lid', 'hands', 'tolerances', 'serialAlso'):
        if p.get(k): e[k] = p[k]
    fx.append(e)
    if p['presets']: presets[p['id']] = [{'n': r['name'], 'c': r['category'], 'd': r['description'], 'b': r['basis']} for r in p['presets']]
save('fx.json', fx); save('presets.json', presets)
name_of = {p['id']: p['name'] for p in fx}

# ---------------------------------------------------------------- the chains
ch = load(os.path.join(A.repo, 'resources/chains/factory-chains.json'))['chains']
save('chains.json', [{'n': c['name'], 'c': c['category'], 'd': c['description'], 'b': c.get('basis', ''),
                      'i': [[name_of.get(i['plugin'], i['plugin']), i.get('preset', ''), where.get(i['plugin'], '')] for i in c['inserts']]} for c in ch])

if A.plugins_only: print(len(fx), 'processors,', len(ch), 'chains; not described yet:', [p['id'] for p in fx if not p['at']]); sys.exit()

# ---------------------------------------------------------------- the menus as they open
own = load(os.path.join(ref, 'menus.json'))
real = {m['menu']: m['items'] for m in first('menus.json')}
norm = lambda s: re.sub(r'\s+', ' ', s.replace('\u2212', '-').replace('\u2026', '...')).strip()
FIXED = {'Open Recent': "the sessions opened lately", 'Go to marker': None}
session_only = re.compile(r'^(No backups yet|None yet|Tip:|\(no folder|\d+ plug-ins in the library|Version \d|Engine:)')
def keys_by_path(items, path, out):
    for x in items:
        n = norm(x.get('sub') or x.get('name') or '')
        if not n: continue
        out[path + (n,)] = x
        if 'items' in x: keys_by_path(x['items'], path + (n,), out)
    return out
def convert(items, path, mine):
    out = []
    for x in items:
        if x.get('sep'):
            if out and not out[-1].get('sep'): out.append({'sep': True})
            continue
        t = norm(x['text'])
        if session_only.match(t): continue
        if path[-1] == 'Revert to Backup' and x.get('header'): continue
        if x.get('header'): out.append({'head': t}); continue
        if re.match(r'^(Undo|Redo) .+', t) and path == ('Edit',): t = t.split(' ')[0]
        if path[-1] == 'Open Recent' and t != 'Clear List': continue
        if path[-1] == 'Revert to Backup' and re.search(r'\d{1,2} \w{3} \d{4} ', t): continue    # this session's own backups
        t = re.sub(r'\s{2,}\(fetched when first used\)$|\s\(fetched when first used\)$', '', t).replace(' (default)', '')
        old = mine.get(path + (t,), {})
        if x.get('items') is not None:
            kids = convert(x['items'], path + (t,), mine)
            node = {'sub': t, 'items': kids}
            if old.get('note') and not kids: node['note'] = old['note']
            if t in ('Insert Favourite on Selected Track', 'Insert Recent on Selected Track', 'Open Recent'): node['note'] = old.get('note') or FIXED.get(t, '')
            out.append(node)
        else: out.append({'name': t, 'keys': old.get('keys', {})})
    while out and out[-1].get('sep'): out.pop()
    return out
menus = []
for m in own['menus']:
    if m['menu'] not in real: menus.append(m); continue             # the Mac's application menu is not in the app's own list
    mine = keys_by_path(m['items'], (m['menu'],), {})
    items = convert(real[m['menu']], (m['menu'],), mine)
    if m['menu'] == 'File':                                          # on a Mac these three are in the application menu
        items = [x for x in items if x.get('name') not in ('Settings...', 'Keyboard Shortcuts...', 'Latency & Sync...')]
        while items and items[-1].get('sep'): items.pop()
    if m['menu'] == 'Markers':
        cut = [i for i, x in enumerate(items) if re.search(r'\d+\.\d+\.\d{3}$', x.get('name', ''))]
        items = [x for i, x in enumerate(items) if i not in cut] + [{'sub': 'Go to marker', 'items': [], 'note': 'every marker of the session, with its position, listed at the end of the menu'}]
        items = [x for i, x in enumerate(items) if not (x.get('sep') and i + 1 < len(items) and items[i + 1].get('sep'))]
    if m['menu'] == 'Help': items = [x for x in items if x.get('name') != 'About Tonkori DAW']
    while items and items[-1].get('sep'): items.pop()
    menus.append({'menu': m['menu'], 'items': items})
own['menus'] = menus
save('menus.json', own)
count = lambda items: sum(count(x['items']) if 'items' in x else (1 if 'name' in x else 0) for x in items)

# ---------------------------------------------------------------- the pictures
n = 0
if not A.no_pictures:
    from PIL import Image
    out = os.path.join(A.site, 'shots'); os.makedirs(out, exist_ok=True)
    for old in glob.glob(os.path.join(out, '*.webp')): os.remove(old)
    skip = re.compile(r'^(win-menu-|dialog-menu|dialog-untitled)')
    sizes = {}
    # only the pictures a chapter shows
    used = {'fx-' + p['id'].lower().replace('.', '-') + x for p in fx for x in ('', '-lid')}
    for part in manual['parts']:
        for c in part['chapters']: used |= set(re.findall(r'data-shot="([^"]+)"', open(os.path.join(A.site, 'chapters', c['file']), encoding='utf-8').read()))
    # dialogs the other robots met, under the name the picture run gives them
    ALIAS = {'dialog-export-mix-8': 'ask-export-mix', 'dialog-export-stems-9': 'ask-export-stems', 'dialog-export-mix-in-several-formats': 'ask-export-mix-in-several-formats',
             'dialog-save-as-template-4': 'ask-save-as-template', 'dialog-new-session': 'ask-new-session', 'dialog-export-aaf-5': 'ask-export-aaf', 'dialog-export-omf-5': 'ask-export-omf',
             'dialog-export-ddp-4': 'ask-export-ddp-done-paper'}
    for r in A.run:
        for f in sorted(glob.glob(os.path.join(r, 'pics', '*.png'))):
            b = os.path.basename(f)[:-4]
            b = ALIAS.get(b, b)
            if not b.endswith(('-paper', '-ink')): b += '-ink'        # taken by a robot that runs in the evening scheme
            if re.sub(r'-(paper|ink)$', '', b) not in used: continue
            if skip.match(b) or b in sizes or b in A.leave_out.split(','): continue
            im = Image.open(f).convert('RGB')
            lw, lh = im.width / 2, im.height / 2                     # the pictures are taken at twice the size
            cap = 2000 if b.startswith('main') else 1440
            if im.width > cap: im = im.resize((cap, round(im.height * cap / im.width)), Image.LANCZOS)
            im.save(os.path.join(out, b + '.webp'), quality=80, method=5)
            sizes[b] = [round(lw), round(lh)]; n += 1
    save('shots.json', sizes)
print(f"{len(fx)} processors, {sum(len(p['params']) for p in fx)} controls, {sum(map(len, presets.values()))} presets on {len(presets)}, "
      f"{len(ch)} chains, {sum(count(m['items']) for m in menus)} commands, {n} pictures; not described yet: {[p['id'] for p in fx if not p['at']]}")
