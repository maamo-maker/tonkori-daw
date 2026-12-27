#!/usr/bin/env python3
"""Adds a few pictures to the manual, or takes them again, without the whole run.

    TONKORI_MANUAL_ONLY="Window: routing,Window: spectral" ... --robot manual dir=RUN
    python3 docs/manual/tools/add_shots.py RUN docs/manual

Of the pictures in RUN/pics, those that a chapter shows are put in shots/ and their sizes in ref/shots.json. The rest stay."""
import glob, json, os, re, sys
from PIL import Image

run, site = sys.argv[1:3]
manual = json.load(open(os.path.join(site, 'manual.json'), encoding='utf-8'))
used = set()
for part in manual['parts']:
    for c in part['chapters']:
        used |= set(re.findall(r'data-shot="([^"]+)"', open(os.path.join(site, 'chapters', c['file']), encoding='utf-8').read()))
path = os.path.join(site, 'ref', 'shots.json')
text = open(path, encoding='utf-8').read()
sizes = json.loads(text)
for f in sorted(glob.glob(os.path.join(run, 'pics', '*.png'))):
    b = os.path.basename(f)[:-4]
    if re.sub(r'-(paper|ink)$', '', b) not in used or not b.endswith(('-paper', '-ink')): continue
    im = Image.open(f).convert('RGB')
    w, h = im.width / 2, im.height / 2                     # the pictures are taken at twice the size
    cap = 2000 if b.startswith('main') else 1440
    if im.width > cap: im = im.resize((cap, round(im.height * cap / im.width)), Image.LANCZOS)
    im.save(os.path.join(site, 'shots', b + '.webp'), quality=80, method=5)
    print(('again  ' if b in sizes else 'new    ') + b)
    sizes[b] = [round(w), round(h)]
compact = '\n' not in text.strip()
open(path, 'w', encoding='utf-8').write(json.dumps(sizes, ensure_ascii=False, **({'separators': (',', ':')} if compact else {'indent': 1})))
