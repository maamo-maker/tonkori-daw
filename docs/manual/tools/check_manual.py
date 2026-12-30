#!/usr/bin/env python3
"""Checks the manual against the app's own data. Run it after any change:

    python3 docs/manual/tools/check_manual.py docs/manual

It fails when a chapter, link, menu path, drawing or picture does not exist; when a command of any menu has no entry in the
menu chapters; when a processor has no section; and when a control of a processor is not described.
"""
import json, os, re, sys, glob
site = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
R = lambda *p: os.path.join(site, *p)
J = lambda p: json.load(open(R(p), encoding='utf-8'))
bad, soft = [], []
manual, menus, fx, shots = J('manual.json'), J('ref/menus.json'), J('ref/fx.json'), J('ref/shots.json')
slug = lambda s: re.sub(r'^-|-$', '', re.sub(r'[^a-z0-9]+', '-', s.lower()))[:60]
clean = lambda s: re.sub(r'[\[\]{}*`]', '', s).strip()
chapters = [c for p in manual['parts'] for c in p['chapters']]
ids = {c['id'] for c in chapters}
if len(ids) != len(chapters): bad.append('two chapters share an id')
text = {}
for c in chapters:
    p = R('chapters', c['file'])
    if not os.path.exists(p): bad.append(f"{c['id']}: {c['file']} is missing"); continue
    text[c['id']] = open(p, encoding='utf-8').read()
    if c.get('art') and not os.path.exists(R(c['art'])): bad.append(f"{c['id']}: {c['art']} is missing")
unused = {os.path.basename(f) for f in glob.glob(R('chapters', '*.md'))} - {c['file'] for c in chapters}
if unused: bad.append(f'chapter files that no part lists: {sorted(unused)}')

# headings
heads = {}
for i, t in text.items():
    s = set()
    for h in re.findall(r'^#{2,3}\s+(.*)$', re.sub(r'```.*?```', '', t, flags=re.S), re.M):
        x = slug(clean(h)) or 'section'
        while x in s: x += '-2'
        s.add(x)
    heads[i] = s

# menu paths: {{Menu > Sub > Item}}
paths, commands = set(), []
norm = lambda s: re.sub(r'\s+', ' ', s).strip()
def walk(items, p):
    for x in items:
        n = x.get('sub') or x.get('name')
        if not n: continue
        q = p + (norm(n),)
        paths.add(' > '.join(q))
        if 'items' in x: walk(x['items'], q)
        if 'name' in x or not x.get('items'): commands.append(' > '.join(q))
for m in menus['menus']: paths.add(m['menu']); walk(m['items'], (m['menu'],))
tops = {m['menu'] for m in menus['menus']} | {'Settings', '+'}
nmp = 0
for i, t in text.items():
    for m in re.findall(r'\{\{([^}\n]+)\}\}', t):
        nmp += 1; q = ' > '.join(norm(x) for x in m.split('>'))
        top = q.split(' > ')[0]
        if top in ('Settings', '+'): continue
        if top not in tops: bad.append(f'{i}: "{q}" starts at no menu')
        elif q not in paths: bad.append(f'{i}: the menus have no "{q}"')

# links
for i, t in text.items():
    for a in re.findall(r'\]\(#([^)]+)\)', t):
        ch, _, sec = a.partition('--')
        if ch not in ids: bad.append(f'{i}: link to no chapter #{a}')
        elif sec and sec not in heads[ch]: bad.append(f'{i}: link to no section #{a}')
    for f in re.findall(r'data-(?:fig|img)="([^"]+)"', t):
        if not os.path.exists(R(f)): bad.append(f'{i}: {f} is missing')
    for f in re.findall(r'data-shot="([^"]+)"', t):
        if f.startswith('win-menu-'):
            if ' > '.join(f[9:].split('--')) not in {' > '.join(slug(x) for x in q.split(' > ')) for q in paths}: bad.append(f'{i}: no menu for {f}')
        elif f + '-paper' not in shots and f + '-ink' not in shots: soft.append(f'{i}: no picture {f}')

# every command has an entry, on its own or in a table or a sentence of the menu chapters
menu_text = ' '.join(t for i, t in text.items() if i.startswith('menu-'))
flat = norm(re.sub(r'[*`|]', ' ', menu_text)).lower()
entries = {norm(' > '.join(y.strip() for y in x.split('>'))) for x in re.findall(r'^###\s+\{\{([^}]+)\}\}', menu_text, re.M)}
# menus that are one setting with a list of values: an entry for the setting covers its values
CHOICES = ('Language', 'Make Bed', 'Interface Colors', 'Reference Level', 'Overs', 'Window Configurations', 'Text Size')
for c in commands:
    last = c.split(' > ')[-1]
    up = c.split(' > ')[-2]
    if up in CHOICES and up.lower() in flat: continue
    if c in entries: continue
    if last.lower().rstrip('.') in flat or norm(last.split(' (')[0].split(': ')[0]).lower().rstrip('.') in flat: continue
    bad.append(f'no entry for the command {c}')

# every processor has a section, and every control a line that says what it does
common = {'bypass', 'in', 'inOn', 'out', 'outOn'}
ncontrols = 0
blocks = {}
for i, t in text.items():
    for pid, body in re.findall(r'```fx (\S+)\n(.*?)```', t, re.S): blocks[pid] = blocks.get(pid, '') + '\n' + body      # (a section may have several tables)
for p in fx:
    if not p['at']: bad.append(f"{p['name']} has no section"); continue
    if p['id'] not in blocks: bad.append(f"{p['name']} has no table of controls"); continue
    rows = [[x.strip() for x in l.split('|')] for l in blocks[p['id']].strip().split('\n') if l.strip()]
    pats = [(re.compile('^(?:' + '|'.join(re.sub(r'[*?]', r'\\d+', re.escape(a.strip()).replace(r'\*', '*').replace(r'\?', '?')) for a in r[0].split(',')) + ')$'), r) for r in rows]
    hit = set()
    for q in p['params']:
        if q['id'] in common: continue
        ncontrols += 1
        r = next((k for k, (rx, _) in enumerate(pats) if rx.match(q['id'])), None)
        if r is None: bad.append(f"{p['name']}: {q['name']} ({q['id']}) is not described")
        else: hit.add(r)
    for k, (_, r) in enumerate(pats):
        if k not in hit: bad.append(f"{p['name']}: the line \"{r[0]}\" matches no control")
        if len(r) < 3 or not r[2]: bad.append(f"{p['name']}: {r[1]} ({r[0]}) has a line but nothing that says what it does")

for x in soft: print('  note  ' + x)
for x in bad: print('  FAULT ' + x)
words = sum(len(re.sub(r'<[^>]+>', ' ', t).split()) for t in text.values())
print(f'{len(chapters)} chapters, {words} words, {nmp} menu paths, {len(commands)} commands, {len(fx)} processors, {ncontrols} controls, {len(shots)} pictures: {len(bad)} faults, {len(soft)} notes')
sys.exit(1 if bad else 0)
