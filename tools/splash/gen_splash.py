"""Draws the Tonkori splash art (resources/splash.svg) from the elements that make up Tonkori.
Run: python3 tools/splash/gen_splash.py resources/splash.svg. The words are drawn by the app (src/ui/Splash.h)."""
import math, random, json, datetime

random.seed(64)
import re, sys, os
_logo = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'src', 'ui', 'Logo.h')).read()
TREE = re.search(r'parseSVGPath \("([^"]+)"\)', _logo).group(1)
INK, PANEL, LINE = '#121311', '#171815', '#2a2a27'
TXT, DIM, FAINT = '#e8e4da', '#aaa69b', '#89857b'
PERI, OCHRE, SAGE, SALMON, TEAL, ROSE, LARCH, SLATE, STRAW, LILAC = (
    '#9DAEF0', '#D19E4B', '#9CBA85', '#DCA586', '#77BACF', '#DFA0AB', '#C3AD98', '#A7B2BB', '#B6B37A', '#CCA4C6')
f = lambda v: f'{v:.1f}'.rstrip('0').rstrip('.')

def place(x, y, w, h, label, body, extra=''):
    return f'<g transform="translate({x},{y})">{body}</g>\n'


out = []

# 1 ground: construction grid and regulating lines
g = [f'<rect width="1200" height="750" fill="{INK}"/>'] + [f'<line x1="{x}" y1="0" x2="{x}" y2="750" stroke="{TXT}" stroke-opacity=".035"/>' for x in range(24, 1200, 24)] + [f'<line x1="0" y1="{y}" x2="1200" y2="{y}" stroke="{TXT}" stroke-opacity=".035"/>' for y in range(24, 750, 24)] + [
     f'<path d="M0 750L1200 0" stroke="{TXT}" stroke-opacity=".05" stroke-width="1"/>',
     f'<path d="M0 0L1200 750" stroke="{TXT}" stroke-opacity=".03" stroke-width="1"/>',
     f'<circle cx="560" cy="375" r="345" fill="none" stroke="{TXT}" stroke-opacity=".04" stroke-width="1"/>',
     f'<circle cx="560" cy="375" r="213" fill="none" stroke="{TXT}" stroke-opacity=".03" stroke-width="1"/>']
out.append(place(0, 0, 1200, 750, None, ''.join(g)))

# 2 piano roll with 3D keys
w, h = 332, 176
b = [f'<rect x=".5" y=".5" width="{w-1}" height="{h-1}" rx="4" fill="{PANEL}" stroke="{LINE}"/>']
kw, n = 34, 14
kh = (h - 8) / n
for i in range(n):
    y = 4 + i * kh
    b.append(f'<rect x="4" y="{f(y)}" width="{kw}" height="{f(kh-0.8)}" rx="1.2" fill="#ece8de"/>'
             f'<rect x="4" y="{f(y+kh-2.4)}" width="{kw}" height="1.6" fill="#b9b4a8"/>')
for i in [0, 1, 3, 4, 5, 7, 8, 10, 11, 12]:
    y = 4 + (i + 1) * kh - kh * 0.32
    b.append(f'<rect x="4" y="{f(y)}" width="21" height="{f(kh*0.64)}" rx="1" fill="#1d1e1b"/>'
             f'<rect x="5" y="{f(y+0.8)}" width="18" height="1" fill="#4a4a45"/>')
for c in range(10):
    x = 44 + c * 28.6
    b.append(f'<line x1="{f(x)}" y1="4" x2="{f(x)}" y2="{h-4}" stroke="{TXT}" stroke-opacity="{".09" if c % 4 == 0 else ".04"}"/>')
notes = [(0, 1, 2.2, PERI), (2.4, 4, 1.3, PERI), (3.8, 6, 2, OCHRE), (6, 3, 1.4, SAGE), (7.6, 2, 2.6, SAGE),
         (1.2, 9, 1.8, SALMON), (3.3, 8, 1.2, SALMON), (4.6, 10, 2.4, TEAL), (7.4, 11, 1.6, TEAL), (5.2, 5, 1, OCHRE),
         (0.3, 12, 1.1, ROSE), (8.4, 7, 1.1, PERI)]
for x0, row, ln, col in notes:
    x = 46 + x0 * 28.6
    y = 4 + row * kh + 1.6
    b.append(f'<rect x="{f(x)}" y="{f(y)}" width="{f(ln*28.6-2)}" height="{f(kh-3.4)}" rx="2" fill="{col}" fill-opacity=".85"/>'
             f'<rect x="{f(x)}" y="{f(y)}" width="2" height="{f(kh-3.4)}" fill="#ffffff" fill-opacity=".35"/>')
out.append(place(48, 48, w, h, 'Piano roll with keys', ''.join(b)))

# 3 audio clip with waveform and fades
w, h = 332, 112
b = [f'<rect x=".5" y=".5" width="{w-1}" height="{h-1}" rx="4" fill="{SAGE}" fill-opacity=".10" stroke="{SAGE}" stroke-opacity=".7"/>',
     f'<rect x=".5" y=".5" width="{w-1}" height="15" rx="4" fill="{SAGE}" fill-opacity=".85"/>',
]
mid, amp = 63, 40
pts_top, pts_bot = [], []
for i in range(0, w - 8, 2):
    t = i / (w - 8)
    env = min(1, t / 0.08) * min(1, (1 - t) / 0.22) * (0.55 + 0.45 * math.sin(t * 19) ** 2) * (0.85 + 0.15 * random.random())
    a = amp * env
    pts_top.append(f'{f(4+i)},{f(mid-a)}'); pts_bot.append(f'{f(4+i)},{f(mid+a*0.94)}')
b.append(f'<polygon points="{" ".join(pts_top + pts_bot[::-1])}" fill="{SAGE}" fill-opacity=".55"/>')
for i in range(0, w - 8, 3):
    t = i / (w - 8)
    a = amp * min(1, t / 0.08) * min(1, (1 - t) / 0.22) * random.random()
    b.append(f'<line x1="{f(4+i)}" y1="{f(mid-a)}" x2="{f(4+i)}" y2="{f(mid+a)}" stroke="{TXT}" stroke-opacity=".28" stroke-width=".7"/>')
b.append(f'<line x1="4" y1="{mid}" x2="{w-4}" y2="{mid}" stroke="{TXT}" stroke-opacity=".25" stroke-width=".6"/>')
b.append(f'<path d="M2 {h-4}Q20 {h-4} 28 18" fill="none" stroke="{TXT}" stroke-width="1" stroke-dasharray="2 2"/>')
b.append(f'<path d="M{w-2} {h-4}Q{w-40} {h-6} {w-74} 18" fill="none" stroke="{TXT}" stroke-width="1" stroke-dasharray="2 2"/>')
out.append(place(48, 240, w, h, 'Audio clip with fades', ''.join(b)))

# 5 harmonics (Strata), behind the instrument
w, h = 360, 190
b = []
for k in range(1, 15):
    y = h - 14 - 168 * math.log(k) / math.log(14)
    op = max(0.12, 0.9 / k ** 0.55)
    pts = []
    for i in range(0, w + 1, 6):
        t = i / w
        vib = math.sin(t * 22 + k) * (0.6 + k * 0.12)
        pts.append(f'{i},{f(y + vib)}')
    width = max(0.6, 2.2 - k * 0.11)
    b.append(f'<polyline points="{" ".join(pts)}" fill="none" stroke="{PERI}" stroke-opacity="{f(op)}" stroke-width="{f(width)}" stroke-linecap="round"/>')
out.append(place(400, 285, w, h, 'Harmonics of a note, as layers', ''.join(b)))

# 6 mixer strips, left of the instrument foot
w, h = 120, 230
b = []
levels = [0.72, 0.58, 0.81, 0.46, 0.64]
caps = [0.75, 0.62, 0.70, 0.55, 0.75]
for i in range(5):
    x = i * 25
    b.append(f'<rect x="{x}" y="0" width="20" height="{h}" rx="3" fill="{PANEL}" stroke="{LINE}"/>')
    b.append(f'<rect x="{x+3}" y="4" width="14" height="3" rx="1" fill="{[PERI,OCHRE,SAGE,TEAL,LILAC][i]}"/>')
    b.append(f'<circle cx="{x+10}" cy="20" r="6" fill="#2b2c28" stroke="#0d0e0c"/><path d="M{x+10} 20L{x+10+5*math.sin((i-2)*0.6):.1f} {20-5*math.cos((i-2)*0.6):.1f}" stroke="{TXT}" stroke-width="1"/>')
    top, bot = 38, h - 10
    b.append(f'<rect x="{x+6}" y="{top}" width="2" height="{bot-top}" rx="1" fill="#0d0e0c"/>')
    m = bot - (bot - top) * levels[i]
    b.append(f'<rect x="{x+13}" y="{f(m)}" width="3" height="{f(bot-m)}" fill="{TXT}" fill-opacity=".85"/>')
    if levels[i] > 0.75:
        b.append(f'<rect x="{x+13}" y="{f(m)}" width="3" height="{f((bot-top)*0.06)}" fill="{OCHRE}"/>')
    c = bot - (bot - top) * caps[i]
    b.append(f'<rect x="{x+2}" y="{f(c-4)}" width="10" height="8" rx="1.5" fill="#d9d4c9"/><line x1="{x+3.5}" y1="{f(c)}" x2="{x+10.5}" y2="{f(c)}" stroke="{INK}" stroke-width=".8"/>')
out.append(place(404, 486, w, h, 'Mixer strips', ''.join(b)))

# 7 the tonkori (stylised: long narrow body, five strings, pegs at the head)
w, h = 96, 690
cx = 48
b = [f'<defs><linearGradient id="wood" x1="0" x2="1"><stop offset="0" stop-color="#5e4a37"/><stop offset=".5" stop-color="#8a6f53"/><stop offset="1" stop-color="#5a4634"/></linearGradient></defs>']
body = (f'M{cx-14} 92 L{cx+14} 92 L{cx+22} 150 L{cx+27} 600 Q{cx+28} 662 {cx} 672 Q{cx-28} 662 {cx-27} 600 L{cx-22} 150 Z')
b.append(f'<path d="M{cx-12} 8 Q{cx} 0 {cx+12} 8 L{cx+14} 92 L{cx-14} 92 Z" fill="url(#wood)" stroke="{LARCH}" stroke-width="1"/>')
b.append(f'<path d="{body}" fill="url(#wood)" stroke="{LARCH}" stroke-width="1"/>')
for gx in (-16, -8, 3, 12, 19):
    b.append(f'<path d="M{cx+gx} 160 Q{cx+gx+1.5} 400 {cx+gx-0.5} 640" fill="none" stroke="#3d2f22" stroke-opacity=".5" stroke-width=".6"/>')
for k, py in enumerate([20, 34, 48, 62, 76]):
    side = -1 if k % 2 == 0 else 1
    b.append(f'<line x1="{cx}" y1="{py}" x2="{cx+side*30}" y2="{py-3}" stroke="{LARCH}" stroke-width="3" stroke-linecap="round"/>'
             f'<circle cx="{cx+side*31}" cy="{py-3}" r="3.2" fill="{LARCH}"/>')
xs = [cx - 10, cx - 5, cx, cx + 5, cx + 10]
for k, (x, py) in enumerate(zip(xs, [20, 34, 48, 62, 76])):
    b.append(f'<path d="M{cx} {py} L{x} 110 L{x+ (x-cx)*0.6:.1f} 640" fill="none" stroke="{TXT}" stroke-width=".8" stroke-opacity=".95"/>')
b.append(f'<rect x="{cx-17}" y="104" width="34" height="5" rx="1" fill="#2b2118" stroke="{LARCH}" stroke-width=".6"/>')
b.append(f'<rect x="{cx-19}" y="636" width="38" height="8" rx="2" fill="#2b2118" stroke="{LARCH}" stroke-width=".6"/>')
b.append(f'<circle cx="{cx}" cy="684" r="5" fill="{LARCH}"/>')
out.append(place(512, 30, w, h, 'A tonkori, five strings', ''.join(b)))

# 8 microphone (generic large-diaphragm), right of the instrument foot
w, h = 92, 236
b = [f'<rect x="20" y="4" width="52" height="92" rx="26" fill="{PANEL}" stroke="{SLATE}" stroke-width="1.2"/>']
for yy in range(14, 92, 6):
    half = 26 - abs(50 - yy) * 0.08
    b.append(f'<line x1="{f(46-half+4)}" y1="{yy}" x2="{f(46+half-4)}" y2="{yy}" stroke="{SLATE}" stroke-opacity=".45" stroke-width=".6"/>')
for xx in range(26, 70, 6):
    b.append(f'<line x1="{xx}" y1="10" x2="{xx}" y2="90" stroke="{SLATE}" stroke-opacity=".25" stroke-width=".6"/>')
b.append(f'<rect x="22" y="48" width="48" height="5" fill="{SLATE}" fill-opacity=".5"/>')
b.append(f'<rect x="28" y="100" width="36" height="96" rx="5" fill="{PANEL}" stroke="{SLATE}" stroke-width="1.2"/>')
b.append(f'<circle cx="46" cy="118" r="3" fill="{OCHRE}"/>')
b.append(f'<path d="M6 120 Q46 168 86 120" fill="none" stroke="{SLATE}" stroke-opacity=".7" stroke-width="1"/>')
b.append(f'<path d="M10 108 Q46 150 82 108" fill="none" stroke="{SLATE}" stroke-opacity=".4" stroke-width="1"/>')
b.append(f'<rect x="40" y="196" width="12" height="36" fill="{SLATE}" fill-opacity=".5"/>')
out.append(place(612, 482, w, h, 'Microphone', ''.join(b)))

# 9 immersive dome, 7.1.4
w, h = 360, 240
cx, cy, rx, ry, R = 180, 196, 160, 40, 150
b = [f'<ellipse cx="{cx}" cy="{cy}" rx="{rx}" ry="{ry}" fill="{TEAL}" fill-opacity=".05" stroke="{TEAL}" stroke-opacity=".8"/>']
for frac in (0.33, 0.62, 0.86):
    yy = cy - R * frac
    r2 = rx * math.cos(math.asin(frac))
    b.append(f'<ellipse cx="{cx}" cy="{f(yy)}" rx="{f(r2)}" ry="{f(ry*r2/rx)}" fill="none" stroke="{TEAL}" stroke-opacity=".35"/>')
for az in range(0, 180, 30):
    # a meridian: the great circle through azimuth az and the zenith, projected as the speakers are
    a = math.radians(az)
    pts = []
    for i in range(0, 37):
        t = math.pi * i / 36
        pts.append(f'{f(cx + rx * math.cos(t) * math.sin(a))},{f(cy + ry * math.cos(t) * math.cos(a) - R * math.sin(t))}')
    b.append(f'<polyline points="{" ".join(pts)}" fill="none" stroke="{TEAL}" stroke-opacity=".28"/>')
def dot(az, el, r=4.5):
    a, e = math.radians(az), math.radians(el)
    x = cx + rx * math.sin(a) * math.cos(e)
    y = cy + ry * math.cos(a) * math.cos(e) - R * math.sin(e)
    return f'<circle cx="{f(x)}" cy="{f(y)}" r="{r}" fill="{TXT}" stroke="{TEAL}" stroke-width="1.5"/>'
for az in (0, 30, -30, 90, -90, 135, -135):
    b.append(dot(az, 0))
for az in (45, -45, 135, -135):
    b.append(dot(az, 45, 4))
b.append(f'<rect x="{cx-4}" y="{cy+ry+6}" width="8" height="8" fill="{TEAL}"/>')
trail = []
for i in range(14):
    a = math.radians(-60 + i * 9); e = math.radians(18 + i * 1.6)
    trail.append((cx + rx * math.sin(a) * math.cos(e) * 0.8, cy + ry * math.cos(a) * math.cos(e) * 0.8 - R * math.sin(e)))
b.append(f'<polyline points="{" ".join(f"{f(x)},{f(y)}" for x, y in trail)}" fill="none" stroke="{OCHRE}" stroke-width="1.2" stroke-dasharray="2 3"/>')
b.append(f'<circle cx="{f(trail[-1][0])}" cy="{f(trail[-1][1])}" r="6" fill="{OCHRE}"/>')
out.append(place(790, 34, w, h, 'Immersive speaker dome, 7.1.4, with a moving object', ''.join(b)))

# 10 the tree mark (Tonkori's logo), with a hairline relief
tw = 236
th = tw * 1404 / 1152
b = (f'<g transform="scale({tw/1152:.5f})">'
     f'<path d="{TREE}" fill="#000" fill-opacity=".45" transform="translate(0,-5)"/>'
     f'<path d="{TREE}" fill="#fff" fill-opacity=".10" transform="translate(0,7)"/>'
     f'<path d="{TREE}" fill="{TXT}"/></g>')
out.append(place(852, 296, tw, int(th) + 2, 'Tonkori logo, the tree mark', b))

# 11 Kelvin ruler
w, h = 352, 60
def kx(K):
    return 6 + (w - 12) * math.log10(1 + K) / 6.0
b = [f'<defs><linearGradient id="kel" x1="0" x2="1"><stop offset="0" stop-color="{PERI}"/><stop offset=".42" stop-color="{TXT}"/><stop offset=".62" stop-color="{OCHRE}"/><stop offset=".8" stop-color="#e5543a"/><stop offset="1" stop-color="#ffffff"/></linearGradient></defs>',
     f'<rect x="6" y="26" width="{w-12}" height="4" rx="2" fill="url(#kel)"/>']
for d in range(0, 7):
    x = 6 + (w - 12) * d / 6
    b.append(f'<line x1="{f(x)}" y1="20" x2="{f(x)}" y2="36" stroke="{TXT}" stroke-opacity=".35"/>')
for K, lab in ((0, '0 K'), (293.15, '293 K'), (5778, '5778 K'), (1e6, '10⁶ K')):
    x = kx(K)
    anchor = 'start' if K == 0 else ('end' if K == 1e6 else 'middle')
    b.append(f'<line x1="{f(x)}" y1="16" x2="{f(x)}" y2="40" stroke="{TXT}" stroke-width="1.2"/>'
            )

out.append(place(800, 640, w, h, 'Kelvin, from 0 K to a million kelvin', ''.join(b)))

svg = ('<?xml version="1.0" encoding="UTF-8"?>\n'
       '<!-- Tonkori splash art (words are drawn by the app: src/ui/Splash.h). Generated by tools/splash/gen_splash.py. -->\n'
       '<svg xmlns="http://www.w3.org/2000/svg" width="1200" height="750" viewBox="0 0 1200 750">\n' + ''.join(out) + '</svg>\n')
import sys
open(sys.argv[1], 'w').write(svg)
print(len(svg))
