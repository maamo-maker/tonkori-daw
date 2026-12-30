#!/usr/bin/env python3
"""Measures how improvisers play, for the plug-in Nomos (docs/NOMOS.md).

Input: the Weimar Jazz Database (wjazzd.db, 456 transcribed solos; The Jazzomat Research Project, Hochschule fuer Musik
Franz Liszt Weimar; Open Database License 1.0, https://opendatacommons.org/licenses/odbl/1-0/). It is not kept in this
repository: download it from https://jazzomat.hfm-weimar.de and pass its path.

Output: scripts/nomos/measured.json, tables of proportions for each player (no solo, no phrase and no title: only how
often things happen). That file is a derivative database, so it is under the same Open Database License 1.0.

    python3 scripts/nomos/measure.py /path/to/wjazzd.db

What is measured, per player, inside phrases only:
- ivl[7][25]   how often each interval (-12 to +12 semitones, wider ones folded in by octaves) follows an interval of
               each of seven kinds: a fall of a fourth or more, a falling third, a falling step, a repeat (or a phrase's
               first note), a rising step, a rising third, a rise of a fourth or more
- pc[3][2][12] how often each degree over the chord's root is played, over major, minor and dominant chords, off and on
               the beat (over the key, where the piece has no chords)
- cells[40]    how often each of the 40 commonest one-beat rhythms is played
- stay         how much more often than chance the next beat keeps the same division
- phrase, rest the 20th, 50th and 80th percentiles of a phrase's length and of the breath after it, in beats
- swing        the median ratio of the long eighth to the short one
- touch        the median of a note's length over the time to the next
- accent       how much louder off the beat than on it, in dB
- span         the 5th to 95th percentile of the pitches of one solo, in semitones (median over the solos)
- rate         notes per beat inside phrases; tempo, the median tempo
"""
import collections, json, math, os, re, sqlite3, sys
import numpy as np

NAMES = ["Louis Armstrong", "Sidney Bechet", "Coleman Hawkins", "Lester Young", "Benny Goodman", "Charlie Parker", "Dizzy Gillespie",
         "Fats Navarro", "Sonny Stitt", "Dexter Gordon", "Milt Jackson", "J.J. Johnson", "Miles Davis", "Chet Baker", "Paul Desmond", "Lee Konitz", "Stan Getz",
         "Gerry Mulligan", "Clifford Brown", "Sonny Rollins", "Cannonball Adderley", "Lee Morgan", "John Coltrane", "Eric Dolphy",
         "Ornette Coleman", "Steve Lacy", "Wayne Shorter", "Joe Henderson", "Freddie Hubbard", "Woody Shaw", "Herbie Hancock", "Pat Metheny",
         "Michael Brecker", "David Liebman", "Joe Lovano", "Steve Coleman", "Branford Marsalis", "Wynton Marsalis", "Kenny Garrett", "Joshua Redman", "Chris Potter", "Pat Martino", "Kenny Wheeler"]
PC = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}


def chord(text):
    m = re.match(r'^([A-G])([b#]?)(.*)$', text or '')
    if not m: return None
    root = (PC[m[1]] + {'b': -1, '#': 1, '': 0}[m[2]]) % 12
    q = m[3].split('/')[0]
    if q.startswith('-') : fam = 1
    elif q.startswith('m7b5') or q.startswith('o'): fam = None        # half-diminished and diminished: too few to measure
    elif q.startswith('j') or q in ('', '6', '69'): fam = 0
    else: fam = 2
    return root, fam


def kind(i):
    return 0 if i <= -5 else 1 if i <= -3 else 2 if i < 0 else 3 if i == 0 else 4 if i <= 2 else 5 if i <= 4 else 6


def fold(i):
    while i > 12: i -= 12
    while i < -12: i += 12
    return i


def main(path):
    db = sqlite3.connect(path)
    solos = db.execute("select melid, performer, key, avgtempo from solo_info").fetchall()
    data = {}
    beat_cells = collections.defaultdict(collections.Counter)
    for melid, who, key, tempo in solos:
        ev = db.execute("select onset,pitch,duration,division,bar,beat,tatum,beatdur,loud_med from melody where melid=? order by eventid", (melid,)).fetchall()
        beats = db.execute("select onset,bar,beat,chord from beats where melid=? order by onset", (melid,)).fetchall()
        phrases = db.execute("select start,end from sections where melid=? and type='PHRASE' order by start", (melid,)).fetchall()
        d = data.setdefault(who, dict(ivl=np.zeros((7, 25)), pc=np.zeros((3, 2, 12)), phrase=[], rest=[], swing=[], touch=[], on=[], off=[], span=[], tempo=[], notes=0, beats=0.0, stay=[0, 0], divs=collections.Counter(), solos=0))
        d['solos'] += 1; d['tempo'].append(tempo or 120.0)
        cur, chords, order = None, {}, {}
        for k, (on, bar, beat, ch) in enumerate(beats):
            if ch: cur = chord(ch) if ch != 'NC' else None
            chords[(bar, beat)] = cur; order[(bar, beat)] = k
        tonic = chord((key or '').split('-')[0]) if key else None
        if tonic: tonic = (tonic[0], 1 if 'min' in (key or '') or 'dor' in (key or '') or 'blues' in (key or '') else 0)
        d['span'].append(np.percentile([e[1] for e in ev], 95) - np.percentile([e[1] for e in ev], 5))
        lastEnd = None
        for s, e in phrases:
            ph = ev[s:e + 1]
            if len(ph) < 2: continue
            bd = np.median([x[7] for x in ph if x[7]]) or 0.5
            length = (ph[-1][0] + ph[-1][2] - ph[0][0]) / bd
            d['phrase'].append(length)
            if lastEnd is not None: d['rest'].append(max(0.0, (ph[0][0] - lastEnd) / bd))
            lastEnd = ph[-1][0] + ph[-1][2]
            d['notes'] += len(ph); d['beats'] += length
            prev = 3
            byBeat = collections.defaultdict(list)
            for a, b in zip(ph, ph[1:] + [None]):
                strong = 1 if a[6] == 1 else 0
                c = chords.get((a[4], a[5])) or tonic
                if c and c[1] is not None: d['pc'][c[1], strong, int(a[1] - c[0]) % 12] += 1
                byBeat[(a[4], a[5])].append(a)
                if a[8]: d['on' if strong else 'off'].append(a[8])
                if b is None: continue
                i = fold(int(b[1] - a[1])); d['ivl'][prev, i + 12] += 1; prev = kind(i)
                gap = b[0] - a[0]
                if gap > 0.02: d['touch'].append(min(1.0, a[2] / gap))
            # one-beat rhythms, from the phrase's first beat to its last, held beats between them included
            ks = [order.get(k) for k in byBeat if k in order]
            if not ks: continue
            inv = {order[k]: k for k in byBeat if k in order}
            was = None
            for k in range(min(ks), max(ks) + 1):
                if k in inv:
                    notes = byBeat[inv[k]]
                    div = notes[0][3]
                    mask = 0
                    for x in notes: mask |= 1 << (x[6] - 1)
                    while div % 2 == 0 and all((mask >> i) & 1 == 0 for i in range(1, div, 2)):      # 4 with only its even ones is 2
                        mask = sum(1 << (i // 2) for i in range(0, div, 2) if (mask >> i) & 1); div //= 2
                    if div == 2 and len(notes) == 2 and k + 1 < len(beats):
                        on0, on1, nxt = notes[0][0], notes[1][0], beats[k + 1][0]
                        if nxt > on1 > on0: d['swing'].append((on1 - on0) / (nxt - on1))
                else: div, mask = 1, 0
                if div >= 7 and bin(mask).count('1') >= 0.6 * div: div, mask = (7, 127) if div == 7 else (8, 255)      # a full fast group
                if div <= 8: beat_cells[who][(div, mask)] += 1
                if was is not None and div > 1 and was > 1: d['stay'][0] += (div == was); d['stay'][1] += 1
                if div > 1: d['divs'][div] += 1
                was = div
    total = collections.Counter()
    for c in beat_cells.values(): total.update(c)
    cells = [k for k, _ in total.most_common(40)]
    cells = cells[:40 - sum(k not in cells for k in ((7, 127), (8, 255)))] + [k for k in ((7, 127), (8, 255)) if k not in cells]
    allIvl = sum(d['ivl'] for d in data.values()); allPc = sum(d['pc'] for d in data.values())
    pIvl = (allIvl + 0.5) / (allIvl + 0.5).sum(1, keepdims=True); pPc = (allPc + 0.5) / (allPc + 0.5).sum(2, keepdims=True)
    out = dict(source="Weimar Jazz Database (WJazzD), The Jazzomat Research Project, Hochschule fuer Musik Franz Liszt Weimar",
               licence="Open Database License 1.0 (https://opendatacommons.org/licenses/odbl/1-0/)", cells=cells, players={})
    q = lambda v, ps: [round(float(np.percentile(v, p)), 2) for p in ps] if v else [0.0] * len(ps)
    for who in NAMES:
        d = data[who]; c = beat_cells[who]
        ivl = d['ivl'] + 20.0 * pIvl; pc = d['pc'] + 12.0 * pPc                 # a little of everybody where there is little of one
        cw = np.array([c[k] + 0.2 * total[k] / sum(total.values()) for k in cells])
        n = sum(d['divs'].values()); chance = sum((v / n) ** 2 for v in d['divs'].values()) if n else 1.0
        out['players'][who] = dict(solos=d['solos'], notes=int(d['notes']), tempo=round(float(np.median(d['tempo'])), 1),
            ivl=(ivl / ivl.sum(1, keepdims=True)).round(4).tolist(), pc=(pc / pc.sum(2, keepdims=True)).round(4).tolist(), cells=(cw / cw.sum()).round(4).tolist(),
            stay=round(d['stay'][0] / max(1, d['stay'][1]) / chance, 2), phrase=q(d['phrase'], (20, 50, 80)), rest=q(d['rest'], (20, 50, 80)),
            swing=q(d['swing'], (50,))[0], touch=q(d['touch'], (50,))[0], accent=round(float(np.mean(d['off']) - np.mean(d['on'])), 2) if d['on'] and d['off'] else 0.0,
            span=round(float(np.median(d['span'])), 1), rate=round(d['notes'] / max(1.0, d['beats']), 2))
    here = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'measured.json')
    with open(here, 'w') as f:
        f.write('{\n "source": %s,\n "licence": %s,\n "cells": %s,\n "players": {\n' % tuple(json.dumps(out[k]) for k in ('source', 'licence', 'cells')))
        f.write(',\n'.join('  %s: %s' % (json.dumps(k), json.dumps(v)) for k, v in out['players'].items()) + '\n }\n}\n')
    print(len(NAMES), 'players;', sum(p['notes'] for p in out['players'].values()), 'notes;', os.path.getsize(here), 'bytes')
    return out


if __name__ == '__main__': main(sys.argv[1])
