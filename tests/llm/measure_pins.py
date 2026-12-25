#!/usr/bin/env python3
"""Tonkori LLM, the library: the five sources whose publishers give no SHA-256 (docs/AUDIT-LLM-LIBRARY-FILES.md, 3).

The project measures them itself, as the owner decided on 23 December 2026: each is downloaded twice, some minutes apart, and
its SHA-256 goes into resources/llm/shelves.json as that one edition's. Two different sums mean that the publisher makes the
file anew at every download, and that it cannot be named this way.

  measure_pins.py FOLDER [--peek]     downloads into FOLDER; --peek also prints how the book and the database are laid out
"""
import hashlib, os, re, sqlite3, sys, time, urllib.request, xml.etree.ElementTree as ET, zipfile

AGENT = {"User-Agent": "TonkoriDAW-library-proof (https://github.com/maamo-maker/tonkori-daw)"}
FILES = {
    "openmusictheory.xml": "https://viva.pressbooks.pub/openmusictheory/open/download?type=wxr",
    "songs.zip": "https://codeload.github.com/OpenScore/Lieder/zip/38c5db510224d9facdc4b08d741fc788cfb58ea8",
    "quartets.zip": "https://codeload.github.com/OpenScore/StringQuartets/zip/2614b0b2958dd1ce3f52e172a43e5f4d0e29570f",
    "analyses.zip": "https://codeload.github.com/MarkGotham/When-in-Rome/zip/1c61fe41b8c2910296d7d2bcbf6476c7c1f2fe35",
    "wjazzd.db": "https://jazzomat.hfm-weimar.de/download/downloads/wjazzd.db",
}


def take(url, path):
    h, n = hashlib.sha256(), 0
    with urllib.request.urlopen(urllib.request.Request(url, headers=AGENT), timeout=300) as r, open(path, "wb") as f:
        while block := r.read(1 << 20):
            h.update(block); n += len(block); f.write(block)
    return h.hexdigest(), n


def main():
    room, peek, bad = sys.argv[1], "--peek" in sys.argv, 0
    os.makedirs(room, exist_ok=True)
    first = {}
    for name, url in FILES.items():
        try:
            first[name] = take(url, os.path.join(room, name))
            print(f"{name}\n    {url}\n    {first[name][1]} bytes\n    sha256 {first[name][0]}", flush=True)
        except Exception as e:
            print(f"{name}: {e}"); bad += 1
    time.sleep(120)
    for name in first:
        again = take(FILES[name], os.path.join(room, "again"))
        same = again == first[name]
        bad += not same
        print(f"{'  PASS' if same else '  FAIL'}  {name}: the same file two minutes later" + ("" if same else f" (now {again[1]} bytes, {again[0]})"), flush=True)
    if peek:
        tree = ET.parse(os.path.join(room, "openmusictheory.xml")).getroot()
        channel = tree.find("channel")
        kinds = {}
        ns = {"wp": "http://wordpress.org/export/1.2/", "c": "http://purl.org/rss/1.0/modules/content/"}
        shown = 0
        for item in channel.findall("item"):
            kind = item.findtext("wp:post_type", "", ns)
            kinds[kind] = kinds.get(kind, 0) + 1
            if kind in ("chapter", "part") and shown < 4:
                shown += 1
                body = item.findtext("c:encoded", "", ns)
                print("--", kind, "|", item.findtext("title"), "|", item.findtext("link"), "|", item.findtext("wp:menu_order", "", ns), "|", item.findtext("wp:post_parent", "", ns), "|", item.findtext("wp:status", "", ns), "|", len(body))
                print("   ", re.sub(r"\s+", " ", body)[:700])
        print("the book:", channel.findtext("title"), kinds, "root:", tree.tag)
        db = sqlite3.connect(os.path.join(room, "wjazzd.db"))
        for (table,) in db.execute("select name from sqlite_master where type='table'").fetchall():
            cols = [c[1] for c in db.execute(f"pragma table_info({table})")]
            rows = db.execute(f"select count(*) from {table}").fetchone()[0]
            print(f"-- {table}: {rows} rows: {', '.join(cols)[:700]}")
            for row in db.execute(f"select * from {table} limit 2"):
                print("    ", str(row)[:700])
        for name in ("songs.zip", "quartets.zip", "analyses.zip"):
            z = zipfile.ZipFile(os.path.join(room, name))
            ends = {}
            for i in z.infolist():
                e = i.filename.rsplit(".", 1)[-1] if "." in i.filename.rsplit("/", 1)[-1] else "/"
                ends.setdefault(e, [0, 0]); ends[e][0] += 1; ends[e][1] += i.file_size
            print("--", name, {k: v for k, v in sorted(ends.items(), key=lambda t: -t[1][1])[:8]})
    return 1 if bad else 0


sys.exit(main())
