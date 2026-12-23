#!/usr/bin/env python3
"""Assembles the manual's site folder from the Tonkori DAW source tree: the page (from its template, with the
app's Paper and Ink colours and the tree mark), the app's own images, and the chapter-opening plates cut from
the loading image's elements (tools/splash/gen_splash.py draws them; they are redrawn here one at a time).

usage: assemble.py <repo root> <manual site folder>      (run tools/build_ref.py first)
"""
import os, re, sys, shutil, subprocess, io, contextlib

root, site = sys.argv[1], sys.argv[2]
here = os.path.dirname(os.path.abspath(__file__))
img = os.path.join(site, 'img'); os.makedirs(img, exist_ok=True)

# ---- the page
tpl = open(os.path.join(here, 'index.template.html'), encoding='utf-8').read()
tokens = open(os.path.join(site, 'ref', 'base-tokens.txt'), encoding='utf-8').read()
tokens = '\n'.join(l for l in tokens.splitlines() if not l.startswith('/*'))
tree = open(os.path.join(root, 'resources', 'tree-mark.svg'), encoding='utf-8').read()
d = re.search(r'<path d="([^"]+)"', tree).group(1)
vb = re.search(r'viewBox="([^"]+)"', tree).group(1)
page = tpl.replace('/*TOKENS*/', tokens).replace('viewBox="0 0 400 494"', f'viewBox="{vb}"').replace('/*TREE*/', d)
open(os.path.join(site, 'index.html'), 'w', encoding='utf-8').write(page)

# ---- the app's own images
shutil.copy(os.path.join(root, 'resources', 'splash.svg'), os.path.join(img, 'splash.svg'))
shutil.copy(os.path.join(root, 'resources', 'tree-mark.svg'), os.path.join(img, 'tree-mark.svg'))
mics = os.path.join(root, 'resources', 'mics')
names = ['moonstone', 'carnelian', 'jade', 'hematite', 'onyx', 'citrine', 'topaz', 'beryl', 'zircon', 'slate', 'amber', 'obsidian', 'basalt', 'granite', 'galena', 'graphite']
ports = [os.path.join(mics, 'portraits', n + '.jpg') for n in names if os.path.exists(os.path.join(mics, 'portraits', n + '.jpg'))]
subprocess.run(['montage', *ports, '-tile', '8x2', '-geometry', '260x360+0+0', '-background', '#121311', '-quality', '82', os.path.join(img, 'lapidary-portraits.jpg')], check=True)

# ---- plates from the loading image: run its generator with place() recording each element
gen = open(os.path.join(root, 'tools', 'splash', 'gen_splash.py'), encoding='utf-8').read()
gen = gen.replace("open(sys.argv[1], 'w').write(svg)", '').replace('print(len(svg))', '')
RECORD = "ELEMENTS = []\ndef place(x, y, w, h, label, body, extra=''):\n    ELEMENTS.append((label, w, h, body))\n    return ''\n"
gen, n = re.subn(r"def place\(x, y, w, h, label, body, extra=''\):\n    return [^\n]+\n", lambda m: RECORD, gen)
assert n == 1, 'gen_splash.py: place() has changed'
ns = {'__file__': os.path.join(root, 'tools', 'splash', 'gen_splash.py'), '__name__': 'splash'}
with contextlib.redirect_stdout(io.StringIO()):
    exec(compile(gen, 'gen_splash.py', 'exec'), ns)
elements = {label: (w, h, body) for label, w, h, body in ns['ELEMENTS'] if label}

W, H, INK, TXT = 1200, 300, '#121311', '#e8e4da'
def plate(name, parts):
    """parts: (label, scale, x, y, rotate) placed on a 1200 x 300 ground with the loading image's construction grid."""
    g = [f'<rect width="{W}" height="{H}" fill="{INK}"/>']
    g += [f'<line x1="{x}" y1="0" x2="{x}" y2="{H}" stroke="{TXT}" stroke-opacity=".035"/>' for x in range(24, W, 24)]
    g += [f'<line x1="0" y1="{y}" x2="{W}" y2="{y}" stroke="{TXT}" stroke-opacity=".035"/>' for y in range(24, H, 24)]
    g += [f'<path d="M0 {H}L{W} 0" stroke="{TXT}" stroke-opacity=".04"/>', f'<circle cx="{W/2}" cy="{H/2}" r="213" fill="none" stroke="{TXT}" stroke-opacity=".035"/>']
    for label, scale, x, y, rot in parts:
        w, h, body = elements[label]
        t = f'translate({x},{y})' + (f' rotate({rot})' if rot else '') + f' scale({scale})'
        g.append(f'<g transform="{t}">{body}</g>')
    svg = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}">' + ''.join(g) + '</svg>\n'
    open(os.path.join(img, name), 'w', encoding='utf-8').write(svg)

L = {k.split(',')[0].split(' ')[0].lower(): k for k in elements}
find = lambda start: next(k for k in elements if k.lower().startswith(start))
piano, clip, harm, mixer, tonkori, mic, dome, logo, kelvin = (find(s) for s in
    ('piano roll', 'audio clip', 'harmonics', 'mixer strips', 'a tonkori', 'microphone', 'immersive', 'tonkori logo', 'kelvin'))
size = lambda k: elements[k][:2]
def centred(k, scale, cx=W / 2, cy=H / 2): w, h = size(k); return (k, scale, cx - w * scale / 2, cy - h * scale / 2, 0)

# the tonkori lies along the plate (it is 96 x 690 standing)
tw, th = size(tonkori); s = 1.5
plate('plate-tonkori.svg', [(tonkori, s, W / 2 - th * s / 2, H / 2 + tw * s / 2, -90)])
plate('plate-clip.svg', [centred(clip, 2.2)])
plate('plate-piano.svg', [centred(piano, 1.42)])
plate('plate-harmonics.svg', [centred(harm, 1.45)])
plate('plate-mixer.svg', [centred(mixer, 1.1, W / 2 - 220), centred(mixer, 1.1, W / 2 - 60), centred(mixer, 1.1, W / 2 + 100), centred(mixer, 1.1, W / 2 + 260)])
plate('plate-microphone.svg', [centred(mic, 1.12, W / 2), centred(clip, 1.3, W / 2 - 360), centred(clip, 1.3, W / 2 + 360)])
plate('plate-dome.svg', [centred(dome, 1.12)])
plate('plate-tree.svg', [centred(logo, 0.9)])
plate('plate-kelvin.svg', [centred(kelvin, 2.6)])
print('page, images and', len([f for f in os.listdir(img) if f.startswith('plate-')]), 'plates written to', site)

# ---- a guard for whoever updates the manual: the edition on the cover must name the build the tables were read from
import json
try:
    src = json.load(open(os.path.join(site, 'ref', 'edition.json'), encoding='utf-8'))
    man = json.load(open(os.path.join(site, 'manual.json'), encoding='utf-8'))['edition']
    if (man.get('build'), man.get('version')) != (src.get('build'), src.get('version')):
        print(f"NOTE: manual.json says version {man.get('version')}, build {man.get('build')}; the source is version "
              f"{src.get('version')}, build {src.get('build')}. Bring manual.json's edition and changes up to date.")
except FileNotFoundError:
    pass
