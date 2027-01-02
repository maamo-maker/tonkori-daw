#!/usr/bin/env python3
"""The files the recordings of Donax, the woodwinds, and of Charonia, the brass, are kept in. docs/DONAX.md and docs/CHARONIA.md
say what is in them and where it comes from.

    python3 scripts/donax/pack.py BANKS OUT [donax|charonia]

BANKS has the four banks (flute.bank, oboe.bank, clarinet.bank and bassoon.bank; horn.bank, trumpet.bank, trombone.bank and
tuba.bank), as they are worked out from the recordings. OUT gets, for each, NAME.donax or NAME.charonia, which goes to the release
donax-v1 or charonia-v1, and NAME-small.*, which goes to resources/donax or resources/charonia. What it prints for the full ones
goes to src/fx/winds/WindLibrary.cpp. The same banks always give the same files."""
import hashlib, os, struct, sys
import numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'chelys'))
from pack import pack

BANDS = 10


def read(path):
    d = open(path, 'rb').read(); h = struct.unpack_from('<12I', d, 8); blob = struct.unpack_from('<I', d, 120)[0]; takes, shorts, at = [], [], 128
    names = 'string midi layer kind frames per_period periods loop_from loop_to frame_from frame_to sway'.split()
    for _ in range(h[1]):
        v = struct.unpack_from('<14i2f4I', d, at); at += 80; t = dict(zip(names, v[:12])); t['hz'], t['scale'] = v[14], v[15]; o = v[16:]
        t['movement'] = np.frombuffer(d, '<i2', t['frames'] * BANDS, blob + o[0]); t['pitch'] = np.frombuffer(d, '<i2', t['frames'], blob + o[1]); t['noise'] = np.frombuffer(d, '<i2', t['periods'] * t['per_period'], blob + o[3]); takes.append(t)
    for _ in range(h[2]):
        v = struct.unpack_from('<7i2fI', d, at); at += 40; s = dict(zip('kind midi layer again length before peak'.split(), v[:7])); s['cents'], s['scale'] = v[7], v[8]; s['x'] = np.frombuffer(d, 'u1', s['length'] * 3, blob + v[9]); shorts.append(s)
    return d, h, blob, takes, shorts


def small(path):
    """All of an instrument's harmonics; four takes at each loudness, the first second and a half of each; a short note every sixth key, loud and soft."""
    d, h, blob, takes, shorts = read(path); notes = struct.unpack_from('<I', d, 60)[0]; keep, kept = [], []

    def cut(t, seconds):
        t = dict(t); per = t['periods'] / (t['frames'] / 200.0); n = min(t['periods'], int(seconds * per)); f = min(t['frames'], int(seconds * 200))
        t['periods'] = n; t['noise'] = t['noise'][:n * t['per_period']]; t['loop_to'] = min(t['loop_to'], n - 2); t['loop_from'] = max(0, min(t['loop_from'], t['loop_to'] - max(12, int(0.5 * per))))
        t['frame_to'] = min(t['frame_to'], f - 1); t['frame_from'] = max(0, min(t['frame_from'], t['frame_to'] - 70)); t['frames'] = f; t['movement'] = t['movement'][:f * BANDS]; t['pitch'] = t['pitch'][:f]; return t
    for layer in range(3):
        c = sorted((t for t in takes if t['layer'] == layer), key=lambda t: t['midi'])
        keep += [cut(c[int((k + 0.5) * len(c) / 4)], 1.5) for k in range(4)]
    low, high = min((s['midi'] for s in shorts), default=0), max((s['midi'] for s in shorts), default=-1)
    for m in range(low, high + 1, 6):
        for layer in (1, 2):
            s = dict(min((s for s in shorts), key=lambda s: (abs(s['midi'] - m) + 3 * abs(min(s['layer'], 2) - layer), s['again'])))
            r = s['x'].reshape(-1, 3).astype(np.int32); x = (r[:, 0] << 8 | r[:, 1] << 16 | r[:, 2] << 24).astype(np.int32) >> 8; n = min(len(x), int(0.42 * 44100) + s['before']); fade = min(n, int(0.1 * 44100))
            x = np.round(x[:n] * np.minimum(1, np.arange(n)[::-1] / fade) / 256).astype(np.int32) * 256; x = np.clip(x, -8388608, 8388352); s['length'] = n
            u = np.empty((n, 3), np.uint8); u[:, 0] = x & 255; u[:, 1] = x >> 8 & 255; u[:, 2] = x >> 16 & 255; s['x'] = u.reshape(-1)
            if not any(k['midi'] == s['midi'] and k['layer'] == s['layer'] for k in kept): kept.append(s)

    body = bytearray()

    def put(b):
        while len(body) % 4: body.append(0)
        at = len(body); body.extend(b); return at
    tables = [put(d[blob + h[6]:blob + h[6] + notes * 3 * 256 * 2]), put(d[blob + h[7]:blob + h[7] + notes * 3 * 4]), 0, put(d[blob + h[9]:blob + h[9] + 3 * BANDS * 4])]; records = bytearray()
    for t in keep:
        o = [put(t['movement'].tobytes()), put(t['pitch'].tobytes()), 0, put(t['noise'].tobytes())]
        records += struct.pack('<14i2f4I', *[t[k] for k in 'string midi layer kind frames per_period periods loop_from loop_to frame_from frame_to sway'.split()], 0, 0, t['hz'], t['scale'], *o)
    for s in kept: o = put(s['x'].tobytes()); records += struct.pack('<7i2fI', *[s[k] for k in 'kind midi layer again length before peak'.split()], s['cents'], s['scale'], o)
    start = (128 + len(records) + 3) // 4 * 4; head = bytearray(d[:128]); hh = list(h); hh[1], hh[2], hh[6:10], hh[10] = len(keep), len(kept), tables, len(body); struct.pack_into('<12I', head, 8, *hh); struct.pack_into('<I', head, 120, start)
    return bytes(head + records + b'\0' * (start - 128 - len(records)) + body)


if __name__ == '__main__':
    banks, out = sys.argv[1:3]; kind = sys.argv[3] if len(sys.argv) > 3 else 'donax'; os.makedirs(out, exist_ok=True)
    for name in {'donax': ('flute', 'oboe', 'clarinet', 'bassoon'), 'charonia': ('horn', 'trumpet', 'trombone', 'tuba')}[kind]:
        whole = open(os.path.join(banks, name + '.bank'), 'rb').read(); p = pack(whole); open(os.path.join(out, name + '.' + kind), 'wb').write(p)
        print('            { %-18s %9d, %9d, "%s" },' % ('"%s.%s",' % (name, kind), len(p), len(whole), hashlib.sha256(p).hexdigest()), flush=True)
        s = small(os.path.join(banks, name + '.bank')); q = pack(s); open(os.path.join(out, name + '-small.' + kind), 'wb').write(q); open(os.path.join(out, name + '-small.bank'), 'wb').write(s); print('   small: %.2f MB, %.2f packed' % (len(s) / 1e6, len(q) / 1e6), flush=True)
