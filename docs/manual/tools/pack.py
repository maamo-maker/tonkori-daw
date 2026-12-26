#!/usr/bin/env python3
"""Packs the manual into one HTML file: the page, its script and styles, every chapter and table, the drawings, the
pictures of the app and the fonts. The file opens in any browser with no connection, so it can travel inside the app
(Help > User's Manual) or be sent to someone. The build runs this (CMakeLists.txt, target TonkoriManual).

usage: pack.py <manual site folder> <folder of the app's fonts> <out.html>
Only Python's own library is used."""
import base64, json, os, re, sys

site, fonts, out = sys.argv[1:4]
read = lambda p: open(os.path.join(site, p), encoding='utf-8').read()
b64 = lambda p: base64.b64encode(open(p, 'rb').read()).decode('ascii')
MIME = {'.webp': 'image/webp', '.svg': 'image/svg+xml', '.jpg': 'image/jpeg', '.png': 'image/png'}

manual = json.loads(read('manual.json'))
chapters = [c for part in manual['parts'] for c in part['chapters']]

# ---- the texts the reader asks for, by the path it asks with
texts = {p: read(p) for p in ['manual.json'] + ['ref/' + f for f in sorted(os.listdir(os.path.join(site, 'ref'))) if f.endswith('.json')]}
texts.update({'chapters/' + c['file']: read('chapters/' + c['file']) for c in chapters})
texts.update({'fig/' + f: read('fig/' + f) for f in sorted(os.listdir(os.path.join(site, 'fig'))) if f.endswith('.svg')})

# ---- the pictures it shows
script = read('manual.js')
wanted = {'shots/' + n + '.webp' for n in json.loads(texts['ref/shots.json'])}
wanted |= set(re.findall(r'(?:img|shots)/[\w.-]+\.(?:svg|webp|jpg|png)', script + ''.join(texts['chapters/' + c['file']] + ' ' + c.get('art', '') for c in chapters)))
absent = sorted(p for p in wanted if not os.path.exists(os.path.join(site, p)))
if absent:
    sys.exit('pack.py: the manual names pictures that are not there: ' + ', '.join(absent[:12]))
files = {p: 'data:' + MIME[os.path.splitext(p)[1]] + ';base64,' + b64(os.path.join(site, p)) for p in sorted(wanted)}

# ---- the app's own two faces, in place of the web's
FACES = [('Instrument Sans', '400', '100%', 'InstrumentSans-Regular.ttf'), ('Instrument Sans', '500', '100%', 'InstrumentSans-Medium.ttf'),
         ('Instrument Sans', '600 700', '100%', 'InstrumentSans-SemiBold.ttf'), ('Instrument Sans', '500', '87.5%', 'InstrumentSansSemiCondensed-Medium.ttf'),
         ('Geist Mono', '400', '100%', 'GeistMono-Regular.ttf'), ('Geist Mono', '500', '100%', 'GeistMono-Medium.ttf')]
faces = ''.join(f"@font-face{{font-family:'{n}';font-weight:{w};font-stretch:{s};font-display:block;src:url(data:font/ttf;base64,{b64(os.path.join(fonts, f))}) format('truetype')}}\n" for n, w, s, f in FACES)

# ---- one page
inert = lambda s: s.replace('</', '<\\/').replace('<!--', '<\\!--').replace('\u2028', '\\u2028').replace('\u2029', '\\u2029')
page = read('index.html')
def swap(pattern, new, count):
    global page
    page, n = re.subn(pattern, lambda m: new, page)
    if n != count: sys.exit(f'pack.py: index.html has changed: {n} of {count} found for {pattern}')
swap(r'<link rel="preconnect"[^>]*>\n?', '', 2)
swap(r'<link href="https://fonts\.googleapis\.com[^>]*>\n?', '<!-- Instrument Sans and Geist Mono: SIL Open Font License 1.1. marked 4.3.0: MIT License, (c) 2011-2023 Christopher Jeffrey. -->\n<style>\n' + faces + '</style>\n', 1)
swap(r'<link rel="stylesheet" href="ref/schemes\.css">', '<style>\n' + read('ref/schemes.css') + '</style>', 1)
swap(r'<script src="https://cdn\.jsdelivr\.net/npm/marked@[^"]*"></script>', '<script>\n' + read('vendor/marked.min.js').replace('</script', '<\\/script') + '</script>', 1)
data = 'window.TONKORI_MANUAL = {"text":' + inert(json.dumps(texts, ensure_ascii=False, separators=(',', ':'))) + ',"files":' + json.dumps(files, separators=(',', ':')) + '};'
swap(r'<script src="manual\.js"></script>', '<script>' + data + '</script>\n<script>\n' + script.replace('</script', '<\\/script') + '</script>', 1)
left = re.findall(r'(?:src|href)="(?!#|data:)[^"]*"', re.sub(r'<script>.*?</script>', '', page, flags=re.S))
if left: sys.exit('pack.py: the page still loads ' + ', '.join(left))

os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
with open(out + '.part', 'w', encoding='utf-8', newline='\n') as f: f.write(page)
os.replace(out + '.part', out)
print(f'{os.path.basename(out)}: {len(chapters)} chapters, {len(files)} pictures, {os.path.getsize(out) / 1048576:.1f} MB')
