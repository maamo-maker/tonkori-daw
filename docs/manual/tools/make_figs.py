#!/usr/bin/env python3
"""Draws the manual's plans and diagrams into <site>/fig/. They are line drawings in the manner of a
building's plans: every measure is the app's own (src/ui/Theme.h, the Modulor ladders) and every colour comes
from the page's scheme through CSS classes (ln, hl, pl, lt, oc, rc, t0...), so they change with the scheme.

usage: make_figs.py <manual site folder>
"""
import os, sys, math

site = sys.argv[1]
out = os.path.join(site, 'fig'); os.makedirs(out, exist_ok=True)

def save(name, w, h, body):
    open(os.path.join(out, name), 'w', encoding='utf-8').write(
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}">' + ''.join(body) + '</svg>\n')

R = lambda x, y, w, h, c='pl', rx=0, extra='': f'<rect x="{x}" y="{y}" width="{w}" height="{h}" class="{c}"' + (f' rx="{rx}"' if rx else '') + extra + '/>'
L = lambda x1, y1, x2, y2, c='hl': f'<line x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}" class="{c}"/>'
T = lambda x, y, s, c='': f'<text x="{x}" y="{y}"' + (f' class="{c}"' if c else '') + f'>{s}</text>'
P = lambda d, c='ln': f'<path d="{d}" class="{c}"/>'

def dim_h(x1, x2, y, label, tick=4):
    """a horizontal dimension line with end ticks and its figure"""
    return L(x1, y, x2, y, 'dim') + L(x1, y - tick, x1, y + tick, 'dim') + L(x2, y - tick, x2, y + tick, 'dim') + T((x1 + x2) / 2, y - 4, label, 'sm mid')
def dim_v(x, y1, y2, label, tick=4, side=1):
    return L(x, y1, x, y2, 'dim') + L(x - tick, y1, x + tick, y1, 'dim') + L(x - tick, y2, x + tick, y2, 'dim') + \
           (T(x + 7, (y1 + y2) / 2 + 3, label, 'sm') if side > 0 else T(x - 7, (y1 + y2) / 2 + 3, label, 'sm end'))

# ---------------------------------------------------------------- 1. the Edit window, in plan (half size of 1440 x 900)
b = []; ox, oy, W, H = 60, 40, 620, 400          # the window drawn at 620 x 400 for 1440 x 928 or so: scale s
s = W / 1440
skin, tb1, tb2, ruler, head, insp, dock, status = 3 * s, 53 * s, 33 * s, 53 * s, 226 * s, 296 * s, 296 * s, 27 * s
b.append(R(ox, oy, W, H, 'fo'))
b.append(f'<rect x="{ox}" y="{oy}" width="{W}" height="{max(1.5, skin):.1f}" class="oc"/>')
y = oy + skin
b.append(R(ox, y, W, tb1)); b.append(T(ox + 8, y + tb1 / 2 + 4, 'Transport bar', 'lab')); y += tb1
b.append(R(ox, y, W, tb2)); b.append(T(ox + 8, y + tb2 / 2 + 4, 'Tool bar', 'lab')); y += tb2
bottom = oy + H - status
b.append(R(ox, bottom, W, status)); b.append(T(ox + 8, bottom + status / 2 + 3.5, 'Status bar', 'sm'))
dy = bottom - dock
b.append(R(ox, dy, W, dock)); b.append(T(ox + 8, dy + 18, 'Mixer, docked (or the MIDI editor)', 'lab'))
for i in range(14):
    b.append(R(ox + 8 + i * 30, dy + 28, 26, dock - 38, 'fo'))
ix = ox + W - insp
b.append(R(ix, y, insp, dy - y)); b.append(T(ix + 8, y + 18, 'Inspector', 'lab'))
b.append(R(ox, y, W - insp, ruler)); b.append(T(ox + head + 8, y + 15, 'Ruler: markers, tempo, loop', 'lab'))
for i in range(1, 17):
    x = ox + head + i * (W - insp - head) / 17
    b.append(L(x, y + ruler - (8 if i % 4 == 0 else 4), x, y + ruler, 'hl'))
ty = y + ruler
b.append(R(ox, y, head, dy - y)); b.append(T(ox + 8, y + 15, 'Track headers', 'lab'))
heights = [(53, 'Standard 53', 't0'), (86, 'Comfort 86', 't2'), (33, 'Compact 33', 't4'), (140, 'Focus 140', 't1')]
x0, lane_w = ox + head, W - insp - head
for hgt, name, col in heights:
    hh = hgt * s
    if ty + hh > dy: break
    b.append(L(ox, ty + hh, ox + W - insp, ty + hh, 'fl'))
    b.append(f'<rect x="{ox}" y="{ty:.1f}" width="3" height="{hh:.1f}" class="{col}"/>')
    b.append(T(ox + 10, ty + min(hh, 22) / 2 + 3.5, name, 'sm'))
    cw = lane_w * (0.34 if hgt != 33 else 0.2)
    b.append(f'<rect x="{x0 + 14:.1f}" y="{ty + 2:.1f}" width="{cw:.1f}" height="{hh - 4:.1f}" rx="2" class="{col}" opacity=".55"/>')
    ty += hh
b.append(R(x0 + lane_w * .5, y + ruler, lane_w * .16, dy - y - ruler, 'lt'))
b.append(T(x0 + lane_w * .66 + 6, dy - 6, 'time selection', 'sm'))
b.append(dim_h(ox, ox + head, oy + H + 16, '226'))
b.append(dim_h(ix, ox + W, oy + H + 16, '296'))
b.append(dim_v(ox + W + 14, oy + skin, oy + skin + tb1, '53'))
b.append(dim_v(ox + W + 14, oy + skin + tb1, oy + skin + tb1 + tb2, '33'))
b.append(dim_v(ox + W + 14, oy + skin + tb1 + tb2, oy + skin + tb1 + tb2 + ruler, '53'))
b.append(dim_v(ox + W + 14, dy, bottom, '296'))
b.append(dim_v(ox + W + 14, bottom, oy + H, '27'))
b.append(T(ox, oy - 10, 'Skin light, 3: the master level as light', 'sm'))
save('edit-window.svg', 740, 470, b)

# ---------------------------------------------------------------- 2. the Smart Tool's places on a clip
b = []; x, y, w, h = 110, 50, 500, 150
b.append(R(x, y, w, h, 'pl', 3)); b.append(f'<rect x="{x}" y="{y}" width="{w}" height="14" class="t2" opacity=".8"/>')
b.append(P(f'M{x} {y + h} C{x + 40} {y + h} {x + 50} {y + 20} {x + 70} {y + 14}', 'ln dash'))
b.append(P(f'M{x + w} {y + h} C{x + w - 40} {y + h} {x + w - 50} {y + 20} {x + w - 70} {y + 14}', 'ln dash'))
b.append(L(x, y + h / 2 + 7, x + w, y + h / 2 + 7, 'fl'))
for cx in (x + 12, x + w - 12):
    b.append(f'<circle cx="{cx}" cy="{y + 22}" r="9" class="lt"/>')
b.append(R(x - 5, y + 40, 10, h - 50, 'lt')); b.append(R(x + w - 5, y + 40, 10, h - 50, 'lt'))
b.append(T(x + w / 2, y + 52, 'Upper half: select time', 'lab mid')); b.append(T(x + w / 2, y + 68, 'as the Range tool', 'sm mid'))
b.append(T(x + w / 2, y + 112, 'Lower half: move the clip', 'lab mid')); b.append(T(x + w / 2, y + 128, 'as the Grab tool; Option copies', 'sm mid'))
b.append(L(x + 12, y + 13, x + 12, y - 5, 'dim')); b.append(T(x, y - 23, 'Top corner: fade', 'lab')); b.append(T(x, y - 10, 'Option-drag bends it', 'sm'))
b.append(L(x + w - 12, y + 13, x + w - 12, y - 5, 'dim')); b.append(T(x + w, y - 23, 'Top corner: fade', 'lab end')); b.append(T(x + w, y - 10, 'double-click: fade editor', 'sm end'))
b.append(L(x - 5, y + 100, x - 30, y + 100, 'dim')); b.append(T(x - 34, y + 98, 'Edge: trim', 'lab end')); b.append(T(x - 34, y + 111, 'Option-drag', 'sm end')); b.append(T(x - 34, y + 122, 'stretches', 'sm end'))
b.append(L(x + w + 5, y + 100, x + w + 30, y + 100, 'dim')); b.append(T(x + w + 34, y + 98, 'Edge: trim', 'lab'))
save('smart-tool.svg', 720, 230, b)

# ---------------------------------------------------------------- 3. source-destination editing, four points
b = []; x0, w = 110, 560
b.append(T(20, 62, 'Source', 'lab')); b.append(T(20, 76, 'the takes', 'sm'))
b.append(T(20, 172, 'Destination', 'lab')); b.append(T(20, 186, 'the master', 'sm'))
b.append(R(x0, 40, w, 50, 'fo')); b.append(R(x0, 150, w, 50, 'fo'))
for i, (cx, cw, col) in enumerate([(0, 180, 't0'), (190, 200, 't0'), (400, 160, 't0')]):
    b.append(f'<rect x="{x0 + cx}" y="44" width="{cw}" height="42" rx="2" class="{col}" opacity=".45"/>'); b.append(T(x0 + cx + 6, 58, f'Take {i + 1}', 'sm'))
b.append(f'<rect x="{x0}" y="154" width="250" height="42" rx="2" class="t2" opacity=".45"/>'); b.append(T(x0 + 6, 168, 'Master so far', 'sm'))
si, so, di, do = x0 + 230, x0 + 340, x0 + 250, x0 + 360
b.append(R(si, 40, so - si, 50, 'lt')); b.append(R(di, 150, do - di, 50, 'lt'))
for xx, yy, lab, key in ((si, 40, 'S In', 'Ctrl 1'), (so, 40, 'S Out', 'Ctrl 2'), (di, 150, 'D In', 'Ctrl 3'), (do, 150, 'D Out', 'Ctrl 4')):
    b.append(L(xx, yy - 14, xx, yy + 50, 'ln')); b.append(R(xx - (0 if 'In' in lab else 34), yy - 26, 34, 13, 'pl', 2))
    b.append(T(xx + (17 if 'In' in lab else -17), yy - 16, lab, 'sm mid')); b.append(T(xx + (17 if 'In' in lab else -17), yy + 66, key, 'sm mid'))
b.append(P(f'M{(si + so) / 2} 92 L{(di + do) / 2} 146', 'ln')); b.append(P(f'M{(di + do) / 2 - 5} 138 L{(di + do) / 2} 146 L{(di + do) / 2 + 6} 139', 'ln'))
b.append(T(do + 14, 124, 'Ctrl Return: overwrite', 'sm'))
b.append(T(do + 14, 136, 'Ctrl Shift Return: insert', 'sm'))
save('source-destination.svg', 720, 232, b)

# ---------------------------------------------------------------- 4. where another track can be recorded from
b = []; y = 70
boxes = [(30, 90, 'Clips', 'as they play'), (190, 110, 'Plug-ins', 'the inserts'), (370, 130, 'Fader, pan, mute', 'the mixer'), (570, 110, 'Output', 'bus or device')]
for x, w, a, c in boxes:
    b.append(R(x, y, w, 44, 'pl', 3)); b.append(T(x + w / 2, y + 20, a, 'lab mid')); b.append(T(x + w / 2, y + 34, c, 'sm mid'))
for (x, w, _, _), (x2, _, _, _) in zip(boxes, boxes[1:]):
    b.append(L(x + w, y + 22, x2, y + 22, 'ln')); b.append(P(f'M{x2 - 6} {y + 18} L{x2} {y + 22} L{x2 - 6} {y + 26}', 'ln'))
for tx, name, note in ((155, 'Pre FX', 'before its plug-ins'), (335, 'Post FX', 'after them, before its fader'), (535, 'Post Mixer', 'after fader, pan and mute')):
    b.append(L(tx, y + 22, tx, y + 92, 'ln dash')); b.append(f'<circle cx="{tx}" cy="{y + 22}" r="4" class="ink"/>')
    b.append(R(tx - 46, y + 92, 92, 20, 'lt', 2)); b.append(T(tx, y + 106, name, 'lab mid')); b.append(T(tx, y + 128, note, 'sm mid'))
b.append(T(30, 40, 'The source track', 'lab')); b.append(T(680, 40, 'The recording track takes its input from one of the three taps.', 'sm end'))
save('record-taps.svg', 720, 206, b)

# ---------------------------------------------------------------- 5. the mixer as a desk, in plan
b = []; ox, oy, W, H = 30, 30, 660, 330; side = 150
b.append(R(ox, oy, W, H, 'fo')); b.append(R(ox, oy, W, 26)); b.append(T(ox + 8, oy + 17, 'Top bar: the mixer\'s name', 'sm'))
b.append(R(ox + 250, oy + 5, 150, 16, 'lt', 2)); b.append(T(ox + 325, oy + 16.5, 'display: which mix', 'sm mid'))
bands = [('Tracks and inputs', 't0', 128, 13), ('Buses and returns', 't2', 88, 6), ('Outputs', 't1', 82, 3)]
y = oy + 26
for name, col, hgt, n in bands:
    b.append(R(ox, y, W - side, hgt, 'fo')); b.append(R(ox, y, W - side, 16)); b.append(T(ox + 8, y + 11.5, name, 'lab'))
    b.append(T(ox + W - side - 8, y + 11.5, 'Fold', 'sm end'))
    for i in range(n):
        sx = ox + 8 + i * 37
        b.append(R(sx, y + 22, 32, hgt - 28, 'pl', 1)); b.append(f'<rect x="{sx}" y="{y + 22}" width="32" height="3" class="{col}"/>')
        b.append(L(sx + 22, y + 34, sx + 22, y + hgt - 12, 'hl')); b.append(R(sx + 6, y + hgt - 30 - (i * 7) % 20, 12, 6, 'fo', 1))
    y += hgt
sx = ox + W - side
b.append(R(sx, oy + 26, side, 190)); b.append(T(sx + 8, oy + 43, 'Control Room', 'lab'))
b.append(R(sx + 8, oy + 52, side - 16, 34, 'lt', 2)); b.append(T(sx + side / 2, oy + 66, 'display: main output,', 'sm mid')); b.append(T(sx + side / 2, oy + 78, 'level, reference, over', 'sm mid'))
b.append(T(sx + 8, oy + 106, 'loudness meter', 'sm'))
for i in range(5): b.append(R(sx + 8 + i * 12, oy + 114, 8, 90 - i * 8, 'fo'))
b.append(R(sx, oy + 216, side, H - 216)); b.append(T(sx + 8, oy + 233, 'Sidebar', 'lab'))
for i, t in enumerate(('Wide', 'Fold inserts', 'Fold sends', 'RMS +3 dB', 'Overs')): b.append(T(sx + 8, oy + 250 + i * 14, t, 'sm'))
save('desk.svg', 720, 380, b)

# ---------------------------------------------------------------- 6. one strip, in elevation
b = []; x, y, w = 250, 24, 128
parts = [('Name tile', 'the track\'s colour along its top', 26), ('Routing', 'input and output', 22), ('Inserts', 'four slots', 60), ('Sends', '', 34),
         ('Pan', '', 24), ('Mute and solo', '', 22), ('Record and input monitoring', '', 22), ('Fader, scale and meter', 'travel 200', 150), ('Level and peak', 'figures', 26), ('Fold arrow', 'the strip folds to its meter', 16)]
yy = y
for i, (name, note, hgt) in enumerate(parts):
    b.append(R(x, yy, w, hgt, 'pl'))
    if i == 0: b.append(f'<rect x="{x}" y="{yy}" width="{w}" height="4" class="t0"/>')
    if name == 'Inserts':
        for k in range(4): b.append(R(x + 8, yy + 5 + k * 13.5, w - 16, 10, 'fo', 1))
    if name == 'Sends':
        for k in range(2): b.append(R(x + 8, yy + 5 + k * 13.5, w - 16, 10, 'fo', 1))
    if name == 'Pan': b.append(f'<circle cx="{x + w / 2}" cy="{yy + hgt / 2}" r="8" class="fo"/>'); b.append(L(x + w / 2, yy + hgt / 2, x + w / 2 + 4, yy + hgt / 2 - 7, 'ln'))
    if name == 'Mute and solo': b.append(R(x + 14, yy + 4, 44, 14, 'fo', 2)); b.append(T(x + 36, yy + 14.5, 'M', 'sm mid')); b.append(R(x + 70, yy + 4, 44, 14, 'fo', 2)); b.append(T(x + 92, yy + 14.5, 'S', 'sm mid'))
    if name.startswith('Record'): b.append(f'<circle cx="{x + 36}" cy="{yy + 11}" r="6" class="rc"/>'); b.append(R(x + 70, yy + 4, 44, 14, 'fo', 2)); b.append(T(x + 92, yy + 14.5, 'In', 'sm mid'))
    if name.startswith('Fader'):
        fx = x + 40; b.append(L(fx, yy + 10, fx, yy + hgt - 10, 'hl'))
        for k in range(7):
            ly = yy + 12 + k * (hgt - 24) / 6; b.append(L(fx - 10, ly, fx - 4, ly, 'hl'))
            if k == 2: b.append(T(fx - 14, ly + 3, '0 dB', 'sm end'))
        b.append(R(fx - 9, yy + 12 + 2 * (hgt - 24) / 6 - 6, 18, 12, 'fo', 2))
        mx = x + 86
        for k in range(22):
            cy = yy + hgt - 12 - k * (hgt - 24) / 21; cls = 'rc' if k >= 20 else ('oc' if k >= 13 else ('i2' if k < 10 else 'off'))
            b.append(f'<circle cx="{mx}" cy="{cy:.1f}" r="2" class="{cls}"/>'); b.append(f'<circle cx="{mx + 9}" cy="{cy:.1f}" r="2" class="{"i2" if k < 8 else "off"}"/>')
    if name == 'Level and peak': b.append(T(x + 40, yy + 17, 'level', 'sm mid')); b.append(T(x + 92, yy + 17, 'peak', 'sm mid'))
    if name == 'Fold arrow': b.append(P(f'M{x + w / 2 - 5} {yy + 6} L{x + w / 2} {yy + 11} L{x + w / 2 + 5} {yy + 6}', 'ln'))
    side = -1 if i % 2 == 0 else 1
    lx = x - 14 if side < 0 else x + w + 14
    b.append(L(x if side < 0 else x + w, yy + hgt / 2, lx, yy + hgt / 2, 'dim'))
    b.append(T(lx - 4 if side < 0 else lx + 4, yy + hgt / 2 + (0 if note else 4), name, 'lab end' if side < 0 else 'lab'))
    if note: b.append(T(lx - 4 if side < 0 else lx + 4, yy + hgt / 2 + 13, note, 'sm end' if side < 0 else 'sm'))
    yy += hgt
b.append(dim_h(x, x + w, yy + 18, '64 (88 wide, 20 folded)'))
save('strip.svg', 720, yy + 30, b)

# ---------------------------------------------------------------- 7. the perforated meter and its three zones
b = []; x0, y0, n = 60, 60, 60; step = 10
def db_at(i): return -60 + i                      # one dot a dB, -60 to 0
for row in range(2):
    lit = 49 if row == 0 else 44
    for i in range(n + 1):
        d = db_at(i); cls = 'off'
        if i <= lit: cls = 'rc' if d > -3 else ('oc' if d >= -18 else 'i2')
        b.append(f'<circle cx="{x0 + i * step}" cy="{y0 + row * 14}" r="3" class="{cls}"/>')
b.append(L(x0 + 54 * step, y0 - 9, x0 + 54 * step, y0 + 23, 'ln')); b.append(T(x0 + 54 * step, y0 - 14, 'peak hold', 'sm mid'))
for d in (-60, -48, -36, -24, -18, -12, -6, -3, 0):
    xx = x0 + (d + 60) * step; b.append(L(xx, y0 + 30, xx, y0 + 36, 'hl')); b.append(T(xx, y0 + 49, str(d).replace('-', '−'), 'mid'))
b.append(T(x0 + 30 * step, y0 + 49, 'dBFS', 'sm mid'))
z = y0 + 70
b.append(dim_h(x0, x0 + 42 * step - 3, z, 'below −18: ink')); b.append(dim_h(x0 + 42 * step + 3, x0 + 57 * step - 3, z, '−18 to −3: ochre')); b.append(dim_h(x0 + 57 * step + 3, x0 + 60 * step, z, ''))
b.append(T(x0 + 60 * step, z + 16, 'above −3: vermilion', 'sm end'))
save('meter.svg', 720, 156, b)

# ---------------------------------------------------------------- 8. the five automation modes
b = []; names = [('Read', 'plays the lane'), ('Touch', 'writes while you hold'), ('Latch', 'holds until Stop'), ('Write', 'writes the whole pass'), ('Trim', 'your move is an offset')]
cw, ch, gap = 124, 84, 16
base = lambda t: 50 - 22 * math.sin(t * math.pi * 1.2) - 8 * t
for k, (name, note) in enumerate(names):
    x = 20 + k * (cw + gap); y = 34
    b.append(R(x, y, cw, ch, 'fo'))
    pts = [(x + t * cw, y + base(t) + 14) for t in [i / 30 for i in range(31)]]
    b.append(P('M' + ' L'.join(f'{px:.1f} {py:.1f}' for px, py in pts), 'hl'))
    t1, t2 = 0.3, 0.62
    def seg(f, a, c): return P('M' + ' L'.join(f'{x + t * cw:.1f} {y + f(t):.1f}' for t in [a + (c - a) * i / 20 for i in range(21)]), 'ln') .replace('class="ln"', 'class="ln" stroke-width="2"')
    if name == 'Touch': b.append(seg(lambda t: 30, t1, t2))
    if name == 'Latch': b.append(seg(lambda t: 30, t1, 1.0))
    if name == 'Write': b.append(seg(lambda t: 30 if t > t1 else base(0) + 14, 0.0, 1.0))
    if name == 'Trim': b.append(seg(lambda t: base(t) + 14 - (14 if t1 <= t <= t2 else 0), 0.0, 1.0))
    if name != 'Read':
        for tt, lab in ((t1, 'touch'), (t2, 'release')):
            if name == 'Write' and lab == 'release': continue
            b.append(L(x + tt * cw, y, x + tt * cw, y + ch, 'dim dash')); b.append(T(x + tt * cw, y + ch + 11, lab, 'sm mid'))
    b.append(T(x, y - 8, name, 'lab')); b.append(T(x, y + ch + 26, note, 'sm'))
save('automation-modes.svg', 720, 156, b)

# ---------------------------------------------------------------- 9. the render rule of decomposition
b = []; x0, w = 150, 420
rows = [('The original', 'always the source of truth', 't7', None), ('− edited notes, as they were', 'taken out of the original', 't3', 'minus'),
        ('+ edited notes, resynthesized', 'put back as you changed them', 't0', 'plus'), ('= what plays', 'bit for bit where untouched', 't2', 'out')]
import random; random.seed(5)
env = [0.35 + 0.6 * abs(math.sin(i * 0.21)) * (0.6 + 0.4 * random.random()) for i in range(84)]
for r, (name, note, col, kind) in enumerate(rows):
    y = 26 + r * 58; b.append(T(20, y + 20, name, 'lab')); b.append(T(20, y + 34, note, 'sm'))
    b.append(R(x0 + 60, y, w, 44, 'fo'))
    for i, e in enumerate(env):
        xx = x0 + 60 + i * 5 + 1; edited = 30 <= i < 46
        if kind in ('minus', 'plus') and not edited: continue
        hgt = e * 36 * (0.8 if kind == 'plus' else 1)
        cls = col if kind != 'out' else ('t0' if edited else 't7')
        b.append(f'<rect x="{xx}" y="{y + 22 - hgt / 2:.1f}" width="3" height="{hgt:.1f}" class="{cls}"/>')
    if kind is None or kind == 'out': b.append(R(x0 + 60 + 30 * 5, y, 16 * 5, 44, 'lt'))
b.append(T(x0 + 60 + 38 * 5, 26 + 4 * 58 + 2, 'the only place an artifact can appear', 'sm mid'))
save('render-rule.svg', 720, 26 + 4 * 58 + 12, b)

print(len(os.listdir(out)), 'drawings written to', out)
