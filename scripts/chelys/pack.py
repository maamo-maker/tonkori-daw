#!/usr/bin/env python3
"""Chelys' recordings, made ready: from each instrument's bank (docs/CHELYS.md says how those are made), the pack that is fetched
and the small one that comes with the app.

    pack.py <folder with violin.bank, viola.bank, cello.bank, contrabass.bank> <where to put them>

Writes <name>.chelys (the whole bank) and <name>-small.chelys (all of its harmonics and its body, four strings of short takes, a
few short notes), and prints the lines ChelysLibrary.cpp wants. A pack is the bank as it is, its sound as FLAC and the rest
zipped: ChelysLibrary.cpp puts it back together byte for byte and checks its SHA-256."""
import hashlib, io, pathlib, struct, sys, zlib
import numpy as np
import soundfile as sf

BANDS, HARMONICS, LAYERS, STRINGS = 10, 256, 3, 4
TAKE = "string midi dyn kind nf P np la lb laf lbf nvib".split()
SHORT = "kind midi dyn rr len tight peak".split()


def read(path):
    d = path.read_bytes(); h = struct.unpack_from("<12I", d, 8); blob = struct.unpack_from("<I", d, 120)[0]; takes, shorts, q = [], [], 128
    for _ in range(h[1]):
        v = struct.unpack_from("<14i2f4I", d, q); q += 80; o = v[16:]
        t = dict(zip(TAKE, v[:12]), r12=v[12], r13=v[13], rate=v[14], scale=v[15])
        part = lambda at, n: np.frombuffer(d, "<i2", n, blob + at)
        t.update(M=part(o[0], t["nf"] * BANDS), df=part(o[1], t["nf"]), vib=part(o[2], t["nvib"]), noise=part(o[3], t["np"] * t["P"])); takes.append(t)
    for _ in range(h[2]):
        v = struct.unpack_from("<7i2fI", d, q); q += 40
        s = dict(zip(SHORT, v[:7]), cents=v[7], scale=v[8]); s["x"] = np.frombuffer(d, "u1", s["len"] * 3, blob + v[9]); shorts.append(s)
    return d, h, blob, takes, shorts


def small(path):
    """The set that comes with the app."""
    d, h, blob, takes, shorts = read(path); name = path.stem; notes = struct.unpack_from("<I", d, 100)[0]; keep_takes, keep_shorts = [], []

    def cut(t, seconds):                                      # the beginning of a take, and the first part of what goes round
        t = dict(t); per = t["np"] / (t["nf"] / 200.0); n, f = min(t["np"], int(seconds * per)), min(t["nf"], int(seconds * 200))
        t["np"], t["noise"] = n, t["noise"][:n * t["P"]]; t["lb"], t["lbf"] = min(t["lb"], n - 2), min(t["lbf"], f - 1)
        if t["kind"] == 0: t["la"] = min(t["la"], t["lb"] - max(12, int(.45 * per))); t["laf"] = min(t["laf"], t["lbf"] - 60)
        t["nf"], t["M"], t["df"] = f, t["M"][:f * BANDS], t["df"][:f]
        return t

    for s in range(STRINGS):
        for layer in range(LAYERS):
            c = sorted((t for t in takes if t["kind"] == 0 and t["string"] == s and t["dyn"] == layer), key=lambda t: t["midi"])
            for w in ([len(c) // 3] if layer != 1 else [1, max(2, 2 * len(c) // 3)]): keep_takes.append(cut(c[min(w, len(c) - 1)], 1.35))
    for layer in (1, 2):
        c = sorted((t for t in takes if t["kind"] == 1 and t["dyn"] == layer), key=lambda t: t["midi"])
        if c: keep_takes += [cut(c[len(c) * q // 4], .45) for q in (1, 3)]

    def add(s, seconds):                                      # 16 bits are enough for these, and an eighth of a second to fade in
        s = dict(s); r = s["x"].reshape(-1, 3).astype(np.int32); x = (r[:, 0] << 8 | r[:, 1] << 16 | r[:, 2] << 24).astype(np.int32) >> 8
        n = min(len(x), int(seconds * 44100) + s["tight"]); y = x[:n] * np.minimum(1, np.arange(n)[::-1] / min(n, int(.12 * 44100)))
        y = np.clip(np.round(y / 256).astype(np.int32) * 256, -8388608, 8388352); u = np.empty((n, 3), np.uint8)
        for b in range(3): u[:, b] = y >> 8 * b & 255
        s.update(len=n, x=u.reshape(-1)); keep_shorts.append(s)

    of = lambda kind: [s for s in shorts if s["kind"] == kind]; near = lambda c, m: min(c, key=lambda s: (abs(s["midi"] - m), s["rr"]))
    c = of(0); layers = sorted({s["dyn"] for s in c}); layers = layers if len(layers) == 2 else [1, 3]; span = lambda c: np.arange(min(s["midi"] for s in c) + 2, max(s["midi"] for s in c) + 1, 6)
    for m in span(c):
        for q in layers: add(near([s for s in c if s["dyn"] == q], m), .55 if name == "contrabass" else .42)
    c = of(1); q = max({s["dyn"] for s in c}, key=lambda q: sum(s["dyn"] == q for s in c))
    for m in span(c): add(near([s for s in c if s["dyn"] == q], m), dict(violin=.7, viola=.8, cello=1.2, contrabass=1.5)[name])
    add(max(of(0), key=lambda s: s["midi"]), .35); add(max(of(1), key=lambda s: s["midi"]), .5)
    for s in sorted(of(2), key=lambda s: s["midi"])[::3]: add(s, .22)
    add(min(of(3), key=lambda s: s["midi"]), 2.2)

    body, at = bytearray(), []
    def put(b):
        while len(body) % 4: body.append(0)
        at.append(len(body)); body.extend(b); return at[-1]
    tables = [put(d[blob + h[i]:blob + h[i] + n]) for i, n in ((6, STRINGS * notes * LAYERS * HARMONICS * 2), (7, STRINGS * notes * LAYERS * 4), (8, h[5] * 4), (9, STRINGS * 5 * 4))]; records = bytearray()
    for t in keep_takes: records += struct.pack("<14i2f4I", *[t[k] for k in TAKE], t["r12"], t["r13"], t["rate"], t["scale"], *[put(t[k].tobytes()) for k in ("M", "df", "vib", "noise")])
    for s in keep_shorts: records += struct.pack("<7i2fI", *[s[k] for k in SHORT], s["cents"], s["scale"], put(s["x"].tobytes()))
    start = (128 + len(records) + 3) // 4 * 4; g = list(h); g[1], g[2], g[6:10] = len(keep_takes), len(keep_shorts), tables; head = bytearray(d[:128]); struct.pack_into("<12I", head, 8, *g); struct.pack_into("<I", head, 120, start)
    return bytes(head + records + b"\0" * (start - 128 - len(records)) + body)


def pack(b):
    h = struct.unpack_from("<12I", b, 8); base = struct.unpack_from("<I", b, 120)[0]; sound, p = [], 128
    for _ in range(h[1]): v = struct.unpack_from("<14i2f4I", b, p); sound.append((base + v[19], v[5] * v[6] * 2, 16)); p += 80
    for _ in range(h[2]): v = struct.unpack_from("<7i2fI", b, p); sound.append((base + v[9], v[4] * 3, 24)); p += 40
    short16 = np.concatenate([np.frombuffer(b, "<i2", n // 2, o) for o, n, k in sound if k == 16])
    r = np.frombuffer(b"".join(b[o:o + n] for o, n, k in sound if k == 24), np.uint8).reshape(-1, 3).astype(np.int32); long24 = (r[:, 0] << 8 | r[:, 1] << 16 | r[:, 2] << 24).astype(np.int32)
    def flac(x, kind): f = io.BytesIO(); sf.write(f, x, 44100, subtype=kind, format="FLAC"); return f.getvalue()
    kept, rest, last = [], bytearray(), 0
    for o, n, _ in sorted(sound) + [(len(b), 0, 0)]:
        if o > last: kept.append((last, o - last)); rest += b[last:o]
        last = o + n
    a, c, z = flac(short16, "PCM_16"), flac(long24, "PCM_24"), zlib.compress(bytes(rest), 9)
    out = b"CHELYSPK" + struct.pack("<8I", 1, len(b), len(kept), len(sound), len(z), len(rest), len(a), len(c)) + hashlib.sha256(b).digest()
    return out + b"".join(struct.pack("<2I", *k) for k in kept) + b"".join(struct.pack("<3I", *s) for s in sound) + z + a + c


if __name__ == "__main__":
    here, to = map(pathlib.Path, sys.argv[1:3]); to.mkdir(parents=True, exist_ok=True)
    for name in ("violin", "viola", "cello", "contrabass"):
        bank = (here / f"{name}.bank").read_bytes(); whole, little = pack(bank), pack(small(here / f"{name}.bank"))
        (to / f"{name}.chelys").write_bytes(whole); (to / f"{name}-small.chelys").write_bytes(little)
        print(f'            {{ "{name}.chelys", {len(whole)}, {len(bank)}, "{hashlib.sha256(whole).hexdigest()}" }},   // small: {len(little)} bytes', flush=True)
