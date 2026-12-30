#!/usr/bin/env python3
"""Nomos: writes src/fx/NomosTables.h and the table in docs/NOMOS.md from scales.py, tongues.py and measured.json.
Run it after changing any of them:  python3 scripts/nomos/build.py   (--check: only says whether they are up to date)"""
import json, os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(os.path.dirname(HERE)); sys.path.insert(0, HERE)
from scales import SCALES
from tongues import M, H, ORDER

DEV = ["run", "arp", "digital", "thirds", "enclosure", "chrom", "quartal", "penta", "side", "sequence", "repeat", "turn", "octave", "pairs", "zigzag", "curl", "dim", "whole", "tihai"]
PROC = ["none", "phase", "additive", "row", "bells", "canon", "cloud", "drift", "stochastic", "chance", "planing", "two", "palindrome", "groups", "drone", "interlock", "modules"]
CHORD = ["none", "octave", "thirds", "sevenths", "rootless", "quartal", "cluster", "mode"]
FAMILIES = ["New Orleans to Swing", "Bebop to Hard Bop", "Modal and Free", "Piano", "Now", "The World", "Vienna and Twelve Tones", "Repetition", "Colour and Rhythm", "Chance and Silence"]


def cell(text):
    if text == '-': return (1, 0)
    div, mask = len(text), sum(1 << i for i, c in enumerate(text) if c == 'x')
    while div % 2 == 0 and all(not (mask >> i) & 1 for i in range(1, div, 2)):
        mask = sum(1 << (i // 2) for i in range(0, div, 2) if (mask >> i) & 1); div //= 2
    return (div, mask)


def intervals(m):
    base = {0: m.get('rep', .03), 1: m.get('half', 0), 2: m.get('step', 0), 3: m.get('third', 0) * .55, 4: m.get('third', 0) * .45, 5: m.get('fourth', 0), 6: m.get('tritone', m.get('fourth', 0) * .1),
            7: m.get('fifth', 0), 8: m.get('sixth', 0) / 2, 9: m.get('sixth', 0) / 2, 10: m.get('seventh', 0) / 2, 11: m.get('seventh', 0) / 2, 12: m.get('oct', 0)}
    persist, turn, fall = m.get('persist', .6), m.get('turn', .62), m.get('fall', .5)
    rows = []
    for k in range(7):
        row = []
        for i in range(-12, 13):
            w = base[abs(i)]
            if i:
                down = i < 0
                if k == 3: w *= 2 * (fall if down else 1 - fall)
                else:
                    keep = 1 - turn if k in (0, 6) else persist
                    w *= 2 * (keep if down == (k < 3) else 1 - keep) * 2 * (fall if down else 1 - fall)
            row.append(w)
        rows.append(row)
    return rows


def degrees(t):
    if not t: return [[[1.0] * 12] * 2] * 3
    strong = [t.get(d, .7) ** 1.2 for d in range(12)]; weak = [t.get(d, .7) ** .5 for d in range(12)]
    return [[weak, strong]] * 3


def byte(v):
    top = max(v) or 1.0
    return [0 if x <= 0 else max(1, min(255, round(255 * x / top))) for x in v]


def load():
    meas = json.load(open(os.path.join(HERE, 'measured.json')))
    cells = [tuple(c) for c in meas['cells']]
    for k in H.values():
        for c in k['cells']:
            if cell(c) not in cells: cells.append(cell(c))
    assert len(cells) <= 64, len(cells)
    scale = {s[0]: i for i, s in enumerate(SCALES)}
    out = []
    for key in ORDER:
        s = M.get(key) or H[key]; p = meas['players'][s['of']] if key in M else None
        if p:
            ivl, pc, cw = p['ivl'], p['pc'], p['cells'] + [0] * (len(cells) - len(p['cells']))
            v = dict(stay=p['stay'], phrase=p['phrase'], rest=p['rest'], swing=max(1.0, p['swing']), touch=s.get('touch', p['touch']), accent=max(-2.0, min(2.0, p['accent'])), span=p['span'], tempo=p['tempo'])
        else:
            ivl, pc = intervals(s['mel']), degrees(s['tones'])
            cw = [0.0] * len(cells)
            for c, w in s['cells'].items(): cw[cells.index(cell(c))] += w
            v = {k: s[k] for k in ('stay', 'phrase', 'rest', 'swing', 'touch', 'accent', 'span')}; v['tempo'] = s.get('tempo', 0)
        dev = [s.get('dev', {}).get(d, 0.0) for d in DEV]
        assert set(s.get('dev', {})) <= set(DEV), key
        pr = s.get('process', ('none', 0, 0)); ch = s.get('chord', ('none', 0.0))
        assert s['family'] in FAMILIES and len(s['blurb']) <= 150, (key, len(s['blurb']))
        out.append(dict(key=key, name=s['name'], of=s['of'], family=FAMILIES.index(s['family']), blurb=s['blurb'], measured=bool(p), ivl=[byte(r) for r in ivl], pc=[[byte(x) for x in f] for f in pc], cells=byte(cw),
                        dev=dev, process=PROC.index(pr[0]), pa=pr[1], pb=pr[2], loop=s.get('loop', 0), free=s.get('free', 0), scale=scale[s['scale']] if 'scale' in s else -1, land=sum(1 << d for d in s.get('land', [])),
                        chord=CHORD.index(ch[0]), chordAmt=ch[1], glide=s.get('glide', 0.0), soft=s.get('soft', 1.0), basis=s.get('basis') or f"measured: {p['solos']} solos, {p['notes']:,} notes (Weimar Jazz Database)", p=p, **v))
    return cells, out


f = lambda x: (f"{float(x):.4g}" if '.' in f"{float(x):.4g}" or 'e' in f"{float(x):.4g}" else f"{float(x):.4g}.0") + "f"
q = lambda s: json.dumps(s, ensure_ascii=True)


def header(cells, ts):
    o = []; a = o.append
    a('#pragma once\n/*  Written by scripts/nomos/build.py from scales.py, tongues.py and measured.json. Not to be edited by hand.\n')
    a('    The tongues marked "measured" hold proportions computed from the Weimar Jazz Database (WJazzD), The Jazzomat Research\n    Project, Hochschule fuer Musik Franz Liszt Weimar. Those tables (scripts/nomos/measured.json and the measured entries\n    here) are made available under the Open Database License 1.0: https://opendatacommons.org/licenses/odbl/1-0/ .\n    They say how often things happen in a player\'s solos. No solo, phrase or melody is in them. */\n')
    a('#include <cstdint>\n\nnamespace tonkori::fx::nomos\n{')
    a('    struct Scale { const char* name; const char* group; unsigned up, down; signed char cents[12]; };')
    a('    inline constexpr Scale scales[] = {')
    for n, g, up, down, c in SCALES: a('        { %s, %s, %d, %d, { %s } },' % (q(n), q(g), sum(1 << d for d in up), sum(1 << d for d in (down or up)), ', '.join(str(c.get(d, 0)) for d in range(12))))
    a('    };\n    inline constexpr int numScales = %d;\n' % len(SCALES))
    a('    /** A one-beat rhythm: the beat in `div` equal parts, a note on each part whose bit is set. */\n    struct Cell { std::uint8_t div, mask; };')
    a('    inline constexpr Cell cells[] = { %s };' % ', '.join('{ %d, %d }' % c for c in cells)); a('    inline constexpr int numCells = %d;\n' % len(cells))
    a('    enum Device { %s, numDevices };' % ', '.join('d' + d[0].upper() + d[1:] for d in DEV)); a('    enum Process { %s, numProcesses };' % ', '.join('p' + d[0].upper() + d[1:] for d in PROC))
    a('    enum ChordKind { %s, numChordKinds };\n' % ', '.join('c' + d[0].upper() + d[1:] for d in CHORD))
    a('    inline constexpr const char* families[] = { %s };\n    inline constexpr int numFamilies = %d;\n' % (', '.join(q(x) for x in FAMILIES), len(FAMILIES)))
    a('''    struct Tongue
    {
        const char* key; const char* name; int family; const char* blurb;
        const char* heard;                      // found by the browser's search; never shown
        bool measured;
        std::uint8_t ivl[7][25];                // which interval (-12 to 12) follows an interval of each of seven kinds
        std::uint8_t pc[3][2][12];              // which degree over the root: major, minor, dominant; off the beat, on it
        std::uint8_t cell[%d];
        float stay, phrase[3], rest[3], swing, touch, accent, span, glide, soft;
        float tempo;                            // what the solos were played at (0: no matter)
        float dev[numDevices];
        int process; float pa, pb; int loop; bool free; int scale; unsigned land; int chord; float chordAmount;
    };
''' % len(cells))
    a('    inline constexpr Tongue tongues[] = {')
    for t in ts:
        a('        { %s, %s, %d, %s, %s, %s,' % (q(t['key']), q(t['name']), t['family'], q(t['blurb']), q(t['of'].lower()), 'true' if t['measured'] else 'false'))
        a('          { %s },' % ', '.join('{ %s }' % ','.join(map(str, r)) for r in t['ivl']))
        a('          { %s },' % ', '.join('{ %s }' % ', '.join('{ %s }' % ','.join(map(str, r)) for r in fam) for fam in t['pc']))
        a('          { %s },' % ','.join(map(str, t['cells'])))
        a('          %s, { %s }, { %s }, %s,' % (f(t['stay']), ', '.join(map(f, t['phrase'])), ', '.join(map(f, t['rest'])), ', '.join(f(t[k]) for k in ('swing', 'touch', 'accent', 'span', 'glide', 'soft', 'tempo'))))
        a('          { %s }, %d, %s, %s, %d, %s, %d, %d, %d, %s },' % (', '.join(map(f, t['dev'])), t['process'], f(t['pa']), f(t['pb']), t['loop'], 'true' if t['free'] else 'false', t['scale'], t['land'], t['chord'], f(t['chordAmt'])))
    a('    };\n    inline constexpr int numTongues = %d;\n}' % len(ts))
    return '\n'.join(o) + '\n'


def table(ts):
    o = ['| Tongue | Studied from | What it does | From |', '| --- | --- | --- | --- |']
    for i, fam in enumerate(FAMILIES):
        o.append('| **%s** | | | |' % fam)
        for t in ts:
            if t['family'] == i: o.append('| %s | %s | %s | %s |' % (t['name'], t['of'], t['blurb'], t['basis']))
    o += ['', '| Measured player | Notes a beat | Phrase (beats) | Breath (beats) | Long to short eighth | Length | Range (semitones) | Out of the major scale |', '| --- | --- | --- | --- | --- | --- | --- | --- |']
    for t in ts:
        p = t['p']
        if p: o.append('| %s | %.2f | %.1f | %.1f | %.2f : 1 | %d %% | %.0f | %d %% |' % (t['of'], p['rate'], p['phrase'][1], p['rest'][1], p['swing'], round(100 * p['touch']), p['span'], round(50 * sum(p['pc'][0][s][d] for s in (0, 1) for d in (1, 3, 6, 8, 10)))))
    return '\n'.join(o)


def main():
    cells, ts = load(); check = '--check' in sys.argv; ok = True
    def put(path, text):
        nonlocal ok
        old = open(path, encoding='utf-8').read() if os.path.exists(path) else ''
        if old == text: return
        ok = False
        if not check: open(path, 'w', encoding='utf-8').write(text)
    put(os.path.join(ROOT, 'src/fx/NomosTables.h'), header(cells, ts))
    doc = os.path.join(ROOT, 'docs/NOMOS.md')
    if os.path.exists(doc):
        d = open(doc, encoding='utf-8').read(); s, e = '<!-- tongues -->', '<!-- /tongues -->'
        put(doc, d[:d.index(s) + len(s)] + '\n' + table(ts) + '\n' + d[d.index(e):])
    print(len(ts), 'tongues,', len(SCALES), 'scales,', len(cells), 'cells;', 'up to date' if ok else 'not up to date' if check else 'written')
    return 0 if ok or not check else 1


if __name__ == '__main__': sys.exit(main())
